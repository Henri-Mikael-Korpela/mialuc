// A language server for Mialu, which speaks the Language Server Protocol over the standard input
// and output, so any editor that has a client for it can use it. It has two features. The first is
// a code lens above the definition of each struct that says how large the struct is in memory:
//
//     Size: 24 bytes | Alignment: 8 bytes
//
// The second is a hover: resting the pointer on the name of a constant, a global variable, a
// parameter or a variable shows its type, such as `LIMIT: untyped Int`. A constant that is a string
// that `++` joined when the program was compiled shows the text it was joined to as well.
//
// A third feature is the outline of a document, the definitions with the fields and the members
// below them, from `mialuc dump-outline`.
//
// A fifth is an inline hint after the `::` of a constant that shows the value that the compiler
// worked out for it, from the same `dump-types`.
//
// A fourth is diagnostics: a moment after a document is opened or changed, the server checks it with
// the compiler and publishes the error, with `textDocument/publishDiagnostics`, so that the editor
// marks it in the code and lists it as a problem while it is typed, without a build.
//
// The server does not work any of that out itself. It asks the compiler, which knows the layouts
// and the types: `mialuc dump-struct-sizes <file>` prints a line for each struct and `mialuc
// dump-types <file>` a line for each name, see docs/mialu-cli.md. The text of an open document is
// written to a temporary file first, so the answers follow what is typed and not only what was
// saved. The compiler is told where the document is with `--source-path`, so that it finds the
// other files of its package and the packages that it imports, which it reads as they are saved.
//
// Plain JavaScript that uses only Node.js, so there is nothing to build and nothing to install with
// a package manager, like the other extensions in editors/.
//
// The path of the compiler is `initializationOptions.compilerPath`, otherwise the environment
// variable `MIALUC`, otherwise `mialuc` on the PATH. `initializationOptions.rootDirectory` is the
// folder that the imports of packages are relative to, which is given to the compiler with
// `--root`; without it, they are relative to the folder of each document.

"use strict";

const childProcess = require("child_process");
const fs = require("fs");
const os = require("os");
const path = require("path");
const url = require("url");

// The error codes of JSON-RPC and of the protocol that this server answers with.
const ERROR_METHOD_NOT_FOUND = -32601;
const ERROR_SERVER_NOT_INITIALIZED = -32002;

// How a document is kept in sync: the whole text is sent on every change.
const TEXT_DOCUMENT_SYNC_FULL = 1;

/**
 * The open documents by URI: the text, and the lenses and the names with their types that were made
 * from the last text that the compiler accepted, which are used while the text does not compile.
 */
const documents = new Map();

const state = {
    compilerPath: process.env.MIALUC || "mialuc",
    rootDirectory: "",
    isInitialized: false,
    isShutdown: false,
};

/**
 * Writes one message, framed with a header that has its length in bytes, as the protocol says.
 */
function send(message) {
    const body = Buffer.from(JSON.stringify({ jsonrpc: "2.0", ...message }), "utf8");
    process.stdout.write(`Content-Length: ${body.length}\r\n\r\n`);
    process.stdout.write(body);
}

function reply(id, result) {
    send({ id, result });
}

function replyError(id, code, message) {
    send({ id, error: { code, message } });
}

/**
 * Turns the output of `mialuc dump-struct-sizes` into code lenses. A line of the output is the line
 * of the definition counted from 1, the name, the size and the alignment, separated by tabs. A
 * line that is not like that is skipped.
 */
function lensesFromOutput(output) {
    const lenses = [];
    for (const row of output.split("\n")) {
        const [lineText, name, sizeText, alignmentText] = row.trim().split("\t");
        const line = Number(lineText);
        if (!Number.isInteger(line) || line < 1 || !name || sizeText === undefined ||
            alignmentText === undefined) {
            continue;
        }
        const position = { line: line - 1, character: 0 };
        lenses.push({
            range: { start: position, end: position },
            // A lens needs a command to be shown. This one has no name, so it does nothing when it
            // is clicked, and is only the text.
            command: {
                title: `Size: ${sizeText} bytes | Alignment: ${alignmentText} bytes`,
                command: "",
            },
        });
    }
    return lenses;
}

/**
 * Gives the text of `quoted`, which is a string in double quotes as `dump-types` writes it, with a
 * backslash before a backslash, a double quote and a control character, or the empty string when it
 * is not one. Three dots after the closing quote say that the compiler cut the text, and are kept.
 */
function unquote(quoted) {
    const match = /^"((?:[^"\\]|\\.)*)"(\.\.\.)?$/s.exec(quoted);
    if (match === null) {
        return "";
    }
    const text = match[1].replace(/\\(x[0-9A-Fa-f]{2}|.)/g, (all, escape) => {
        switch (escape[0]) {
            case "n": return "\n";
            case "r": return "\r";
            case "t": return "\t";
            case "x": return String.fromCharCode(parseInt(escape.slice(1), 16));
            default: return escape;
        }
    });
    return text + (match[2] ?? "");
}

/**
 * The note of a line of `mialuc dump-types` for a rune that is given to a parameter of the type
 * `Byte`, which is the byte that it is without a cast. The line is for the inline hint that shows
 * the `cast(Byte)` that is not in the code, and it is not a name to hover.
 */
const IMPLICIT_CAST_NOTE = "implicit cast";

/**
 * Turns the output of `mialuc dump-types` into the names with their types. A line of the output is
 * the line and the column of a name, both counted from 1 in bytes, the length of the name in bytes,
 * the name and the type, a note that some lines have, and after it the value of a constant that is
 * a string that `++` joined, as a string in double quotes, its documentation, and the signature of
 * the polymorphic procedure that a call calls a specialization of, separated by tabs. A line that
 * is not like that is skipped.
 */
function namesFromOutput(output) {
    const names = [];
    for (const row of output.split("\n")) {
        const [lineText, columnText, lengthText, name, type, note, value, doc, polymorphic] =
            row.replace(/\r$/, "").split("\t");
        const line = Number(lineText);
        const column = Number(columnText);
        const length = Number(lengthText);
        if (!Number.isInteger(line) || line < 1 || !Number.isInteger(column) || column < 1 ||
            !Number.isInteger(length) || length < 1 || !name || !type) {
            continue;
        }
        names.push({
            line: line - 1,
            column: column - 1,
            length,
            name,
            type,
            note: note ?? "",
            value: value ?? "",
            doc: unquote(doc ?? ""),
            polymorphic: polymorphic ?? "",
        });
    }
    return names;
}

// The kinds of symbols of the protocol that the kinds of `mialuc dump-outline` are shown as.
const SYMBOL_KINDS = {
    procedure: 12, // Function
    struct: 23,    // Struct
    enum: 10,      // Enum
    attribute: 11, // Interface, which is what editors show annotations as
    constant: 14,  // Constant
    variable: 13,  // Variable
    field: 8,      // Field
    member: 22,    // EnumMember
};

/**
 * Turns the output of `mialuc dump-outline` into the document symbols of `text`. A line of the
 * output is the depth, 0 for a definition and 1 for a field or a member, the kind, the line and the
 * column of the name, both counted from 1 in bytes, the length of the name in bytes and the name,
 * separated by tabs. A line that is not like that is skipped. The range of a definition goes from
 * its name to the last line that is not empty before the next definition, and the range of what is
 * in it is its name.
 */
function symbolsFromOutput(output, text) {
    const lines = text.split("\n").map((line) => line.replace(/\r$/, ""));
    const rows = [];
    for (const row of output.split("\n")) {
        const [depthText, kind, lineText, columnText, lengthText, name] =
            row.replace(/\r$/, "").split("\t");
        const depth = Number(depthText);
        const line = Number(lineText);
        const column = Number(columnText);
        const length = Number(lengthText);
        if ((depth !== 0 && depth !== 1) || SYMBOL_KINDS[kind] === undefined ||
            !Number.isInteger(line) || line < 1 || line > lines.length ||
            !Number.isInteger(column) || column < 1 || !Number.isInteger(length) || length < 1 ||
            !name) {
            continue;
        }
        // The columns are bytes of UTF-8 and the protocol counts UTF-16 code units.
        const bytes = Buffer.from(lines[line - 1], "utf8");
        const start = bytes.toString("utf8", 0, column - 1).length;
        rows.push({
            depth, kind, name, line: line - 1,
            start, end: start + bytes.toString("utf8", column - 1, column - 1 + length).length,
        });
    }

    const symbols = [];
    for (let i = 0; i < rows.length; i += 1) {
        const row = rows[i];
        const selectionRange = {
            start: { line: row.line, character: row.start },
            end: { line: row.line, character: row.end },
        };
        const symbol = {
            name: row.name, kind: SYMBOL_KINDS[row.kind], range: selectionRange, selectionRange,
        };
        if (row.depth === 0) {
            let next = i + 1;
            while (next < rows.length && rows[next].depth !== 0) {
                next += 1;
            }
            let last = next < rows.length ? rows[next].line - 1 : lines.length - 1;
            while (last > row.line && lines[last].trim() === "") {
                last -= 1;
            }
            symbol.range = {
                start: selectionRange.start,
                end: { line: last, character: lines[last].length },
            };
            symbol.children = [];
            symbols.push(symbol);
        } else if (symbols.length > 0) {
            symbols[symbols.length - 1].children.push(symbol);
        }
    }
    return symbols;
}

/**
 * Returns the path of the file that the document `uri` is, or null when it is not a file, such as
 * a document that was never saved.
 */
function documentPath(uri) {
    try {
        return url.fileURLToPath(uri);
    } catch (error) {
        return null;
    }
}

/**
 * Returns the arguments of the compiler that run `command` on `file`, which has the text of the
 * document `uri`.
 */
function compilerArguments(command, file, uri) {
    const options = [];
    if (state.rootDirectory !== "") {
        options.push("--root", state.rootDirectory);
    }
    const sourcePath = documentPath(uri);
    if (sourcePath !== null) {
        options.push("--source-path", sourcePath);
    }
    return [command, ...options, file];
}

/**
 * Runs the compiler with `command` on `text`, the text of the document `uri`. Resolves to what the
 * compiler printed, or to null when the compiler does not accept the text, such as while it is
 * being typed, or cannot be run.
 */
function compilerRun(command, text, uri) {
    return new Promise((resolve) => {
        let directory;
        try {
            directory = fs.mkdtempSync(path.join(os.tmpdir(), "mialu-lsp-"));
            fs.writeFileSync(path.join(directory, "document.mu"), text, "utf8");
        } catch (error) {
            resolve(null);
            return;
        }
        const file = path.join(directory, "document.mu");
        childProcess.execFile(state.compilerPath, compilerArguments(command, file, uri),
            { timeout: 10000, windowsHide: true }, (error, stdout) => {
                fs.rmSync(directory, { recursive: true, force: true });
                resolve(error ? null : stdout);
            });
    });
}

/**
 * Turns what the compiler printed to the standard error into diagnostics of `text`. An error is
 * laid out like an error of Rust:
 *
 *     error[E0101]: the title
 *      --> <file>:<line>:<column>
 *       |
 *     3 |     the line of the source
 *       |     ^^^^ the label
 *       |
 *       = note: the note
 *       = help: the help
 *
 * The line and the column are counted from 1, the column in bytes. An error that is about the whole
 * program has the file only, and is shown on the first line. The compiler stops at the first error,
 * so there is one. The range is the carets, or the word at the place of the error when there are
 * none, and the columns are converted from bytes of UTF-8 to UTF-16 code units. The message is the
 * title, and the note and the help under it.
 */
function diagnosticsFromErrors(errors, file, text) {
    const lines = text.split("\n").map((line) => line.replace(/\r$/, ""));
    const rows = errors.split("\n").map((row) => row.replace(/\r$/, ""));
    const diagnostics = [];
    for (let i = 0; i < rows.length; i += 1) {
        const header = /^error\[(E\d+)\]: (.*)$/.exec(rows[i]);
        if (header === null) {
            continue;
        }
        let end = i + 1;
        while (end < rows.length && !/^error\[/.test(rows[end])) {
            end += 1;
        }
        const block = rows.slice(i + 1, end);
        i = end - 1;

        // The path ends with the line and the column, and may have colons itself, as in C:\dir.
        const arrow = block.map((row) => /^\s*--> (.+?)(?::(\d+):(\d+))?$/.exec(row))
            .find((match) => match !== null);
        // An error in another file, which this document imports, is not one of this document.
        if (arrow === undefined || arrow[1] !== file) {
            continue;
        }
        let line = 0;
        let column = 0;
        if (arrow[2] !== undefined) {
            line = Math.min(Math.max(Number(arrow[2]), 1), lines.length) - 1;
            column = Number(arrow[3]) - 1;
        }
        const carets = block.map((row) => /^\s*\|\s*(\^+)/.exec(row)).find((match) => match !== null);

        const hints = [];
        for (const row of block) {
            const hint = /^\s*= (note|help): (.*)$/.exec(row);
            if (hint !== null) {
                hints.push(`${hint[1]}: ${hint[2]}`);
            } else if (hints.length > 0 && /^\s+\S/.test(row) && !/^\s*[|=]|-->/.test(row)) {
                // The text of a note that is broken into lines.
                hints[hints.length - 1] += ` ${row.trim()}`;
            }
        }

        const bytes = Buffer.from(lines[line], "utf8");
        const start = bytes.toString("utf8", 0, Math.min(column, bytes.length)).length;
        let length = 1;
        if (carets !== undefined) {
            length = carets[1].length;
        } else {
            const word = /^\w+/.exec(lines[line].slice(start));
            length = word === null ? 1 : word[0].length;
        }
        diagnostics.push({
            range: {
                start: { line, character: start },
                end: { line, character: Math.max(Math.min(start + length, lines[line].length), start) },
            },
            severity: 1, // Error
            code: header[1],
            source: "mialuc",
            message: [header[2], ...hints].join("\n"),
        });
    }
    return diagnostics;
}

/**
 * Checks `text`, the text of the document `uri`, with the compiler. Resolves to the diagnostics, an
 * empty list when the text is accepted, or to null when the compiler cannot be run or does not
 * answer in time. An error of another file of the program is not one of the document.
 */
function diagnosticsCompute(text, uri) {
    return new Promise((resolve) => {
        let directory;
        let file;
        try {
            directory = fs.mkdtempSync(path.join(os.tmpdir(), "mialu-lsp-"));
            file = path.join(directory, "document.mu");
            fs.writeFileSync(file, text, "utf8");
        } catch (error) {
            resolve(null);
            return;
        }
        childProcess.execFile(state.compilerPath, compilerArguments("dump-types", file, uri),
            { timeout: 10000, windowsHide: true }, (error, stdout, stderr) => {
                fs.rmSync(directory, { recursive: true, force: true });
                if (!error) {
                    resolve([]);
                } else if (error.code === 1) {
                    // The compiler names the document by the path that it was given.
                    resolve(diagnosticsFromErrors(stderr, documentPath(uri) ?? file, text));
                } else {
                    resolve(null);
                }
            });
    });
}

/** How long after the last change the document is checked, so that typing does not run it often. */
const DIAGNOSTICS_DELAY_MS = 300;

/**
 * Checks a document and publishes what is wrong with it, which replaces what was published before.
 * A check for a text that is not the text any more is dropped, since a newer one follows it.
 */
async function diagnosticsPublish(uri) {
    const document = documents.get(uri);
    if (document === undefined) {
        return;
    }
    const text = document.text;
    const diagnostics = await diagnosticsCompute(text, uri);
    if (diagnostics !== null && documents.get(uri) === document && document.text === text) {
        send({ method: "textDocument/publishDiagnostics", params: { uri, diagnostics } });
    }
}

/** Checks a document after `delay` milliseconds, or later when it changes again before that. */
function diagnosticsSchedule(uri, delay = DIAGNOSTICS_DELAY_MS) {
    const document = documents.get(uri);
    if (document === undefined) {
        return;
    }
    clearTimeout(document.timer);
    document.timer = setTimeout(() => {
        diagnosticsPublish(uri).catch(() => {});
    }, delay);
}

/**
 * Asks the compiler for the sizes of the structs of `text`, the text of the document `uri`.
 * Resolves to the lenses, or to null when the compiler does not accept the text.
 */
async function lensesCompute(text, uri) {
    const output = await compilerRun("dump-struct-sizes", text, uri);
    return output === null ? null : lensesFromOutput(output);
}

/**
 * Returns `code` as a fenced block of code that is highlighted as Mialu. The fence is longer than
 * any run of backticks in the code, so that a string of backticks cannot end the block early.
 */
function codeBlock(code) {
    const runs = code.match(/`+/g) ?? [];
    const fence = "`".repeat(Math.max(3, ...runs.map((run) => run.length + 1)));
    return `${fence}mialu\n${code}\n${fence}`;
}

/**
 * Asks the compiler for the types of the names of `text`, the text of the document `uri`.
 * Resolves to the names, or to null when the compiler does not accept the text.
 */
async function namesCompute(text, uri) {
    const output = await compilerRun("dump-types", text, uri);
    return output === null ? null : namesFromOutput(output);
}

/**
 * Answers a hover: the type of the name that `position` is on, or null when it is on no name that
 * has a type. The columns of the compiler are bytes of UTF-8 and the protocol counts UTF-16 code
 * units, so they are converted. While the text does not compile, the names of the last text that
 * did are used, and a name is only shown where the text still has it.
 */
async function hover(uri, position) {
    const document = documents.get(uri);
    if (document === undefined) {
        return null;
    }
    const text = document.text;
    const names = await namesCompute(text, uri);
    if (names !== null && document.text === text) {
        document.names = names;
    }

    const lineText = document.text.split("\n")[position.line]?.replace(/\r$/, "");
    if (lineText === undefined) {
        return null;
    }
    const offset = Buffer.byteLength(lineText.slice(0, position.character), "utf8");
    const bytes = Buffer.from(lineText, "utf8");
    for (const entry of document.names) {
        if (entry.line !== position.line || offset < entry.column ||
            offset >= entry.column + entry.length || entry.note === IMPLICIT_CAST_NOTE) {
            continue;
        }
        if (bytes.toString("utf8", entry.column, entry.column + entry.length) !== entry.name) {
            continue;
        }
        const start = bytes.toString("utf8", 0, entry.column).length;
        let value = codeBlock(`${entry.name}: ${entry.type}`);
        if (entry.name === "context") {
            // The keyword is a name too, of the hidden parameter, so it has a type, and a meaning.
            value += "\n" + KEYWORD_DESCRIPTIONS.get("context") + "\n";
        }
        if (entry.doc !== "") {
            // The documentation comment of the item is its description, and is markdown.
            value += "\n" + entry.doc + "\n";
        }
        if (entry.note !== "") {
            // The note is the array or slice that the name is an element of, declared like any
            // other name, so it is code too, and is highlighted as such.
            value += "\nelement of\n" + codeBlock(entry.note);
        }
        if (entry.value !== "") {
            // The text that the constant was joined to, as a string literal, so it is code too.
            value += "\nvalue\n" + codeBlock(entry.value);
        }
        if (entry.polymorphic !== "") {
            // The type of a call of a polymorphic procedure is the signature of the specialization
            // that it calls, with the types that were deduced, and the procedure as it is written
            // has its type parameters.
            value += "\nspecialization of\n" + codeBlock(`${entry.name}: ${entry.polymorphic}`);
        }
        return {
            contents: { kind: "markdown", value },
            range: {
                start: { line: position.line, character: start },
                end: { line: position.line, character: start + entry.name.length },
            },
        };
    }
    return keywordHover(bytes, offset, position.line);
}

/**
 * What the keywords that are not names of anything are, for the hover that is on them, which the
 * compiler has no line for. `attr` defines an attribute, `type_id` is the type of a type
 * parameter, which a reader meets in the signature of a polymorphic procedure or struct, and
 * `type_of` gives the type of something.
 */
const KEYWORD_DESCRIPTIONS = new Map([
    ["attr", "The word that starts the definition of an attribute, as in `key :: attr(name: Str)`: "
        + "metadata that is attached to a field of a struct, as in `#(key(\"id\"))`."],
    ["context", "The context of the procedure: the hidden first parameter that every procedure of the "
        + "language has, except for the foreign ones, a pointer to a `Context`, which has the current "
        + "allocator, as in `context.allocator`, an `Allocator` that is a general purpose one until it is "
        + "replaced. A call of "
        + "a procedure gives it the context of the caller."],
    ["transmute", "The operator that reinterprets the memory of a value as another type, without a copy, "
        + "as in `transmute([]Byte)text`, which gives the bytes of a `Str`. It is written before its "
        + "operand like `cast`, and the slice views the memory of the string."],
    ["type_id", "The type of a type parameter, as in `$T: type_id`: the parameter is a type, which "
        + "each call or use gives, and the procedure or the struct is polymorphic."],
    ["type_of", "The type of a member ID or of an expression, which is not evaluated, as in "
        + "`match type_of(id) ->`, whose cases are types, or `zero(type_of(id))`, which gives it "
        + "to a `type_id` parameter."],
]);

/**
 * Answers a hover on a keyword of `KEYWORD_DESCRIPTIONS` that the byte `offset` of the line
 * `bytes`, the line `line` of the document, is on, or null when it is on none.
 */
function keywordHover(bytes, offset, line) {
    const isWordByte = (byte) => (byte >= 0x30 && byte <= 0x39) || (byte >= 0x41 && byte <= 0x5A)
        || (byte >= 0x61 && byte <= 0x7A) || byte === 0x5F;
    if (offset >= bytes.length || !isWordByte(bytes[offset])) {
        return null;
    }
    let start = offset;
    while (start > 0 && isWordByte(bytes[start - 1])) {
        start -= 1;
    }
    let end = offset;
    while (end < bytes.length && isWordByte(bytes[end])) {
        end += 1;
    }
    const word = bytes.toString("utf8", start, end);
    const description = KEYWORD_DESCRIPTIONS.get(word);
    if (description === undefined) {
        return null;
    }
    // The bytes before the word are ASCII or not, so the characters are counted from them.
    const character = bytes.toString("utf8", 0, start).length;
    return {
        contents: { kind: "markdown", value: codeBlock(word) + "\n" + description },
        range: {
            start: { line, character },
            end: { line, character: character + word.length },
        },
    };
}

/** The most characters of a value that an inline hint shows, which is cut with an ellipsis. */
const INLAY_VALUE_CHARACTERS_MAX = 80;

/**
 * Answers a request for the inline hints of the lines of `range`: after the `::` of a constant, or
 * the second `:` of a typed one, the value that the compiler worked out for it, such as the text
 * that `VERSION_STRING :: int_to_str(MAJOR) ++ '.' ++ int_to_str(MINOR)` makes. A constant that is
 * written as its value, such as `LIMIT :: 100`, has no hint, since it would say the same. Before a
 * rune that is given to a `Byte` parameter, as in `find(name, '.')`, there is the `cast(Byte)` that
 * the compiler makes, with `data` set to `implicitCast`. The names are the ones of the last text
 * that compiled while the text does not.
 */
async function inlayHints(uri, range) {
    const document = documents.get(uri);
    if (document === undefined) {
        return [];
    }
    const text = document.text;
    const names = await namesCompute(text, uri);
    if (names !== null && document.text === text) {
        document.names = names;
    }

    const lines = document.text.split("\n").map((line) => line.replace(/\r$/, ""));
    const hints = [];
    for (const entry of document.names) {
        if (entry.note === IMPLICIT_CAST_NOTE) {
            // A rune that is given to a `Byte` parameter is the byte that it is, and the hint shows
            // the cast that the compiler makes, in front of the argument.
            if (entry.line < range.start.line || entry.line > range.end.line ||
                entry.line >= lines.length) {
                continue;
            }
            const bytes = Buffer.from(lines[entry.line], "utf8");
            if (bytes.toString("utf8", entry.column, entry.column + entry.length) !== entry.name) {
                continue;
            }
            hints.push({
                position: {
                    line: entry.line,
                    character: bytes.toString("utf8", 0, entry.column).length,
                },
                label: `cast(${entry.type})`,
                tooltip: `${entry.name} is converted to a ${entry.type} where it is given to a ` +
                    "parameter of that type, as if cast(" + entry.type + ") were written",
                paddingLeft: false,
                paddingRight: false,
                data: "implicitCast",
            });
            continue;
        }
        if (entry.value === "" || entry.line < range.start.line || entry.line > range.end.line ||
            entry.line >= lines.length) {
            continue;
        }
        const lineText = lines[entry.line];
        const bytes = Buffer.from(lineText, "utf8");
        if (bytes.toString("utf8", entry.column, entry.column + entry.length) !== entry.name) {
            continue;
        }
        // Only a definition has the operator right after its name, and a use does not.
        const start = bytes.toString("utf8", 0, entry.column).length + entry.name.length;
        const operator = /^(?:\s*::|\s*:[^:=]+:)/.exec(lineText.slice(start));
        if (operator === null) {
            continue;
        }
        if (lineText.slice(start + operator[0].length).trim() === entry.value) {
            continue;
        }
        const shown = entry.value.length > INLAY_VALUE_CHARACTERS_MAX ?
            entry.value.slice(0, INLAY_VALUE_CHARACTERS_MAX) + "…" : entry.value;
        hints.push({
            position: { line: entry.line, character: start + operator[0].length },
            label: `⇒ ${shown}`,
            tooltip: `The value of ${entry.name}, worked out when the program is compiled`,
            paddingLeft: false,
            paddingRight: true,
        });
    }
    return hints;
}

async function codeLens(uri) {
    const document = documents.get(uri);
    if (document === undefined) {
        return [];
    }
    const text = document.text;
    const lenses = await lensesCompute(text, uri);
    // The text can have changed while the compiler ran. Its lenses are then for the old text, and
    // the editor asks again after a change.
    if (lenses !== null && document.text === text) {
        document.lenses = lenses;
    }
    return document.lenses;
}

/**
 * Answers the outline of a document. While the text does not compile, the symbols of the last text
 * that did are kept.
 */
async function documentSymbol(uri) {
    const document = documents.get(uri);
    if (document === undefined) {
        return [];
    }
    const text = document.text;
    const output = await compilerRun("dump-outline", text, uri);
    if (output !== null && document.text === text) {
        document.symbols = symbolsFromOutput(output, text);
    }
    return document.symbols;
}

function documentSet(uri, text) {
    const document = documents.get(uri);
    if (document === undefined) {
        documents.set(uri, { text, lenses: [], names: [], symbols: [], timer: undefined });
    } else {
        document.text = text;
    }
    diagnosticsSchedule(uri);
}

/**
 * Answers a request, which has an `id`, or handles a notification, which has none.
 */
async function handle(message) {
    const { id, method, params } = message;
    const isRequest = id !== undefined;

    if (method === "initialize") {
        const compilerPath = params?.initializationOptions?.compilerPath;
        if (typeof compilerPath === "string" && compilerPath !== "") {
            state.compilerPath = compilerPath;
        }
        const rootDirectory = params?.initializationOptions?.rootDirectory;
        if (typeof rootDirectory === "string") {
            state.rootDirectory = rootDirectory;
        }
        state.isInitialized = true;
        reply(id, {
            capabilities: {
                textDocumentSync: {
                    openClose: true,
                    change: TEXT_DOCUMENT_SYNC_FULL,
                    save: true,
                },
                codeLensProvider: { resolveProvider: false },
                hoverProvider: true,
                inlayHintProvider: true,
                documentSymbolProvider: true,
            },
            serverInfo: { name: "mialu-lsp", version: "0.0.1" },
        });
        return;
    }
    if (method === "exit") {
        process.exit(state.isShutdown ? 0 : 1);
    }
    if (isRequest && !state.isInitialized) {
        replyError(id, ERROR_SERVER_NOT_INITIALIZED, "The server is not initialized.");
        return;
    }

    switch (method) {
    case "initialized":
        break;
    case "shutdown":
        state.isShutdown = true;
        reply(id, null);
        break;
    case "textDocument/didOpen":
        documentSet(params.textDocument.uri, params.textDocument.text);
        break;
    case "textDocument/didChange": {
        // The synchronization is full, so the last change has the whole text.
        const changes = params.contentChanges;
        documentSet(params.textDocument.uri, changes[changes.length - 1].text);
        break;
    }
    case "textDocument/didSave":
        // The other documents may use what was saved, which the compiler reads from the file.
        for (const uri of documents.keys()) {
            diagnosticsSchedule(uri);
        }
        break;
    case "textDocument/didClose": {
        const uri = params.textDocument.uri;
        clearTimeout(documents.get(uri)?.timer);
        documents.delete(uri);
        // What was published for a document that is closed is taken away.
        send({ method: "textDocument/publishDiagnostics", params: { uri, diagnostics: [] } });
        break;
    }
    case "textDocument/codeLens":
        reply(id, await codeLens(params.textDocument.uri));
        break;
    case "textDocument/hover":
        reply(id, await hover(params.textDocument.uri, params.position));
        break;
    case "textDocument/documentSymbol":
        reply(id, await documentSymbol(params.textDocument.uri));
        break;
    case "textDocument/inlayHint":
        reply(id, await inlayHints(params.textDocument.uri, params.range));
        break;
    default:
        // A request must be answered, and a notification that is not known is ignored.
        if (isRequest) {
            replyError(id, ERROR_METHOD_NOT_FOUND, `${method} is not supported.`);
        }
    }
}

/**
 * Cuts the messages out of the input as they arrive. A message is a header with `Content-Length`,
 * an empty line and a body of that many bytes of JSON, and a chunk can end anywhere in it.
 */
let pending = Buffer.alloc(0);
process.stdin.on("data", (chunk) => {
    pending = Buffer.concat([pending, chunk]);
    for (;;) {
        const headerEnd = pending.indexOf("\r\n\r\n");
        if (headerEnd === -1) {
            return;
        }
        const match = /Content-Length: *(\d+)/i.exec(pending.subarray(0, headerEnd).toString("ascii"));
        if (match === null) {
            // Not a message, so the rest cannot be trusted to be one either.
            pending = Buffer.alloc(0);
            return;
        }
        const bodyStart = headerEnd + 4;
        const bodyEnd = bodyStart + Number(match[1]);
        if (pending.length < bodyEnd) {
            return;
        }
        const body = pending.subarray(bodyStart, bodyEnd).toString("utf8");
        pending = pending.subarray(bodyEnd);
        let message;
        try {
            message = JSON.parse(body);
        } catch (error) {
            continue;
        }
        handle(message).catch((error) => {
            if (message.id !== undefined) {
                replyError(message.id, -32603, String(error?.message ?? error));
            }
        });
    }
});
process.stdin.on("end", () => process.exit(0));
