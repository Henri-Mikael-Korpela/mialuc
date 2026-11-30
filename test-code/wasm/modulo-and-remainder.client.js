// The modulo of Int values, which comes back as BigInt. It is the % of JavaScript.
console.log("7 mod 3, -7 mod 3, 7 mod -3 and -7 mod -3, 1 -1 1 -1:", modulo(7n, 3n),
    modulo(-7n, 3n), modulo(7n, -3n), modulo(-7n, -3n));
console.log("6 mod 3, 5 mod -1 and the smallest Int mod -1, 0 0 0:", modulo(6n, 3n),
    modulo(5n, -1n), modulo(-9223372036854775808n, -1n));
console.log("The I32 -7 mod 3 and the smallest I32 mod -1, -1 0:", modulo_i32(-7n, 3n),
    modulo_i32(-2147483648n, -1n));
console.log("The I64 -9 mod 4 and the smallest I64 mod -1, -1 0:", modulo_i64(-9n, 4n),
    modulo_i64(-9223372036854775808n, -1n));
console.log("The largest U32 mod 10, 5:", modulo_u32(10));
console.log("The largest U64 mod 10, 5:", modulo_u64(-1n, 10n));
console.log("The constant -7 mod 2, -1:", modulo_constant());
console.log("10 + 7 mod 4 and 7 mod 4 * 3, 13 9:", add_of_modulo(10n, 7n, 4n),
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
    console.log("1 mod 0 did not stop the program");
} catch (error) {
    console.log("1 mod 0 stops the program:", error instanceof WebAssembly.RuntimeError);
}
