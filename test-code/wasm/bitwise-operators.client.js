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
console.log("12 & 10, 8:", and_int(12n, 10n));
console.log("The I32 -6 & -3, -8:", and_i32(-6n, -3n));
console.log("The high half of the U32 without the byte 15, 4294901760:", and_u32(15));
console.log("The U64 255 & 12, 12:", and_u64(255n, 12n));
console.log("The low half of the Byte 167, 7:", and_byte(167n));
console.log("READ_WRITE & WRITE is WRITE, 2:", and_read_write());
console.log("The constant 0xFF & 0x3C, 60:", and_constant());
console.log("4 | 3 & 1, 5:", or_of_and(4n, 3n, 1n));
console.log("2 + 3 & 1, 3:", add_of_and(2n, 3n, 1n));
console.log("6 & 3 * 2, 4:", and_then_multiply(6n, 3n, 2n));
console.log("5 & 2 == 0 and 5 & 4 == 0, true false:", Boolean(has_none(5n, 2n)),
    Boolean(has_none(5n, 4n)));
