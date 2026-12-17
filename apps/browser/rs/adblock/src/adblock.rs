// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

// From KDE Angelfish (src/rs/adblock/src/adblock.rs). Changes for Wild OS:
// the engine is built from an explicit list of files (the bundled snapshot
// or the last verified download from the Wild OS filter channel) instead of
// every file in a directory, and verify_ed25519 checks the channel's
// signature before any downloaded list is used.

use std::fs;
use std::io::Write;

use adblock::{
    lists::{FilterSet, ParseOptions},
    request::Request,
    Engine,
};
use ed25519_dalek::{Signature, Verifier, VerifyingKey};

use crate::adblock_debug;

struct Adblock {
    blocker: Option<Engine>,
    needs_save: bool,
    rules: usize,
}

/// Builds an engine from the given filter list files. Files that cannot be
/// read are skipped; with none readable the Adblock holds no engine.
fn new_adblock(files: &[String]) -> Box<Adblock> {
    // Without debug info: the rule text is not kept, which saves memory.
    let mut filter_set = FilterSet::new(false);
    let mut loaded = 0;
    let mut rules = 0;
    for path in files {
        match fs::read_to_string(path) {
            Ok(contents) => {
                rules += contents
                    .lines()
                    .filter(|l| !l.is_empty() && !l.starts_with('!') && !l.starts_with('['))
                    .count();
                filter_set.add_filter_list(contents, ParseOptions::default());
                loaded += 1;
            }
            Err(e) => adblock_debug!("Loading filter {} failed: {}", path, e),
        }
    }
    if loaded == 0 {
        return Box::new(Adblock { blocker: None, needs_save: false, rules: 0 });
    }
    Box::new(Adblock {
        blocker: Some(Engine::new_with_filter_set(filter_set)),
        needs_save: true,
        rules,
    })
}

/// Restores an engine saved by save(); much faster than parsing the lists.
fn load_adblock(path: &str, rules: usize) -> Box<Adblock> {
    let engine = match fs::read(path) {
        Ok(data) => {
            let mut engine = Engine::default();
            match engine.deserialize(&data) {
                Ok(()) => Some(engine),
                Err(e) => {
                    adblock_debug!("Failed to deserialize saved adblock data: {:?}", e);
                    None
                }
            }
        }
        Err(e) => {
            adblock_debug!("Failed to read adblock state from disk: {:?}", e);
            None
        }
    };
    Box::new(Adblock { blocker: engine, needs_save: false, rules })
}

/// True only if signature is a valid Ed25519 signature of message by the
/// 32 byte public key.
fn verify_ed25519(public_key: &[u8], message: &[u8], signature: &[u8]) -> bool {
    let Ok(key_bytes) = <[u8; 32]>::try_from(public_key) else {
        return false;
    };
    let Ok(sig_bytes) = <[u8; 64]>::try_from(signature) else {
        return false;
    };
    let Ok(key) = VerifyingKey::from_bytes(&key_bytes) else {
        return false;
    };
    key.verify(message, &Signature::from_bytes(&sig_bytes)).is_ok()
}

impl Adblock {
    fn should_block(&self, url: &str, source_url: &str, request_type: &str, method: &str) -> ffi::AdblockResult {
        if let Some(engine) = &self.blocker {
            if let Ok(request) = Request::new(url, source_url, request_type, method) {
                let result = engine.check_network_request(&request);
                return ffi::AdblockResult {
                    matched: result.should_block(),
                    important: result.important,
                    redirect: result.redirect.unwrap_or_default(),
                    rewritten_url: result.rewritten_url.unwrap_or_default(),
                };
            }
        }
        ffi::AdblockResult::default()
    }

    fn get_injected_script(&self, url: &str) -> String {
        self.blocker
            .as_ref()
            .map(|engine| engine.url_cosmetic_resources(url).injected_script)
            .unwrap_or_default()
    }

    /// Generic hiding selectors for this page, plus the site specific ones.
    fn get_cosmetic_filters(&self, url: &str, classes: &[String], ids: &[String]) -> Vec<String> {
        self.blocker
            .as_ref()
            .map(|engine| {
                let resources = engine.url_cosmetic_resources(url);
                let mut out: Vec<String> = resources.hide_selectors.into_iter().collect();
                if !resources.generichide {
                    out.extend(engine.hidden_class_id_selectors(classes, ids, &resources.exceptions));
                }
                out
            })
            .unwrap_or_default()
    }

    fn save(&self, path: &str) -> bool {
        let Some(engine) = &self.blocker else {
            return false;
        };
        let data = engine.serialize();
        match fs::File::create(path).and_then(|mut f| f.write_all(&data)) {
            Ok(()) => true,
            Err(e) => {
                adblock_debug!("Failed to write adblock cache: {:?}", e);
                false
            }
        }
    }

    fn is_valid(&self) -> bool {
        self.blocker.is_some()
    }

    fn needs_save(&self) -> bool {
        self.needs_save
    }

    fn rule_count(&self) -> usize {
        self.rules
    }
}

#[cxx::bridge]
mod ffi {
    #[derive(Default)]
    struct AdblockResult {
        matched: bool,
        important: bool,
        redirect: String,
        #[cxx_name = "rewrittenUrl"]
        rewritten_url: String,
    }

    extern "Rust" {
        type Adblock;

        #[cxx_name = "newAdblock"]
        fn new_adblock(files: &[String]) -> Box<Adblock>;
        #[cxx_name = "loadAdblock"]
        fn load_adblock(path: &str, rules: usize) -> Box<Adblock>;
        #[cxx_name = "verifyEd25519"]
        fn verify_ed25519(public_key: &[u8], message: &[u8], signature: &[u8]) -> bool;

        #[cxx_name = "isValid"]
        fn is_valid(self: &Adblock) -> bool;
        #[cxx_name = "needsSave"]
        fn needs_save(self: &Adblock) -> bool;
        #[cxx_name = "ruleCount"]
        fn rule_count(self: &Adblock) -> usize;
        #[cxx_name = "shouldBlock"]
        fn should_block(self: &Adblock, url: &str, source_url: &str, request_type: &str, method: &str) -> AdblockResult;
        #[cxx_name = "getCosmeticFilters"]
        fn get_cosmetic_filters(self: &Adblock, url: &str, classes: &[String], ids: &[String]) -> Vec<String>;
        #[cxx_name = "getInjectedScript"]
        fn get_injected_script(self: &Adblock, url: &str) -> String;
        fn save(self: &Adblock, path: &str) -> bool;
    }
}
