.pragma library

// Works out a sum typed on the keys: numbers, + − × ÷ and %, with × and ÷
// before + and −. No eval: only these tokens are understood.

function tokens(text) {
    const out = []
    let number = ""
    for (const ch of text) {
        if ((ch >= "0" && ch <= "9") || ch === ".") {
            number += ch
            continue
        }
        if (number.length > 0) { out.push(parseFloat(number)); number = "" }
        if (ch === "%") {
            if (out.length > 0 && typeof out[out.length - 1] === "number") out[out.length - 1] /= 100
        } else if ("+−×÷".indexOf(ch) >= 0) {
            out.push(ch)
        }
    }
    if (number.length > 0) out.push(parseFloat(number))
    return out
}

function evaluate(text) {
    const t = tokens(text)
    if (t.length === 0) return NaN
    // A leading minus applies to the first number.
    if (t[0] === "−" && typeof t[1] === "number") { t.splice(0, 2, -t[1]) }
    while (t.length > 0 && typeof t[t.length - 1] !== "number") t.pop()
    const stack = [t[0]]
    for (let i = 1; i < t.length; i += 2) {
        const op = t[i], n = t[i + 1]
        if (op === "×") stack.push(stack.pop() * n)
        else if (op === "÷") stack.push(stack.pop() / n)
        else if (op === "+") stack.push(n)
        else if (op === "−") stack.push(-n)
    }
    return stack.reduce((a, b) => a + b, 0)
}

// Up to ten significant digits, no float noise (0.1 + 0.2 shows 0.3).
function format(value) {
    if (!isFinite(value)) return "Not a number"
    const rounded = parseFloat(value.toPrecision(10))
    return rounded.toLocaleString(Qt.locale(), "f", Math.max(0, Math.min(8, decimals(rounded))))
}

function decimals(v) {
    const s = String(v)
    const i = s.indexOf(".")
    return i < 0 ? 0 : s.length - i - 1
}
