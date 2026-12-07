// The modulo of Int values, which comes back as BigInt. It is the % of JavaScript.
console.log("7 modulo 3, -7 modulo 3, 7 modulo -3 and -7 modulo -3, 1 -1 1 -1:", modulo(7n, 3n),
    modulo(-7n, 3n), modulo(7n, -3n), modulo(-7n, -3n));
console.log("6 modulo 3, 5 modulo -1 and the smallest Int modulo -1, 0 0 0:", modulo(6n, 3n),
    modulo(5n, -1n), modulo(-9223372036854775808n, -1n));
console.log("The I32 -7 modulo 3 and the smallest I32 modulo -1, -1 0:", modulo_i32(-7n, 3n),
    modulo_i32(-2147483648n, -1n));
console.log("The I64 -9 modulo 4 and the smallest I64 modulo -1, -1 0:", modulo_i64(-9n, 4n),
    modulo_i64(-9223372036854775808n, -1n));
console.log("The largest U32 modulo 10, 5:", modulo_u32(10));
console.log("The largest U64 modulo 10, 5:", modulo_u64(-1n, 10n));
console.log("The constant -7 modulo 2, -1:", modulo_constant());
console.log("10 + 7 modulo 4 and 7 modulo 4 * 3, 13 9:", add_of_modulo(10n, 7n, 4n),
    modulo_then_multiply(7n, 4n, 3n));
let isSame = true;
for (let a = -20n; a <= 20n; a += 1n) {
    for (let b = -20n; b <= 20n; b += 1n) {
        isSame = isSame && (b === 0n || modulo(a, b) === a % b);
    }
}
console.log("The same as the % of JavaScript from -20 to 20:", isSame);
// A division by zero stops the program.
try {
    modulo(1n, 0n);
    console.log("1 modulo 0 did not stop the program");
} catch (error) {
    console.log("1 modulo 0 stops the program:", error instanceof WebAssembly.RuntimeError);
}
// The remainder of the division that rounds down.
console.log("7 remainder 3, -7 remainder 3, 7 remainder -3 and -7 remainder -3, 1 2 -2 -1:", remainder(7n, 3n),
    remainder(-7n, 3n), remainder(7n, -3n), remainder(-7n, -3n));
console.log("-6 remainder 3, the smallest Int remainder -1 and remainder 3, 0 0 1:", remainder(-6n, 3n),
    remainder(-9223372036854775808n, -1n), remainder(-9223372036854775808n, 3n));
console.log("The I32 -7 remainder 3, 7 remainder -3 and the smallest I32 remainder -1, 2 -2 0:",
    remainder_i32(-7n, 3n), remainder_i32(7n, -3n), remainder_i32(-2147483648n, -1n));
console.log("The I64 -9 remainder 4, 3:", remainder_i64(-9n, 4n));
console.log("The largest U32 and U64 remainder 10, 5 5:", remainder_u32(10), remainder_u64(-1n, 10n));
console.log("The constant -7 remainder 2, 1:", remainder_constant());
console.log("The index before 0 of 5, 4:", previous_index(0n, 5n));
const floored = (a, b) => ((a % b) + b) % b;
console.log("Two remainders in one expression:", nested_remainder(-37n, 11n, 4n),
    floored(-37n, floored(11n, 4n)) + floored(floored(-37n, 4n), 11n));
let isFloored = true;
for (let a = -20n; a <= 20n; a += 1n) {
    for (let b = -20n; b <= 20n; b += 1n) {
        isFloored = isFloored && (b === 0n || (remainder(a, b) === floored(a, b)
            && remainder_i32(a, b) === floored(a, b)));
    }
}
console.log("The remainder rounded down from -20 to 20, as an Int and an I32:", isFloored);
try {
    remainder(1n, 0n);
    console.log("1 remainder 0 did not stop the program");
} catch (error) {
    console.log("1 remainder 0 stops the program:", error instanceof WebAssembly.RuntimeError);
}
