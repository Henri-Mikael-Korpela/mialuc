// The shifts of Int values, which come back as BigInt.
console.log("1 << 4, -1 << 4 and 1 << 63:", shift_left(1n, 4n), shift_left(-1n, 4n),
    shift_left(1n, 63n));
console.log("1 << 64 and 3 << 1000, 0 0:", shift_left(1n, 64n), shift_left(3n, 1000n));
console.log("The I32 1 << 31, -1 << 1 and 1 << 32:", shift_left_i32(1n, 31n),
    shift_left_i32(-1n, 1n), shift_left_i32(1n, 32n));
console.log("The U32 1 << 31 and 1 << 32, 2147483648 0:", shift_left_u32(31n), shift_left_u32(32n));
console.log("The U64 3 << 2, 3 << 64 and 3 by the largest count, 12 0 0:", shift_left_u64(3n, 2n),
    shift_left_u64(3n, 64n), shift_left_u64(3n, -1n));
console.log("The Byte 129 << 1, 1 << 7 and 1 << 8, 2 128 0:", shift_left_byte(129n, 1n),
    shift_left_byte(1n, 7n), shift_left_byte(1n, 8n));
console.log("1 shifted by an I32 and by a Byte, 32 and 1048576:", shift_left_by_i32(1n, 5n),
    shift_left_by_byte(1n));
console.log("The constant 1 << 10, 1024:", shift_constant());
console.log("1 << 4 - 1, 1 + 2 << 3 and 1 << 2 * 3, 15 17 12:", low_bits(4n),
    add_of_shift(1n, 2n, 3n), shift_then_multiply(1n, 2n, 3n));
// A count that is below zero stops the program.
for (const [name, shift] of [["Int", () => shift_left(1n, -1n)],
    ["I32", () => shift_left_by_i32(1n, -1n)]]) {
    try {
        shift();
        console.log("A count of -1 as an", name, "did not stop the program");
    } catch (error) {
        console.log("A count of -1 as an", name, "stops the program:",
            error instanceof WebAssembly.RuntimeError);
    }
}
console.log("16 >> 2, -8 >> 1 and -7 >> 1, 4 -4 -4:", shift_right(16n, 2n),
    shift_right(-8n, 1n), shift_right(-7n, 1n));
console.log("7 >> 64, -7 >> 64 and -7 >> 1000, 0 -1 -1:", shift_right(7n, 64n),
    shift_right(-7n, 64n), shift_right(-7n, 1000n));
console.log("The I32 -16 >> 2, -16 >> 32 and 16 >> 100, -4 -1 0:", shift_right_i32(-16n, 2n),
    shift_right_i32(-16n, 32n), shift_right_i32(16n, 100n));
console.log("The U32 with every bit set >> 31 and >> 32, 1 0:", shift_right_u32(31n),
    shift_right_u32(32n));
console.log("The U64 with every bit set >> 60 and >> 64, 15 0:", shift_right_u64(-1n, 60n),
    shift_right_u64(-1n, 64n));
console.log("The Byte 129 >> 1 and 255 >> 8, 64 0:", shift_right_byte(129n, 1n),
    shift_right_byte(255n, 8n));
console.log("The constant -7 >> 1 and 1 + 32 >> 3, -4 5:", shift_negative_constant(),
    add_of_right_shift(1n, 32n, 3n));
// The same hashes in JavaScript, where >>> 0 makes an unsigned number of 32 bits and Math.imul
// multiplies in 32 bits. A U32 comes back from the program as a signed number.
const nextRandom = (state) => {
    let x = (state ^ (state << 13)) >>> 0;
    x = (x ^ (x >>> 17)) >>> 0;
    return (x ^ (x << 5)) >>> 0;
};
const mixBits = (number) => {
    let x = (number ^ (number >>> 16)) >>> 0;
    x = Math.imul(x, 0x85ebca6b) >>> 0;
    x = (x ^ (x >>> 13)) >>> 0;
    x = Math.imul(x, 0xc2b2ae35) >>> 0;
    return (x ^ (x >>> 16)) >>> 0;
};
let mialuState = 2463534242 >>> 0;
let state = mialuState;
let isSame = true;
for (let i = 0; i < 1000; i += 1) {
    mialuState = next_random(mialuState) >>> 0;
    state = nextRandom(state);
    isSame = isSame && mialuState === state && (mix(state) >>> 0) === mixBits(state);
}
const hash = [...new TextEncoder().encode("mialu")].reduce(
    (value, byte) => Math.imul(value ^ byte, 16777619) >>> 0, 2166136261);
console.log("1000 random numbers and their mixes are the ones of JavaScript:", isSame);
console.log("The hash of mialu is the one of JavaScript:", (hash_of_name() >>> 0) === hash, hash);
