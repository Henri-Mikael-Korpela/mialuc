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
