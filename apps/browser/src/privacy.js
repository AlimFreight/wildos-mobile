// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Fingerprinting defences that QtWebEngine leaves to the browser. Brave
// changes Chromium itself; Browser cannot, so this runs in every page and
// frame before the page's own scripts. It does the parts Brave does that
// can be done from script:
//  - reads of canvas, WebGL pixels and audio samples get a faint noise that
//    is the same for a site all session and different on every other site
//    and session ("farbling"), so they stop identifying the phone;
//  - the GPU's name, the CPU count, memory, platform and touch points say
//    what most phones say;
//  - the battery is not reported;
//  - navigator.globalPrivacyControl is on, matching the Sec-GPC header.
// A determined script can tell these were changed. That makes Browser look
// like "a browser with defences", not like this one phone.
(function () {
    "use strict";
    const sessionSeed = __SEED__;
    let h = sessionSeed >>> 0;
    const site = location.hostname.split(".").slice(-2).join(".");
    for (let i = 0; i < site.length; i++) {
        h = Math.imul(h ^ site.charCodeAt(i), 2654435761) >>> 0;
    }
    function rng(x) {
        let t = (h + Math.imul(x, 0x9e3779b9)) >>> 0;
        t = Math.imul(t ^ (t >>> 15), t | 1);
        t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    }
    function define(obj, prop, value) {
        try {
            Object.defineProperty(obj, prop, { get: () => value, configurable: true, enumerable: true });
        } catch (e) {}
    }

    define(Navigator.prototype, "hardwareConcurrency", 8);
    define(Navigator.prototype, "deviceMemory", 4);
    define(Navigator.prototype, "platform", "Linux armv8l");
    // Five, as Chrome on most Android phones reports; sites that read zero
    // here take the phone for a desktop.
    define(Navigator.prototype, "maxTouchPoints", 5);
    define(Navigator.prototype, "globalPrivacyControl", true);
    if ("getBattery" in Navigator.prototype) {
        try { delete Navigator.prototype.getBattery; } catch (e) {}
    }

    // About one value in 64 moves by one step; nobody sees it, hashes change.
    function farble(data) {
        for (let i = 0; i < data.length; i += 4) {
            if (rng(i) < 1 / 64) {
                const c = i + Math.floor(rng(i + 1) * 3);
                data[c] = data[c] ^ 1;
            }
        }
    }

    const getImageData = CanvasRenderingContext2D.prototype.getImageData;
    CanvasRenderingContext2D.prototype.getImageData = function () {
        const img = getImageData.apply(this, arguments);
        farble(img.data);
        return img;
    };
    function farbledCopy(canvas) {
        if (!canvas.width || !canvas.height) {
            return canvas;
        }
        const copy = document.createElement("canvas");
        copy.width = canvas.width;
        copy.height = canvas.height;
        const ctx = copy.getContext("2d");
        ctx.drawImage(canvas, 0, 0);
        const img = getImageData.call(ctx, 0, 0, copy.width, copy.height);
        farble(img.data);
        ctx.putImageData(img, 0, 0);
        return copy;
    }
    const toDataURL = HTMLCanvasElement.prototype.toDataURL;
    HTMLCanvasElement.prototype.toDataURL = function () {
        return toDataURL.apply(farbledCopy(this), arguments);
    };
    const toBlob = HTMLCanvasElement.prototype.toBlob;
    HTMLCanvasElement.prototype.toBlob = function () {
        return toBlob.apply(farbledCopy(this), arguments);
    };

    for (const GL of [self.WebGLRenderingContext, self.WebGL2RenderingContext]) {
        if (!GL) {
            continue;
        }
        const getParameter = GL.prototype.getParameter;
        GL.prototype.getParameter = function (p) {
            // UNMASKED_VENDOR_WEBGL and UNMASKED_RENDERER_WEBGL
            if (p === 0x9245) return "WebKit";
            if (p === 0x9246) return "WebKit WebGL";
            return getParameter.apply(this, arguments);
        };
        const readPixels = GL.prototype.readPixels;
        GL.prototype.readPixels = function () {
            readPixels.apply(this, arguments);
            const out = arguments[6];
            if (out && out.length) {
                farble(out);
            }
        };
    }

    if (self.AudioBuffer) {
        const getChannelData = AudioBuffer.prototype.getChannelData;
        const done = new WeakSet();
        AudioBuffer.prototype.getChannelData = function () {
            const data = getChannelData.apply(this, arguments);
            if (!done.has(data)) {
                done.add(data);
                for (let i = 0; i < data.length; i += 97) {
                    data[i] += (rng(i) - 0.5) * 1e-7;
                }
            }
            return data;
        };
    }
    if (self.AnalyserNode) {
        const getFloat = AnalyserNode.prototype.getFloatFrequencyData;
        AnalyserNode.prototype.getFloatFrequencyData = function (array) {
            getFloat.apply(this, arguments);
            for (let i = 0; i < array.length; i++) {
                array[i] += (rng(i) - 0.5) * 1e-4;
            }
        };
    }
})();
