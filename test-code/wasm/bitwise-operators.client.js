// The bitwise operators on Int values, which come back as BigInt.
console.log("12 | 10, 14:", or_int(12n, 10n));
console.log("-8 | 3, -5:", or_int(-8n, 3n));
console.log("The I32 -2147483647 | 6, -2147483641:", or_i32(-2147483647n, 6n));
console.log("The U32 0xF0000000 | 15, 4026531855:", or_u32(15));
console.log("The I64 -1 | 5, -1:", or_i64(-1n, 5n));
console.log("The U64 4096 | 1, 4097:", or_u64(4096n, 1n));
console.log("The Byte 128 | 1 | 64, 193:", or_byte(128n, 1n));
// READ | WRITE is the number 3, which is READ_WRITE. EXECUTE | WRITE is 6, which no member is.
console.log("READ | WRITE, 3:", or_read_write());
console.log(".WRITE | EXECUTE matches no member, -1:", or_execute_write());
console.log("The constant 0x0F | 0x30, 63:", or_constant());
console.log("6 | 1 + 1, 8:", or_then_add(6n, 1n, 1n));
console.log("1 | 2 * 4, 9:", or_and_multiply(1n, 2n, 4n));
console.log("12 ~ 10, 6:", xor_int(12n, 10n));
console.log("-1 ~ 5, -6:", xor_int(-1n, 5n));
console.log("The I32 -2147483647 ~ -1, 2147483646:", xor_i32(-2147483647n, -1n));
console.log("The U32 15 with every bit flipped, 4294967280:", xor_u32(15));
console.log("The U64 255 ~ 15, 240:", xor_u64(255n, 15n));
console.log("The Byte 15 with every bit flipped, 240:", xor_byte(15n));
console.log("READ_WRITE ~ WRITE is READ, 1:", xor_read_write());
console.log("The constant 0xFF ~ 0x0F, 240:", xor_constant());
console.log("5 ~ 3 | 1, 7:", xor_then_or(5n, 3n, 1n));
