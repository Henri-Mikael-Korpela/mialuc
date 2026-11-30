// Runs a Mialu program that was built to WebAssembly with the JavaScript that calls it, and prints
// what that prints, for scripts/verify_programs.py:
//
//     node scripts/run_wasm.js <module.wasm> <module.wat> <client.js> [imports.js]
//
// The code runs as it does in the playground, tests/wasm/playground.html, so that an example prints
// the same in both: it is the body of an async function whose parameters are `Str`, `memory`, the
// functions of the module, `console` and `exports`, a whole number that is passed for an `i64`
// becomes a BigInt, and the imports file defines `imports`, the foreign procedures of the program.
// A change to how the playground runs code has to be made here too.
//
// The exit code is 0 when the code ran to its end, 1 when it threw, after the error was printed,
// and 2 when the arguments are wrong.

"use strict";

const fs = require("fs");

const AsyncFunction = Object.getPrototypeOf(async function () {}).constructor;

// Finds the types of the parameters of every exported function, in the text of the module, which
// the compiler writes with each function and each export on a line of its own. The module itself
// does not say it: WebAssembly cannot be asked for the type of a function yet.
function parseSignatures(wat) {
    const parameterTypes = new Map();
    for (const match of wat.matchAll(
        /^  \(func \(;(\d+);\) \(type \d+\)(?: \(param ([^)]*)\))?/gm)) {
        parameterTypes.set(Number(match[1]), match[2] === undefined ? [] : match[2].split(" "));
    }

    const signatures = new Map();
    for (const match of wat.matchAll(/^  \(export "([^"]*)" \(func (\d+)\)\)/gm)) {
        signatures.set(match[1], parameterTypes.get(Number(match[2])) ?? []);
    }
    return signatures;
}

// Mialu's `Int` is a 64-bit integer (`i64`), which WebAssembly takes from JavaScript only as a
// BigInt.
function toWasmArgument(argument, parameterType) {
    if (parameterType === "i64" && typeof argument === "number" && Number.isInteger(argument)) {
        return BigInt(argument);
    }
    return argument;
}

function wrapExport(name, exported, parameterTypes) {
    const wrapped = (...args) => exported(
        ...args.map((argument, i) => toWasmArgument(argument, parameterTypes[i])));
    Object.defineProperty(wrapped, "name", { value: name });
    return wrapped;
}

// Makes the function that reads a `Str`, which is the address of its bytes in the memory and their
// count, given as the array that a procedure returns or as two numbers. The memory is looked up
// when a string is read, because the imports are made before the module.
function makeStrReader(instance) {
    return function Str(...values) {
        const memory = instance.exports.memory;
        if (memory === undefined) {
            throw new Error("The program has no strings or arrays, so it has no memory.");
        }
        const [address, length] = values.length === 1 && Array.isArray(values[0])
            ? values[0] : values;
        if (values.length > 2 || Number.isInteger(address) === false
            || Number.isInteger(length) === false) {
            throw new TypeError("Str takes the [address, length] of a string, or the address and "
                + "the length as two arguments.");
        }
        return new TextDecoder().decode(new Uint8Array(memory.buffer, address, length));
    };
}

// A name can be a parameter if it is an identifier and not a reserved word, which the engine
// knows best.
function isParameterName(name) {
    try {
        new Function(name, "");
        return true;
    } catch {
        return false;
    }
}

// The text of a value that is passed to `console`.
function format(value, depth, seen) {
    switch (typeof value) {
    case "bigint":
        return `${value}n`;
    case "function":
        return `[Function: ${value.name || "(anonymous)"}]`;
    case "string":
        return depth === 0 ? value : JSON.stringify(value);
    case "object":
        break;
    default:
        return String(value);
    }
    if (value === null) {
        return "null";
    }
    if (value instanceof Error) {
        return `${value.name}: ${value.message}`;
    }
    // Objects can refer to themselves, and can be deep, so both are bounded.
    if (seen.has(value)) {
        return "[Circular]";
    }
    if (depth > 3) {
        return Array.isArray(value) ? "[Array]" : "[Object]";
    }
    seen.add(value);
    let text = "";
    if (Array.isArray(value)) {
        text = `[${value.map((item) => format(item, depth + 1, seen)).join(", ")}]`;
    } else {
        const entries = Object.entries(value)
            .map(([key, item]) => `${key}: ${format(item, depth + 1, seen)}`);
        text = entries.length === 0 ? "{}" : `{ ${entries.join(", ")} }`;
    }
    seen.delete(value);
    return text;
}

// What is printed is collected and written at the end, in the order that it was printed.
const lines = [];

function print(...values) {
    lines.push(values.map((value) => format(value, 0, new Set())).join(" "));
}

const programConsole = { debug: print, error: print, info: print, log: print, warn: print };

async function run(modulePath, textPath, clientPath, importsPath) {
    // The imports are made before the module, but they read its memory when they are called, so
    // they get an object that is given the exports afterwards.
    const instance = { exports: {} };
    let imports = {};
    if (importsPath !== undefined) {
        const make = new AsyncFunction("Str", "instance", "console",
            `${fs.readFileSync(importsPath, "utf8")}\n;return imports;`);
        imports = await make(makeStrReader(instance), instance, programConsole);
    }
    const { instance: created } = await WebAssembly.instantiate(
        fs.readFileSync(modulePath), imports);
    instance.exports = created.exports;
    const signatures = parseSignatures(fs.readFileSync(textPath, "utf8"));
    const exports = {};
    for (const [name, exported] of Object.entries(created.exports)) {
        if (typeof exported === "function") {
            exports[name] = wrapExport(name, exported, signatures.get(name) ?? []);
        }
    }

    // The names of the program come after `Str` and `memory`, so that they win if it has them.
    const names = Object.keys(exports).filter(isParameterName);
    const client = new AsyncFunction("Str", "memory", ...names, "console", "exports",
        fs.readFileSync(clientPath, "utf8"));
    await client(makeStrReader(instance), created.exports.memory,
        ...names.map((name) => exports[name]), programConsole, exports);
}

async function main(paths) {
    if (paths.length < 3 || paths.length > 4) {
        process.stderr.write(
            "usage: node scripts/run_wasm.js <module.wasm> <module.wat> <client.js> "
            + "[imports.js]\n");
        return 2;
    }
    let status = 0;
    try {
        await run(...paths);
    } catch (error) {
        print(error);
        status = 1;
    }
    process.stdout.write(lines.map((line) => `${line}\n`).join(""));
    return status;
}

// The exit code is set and the process is left to end by itself, so that what was written to a pipe
// is not cut off.
main(process.argv.slice(2)).then((status) => {
    process.exitCode = status;
});
