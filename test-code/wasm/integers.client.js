// Integer literals are decimal, binary after 0b or hexadecimal after 0x, and an underscore can be
// between two digits. They are all an Int, which JavaScript receives as a BigInt.
console.log("Binary 0b100, 4:", integer_binary_literal());
console.log("Decimal 42, 42:", integer_decimal_literal());
console.log("Hexadecimal 0xFF, 255:", integer_hexadecimal_literal());
console.log("Hexadecimal 0xcafe, 51966:", integer_hexadecimal_literal_lowercase());
console.log("Binary 0b1111_0000, 240:", integer_binary_literal_with_digit_separator());
console.log("Decimal 1_000_001, 1000001:", integer_decimal_literal_with_digit_separator());
console.log("Hexadecimal 0xFF_FF, 65535:", integer_hexadecimal_literal_with_digit_separator());
console.log("Irregular separators 1_2_3_4, 1234:", irregular_digit_separators());
console.log("Largest Int in decimal and hexadecimal, 9223372036854775807 twice:",
    largest_decimal(), largest_hexadecimal());
console.log("0, 0b0 and 0x0 are equal, 1:", zeros_are_equal());
console.log("0b1010 + 10 + 0xA, 30:", mixed_arithmetic());
console.log("0b1111_1111, 255 and 0xFF are equal, 1:", same_number_in_every_form());
console.log("Byte from 0xFF, 255:", hexadecimal_byte());
console.log("Sum of [0x3]Int { 0x1, 0b10, 3 }, 6:", array_with_hexadecimal_length());
console.log("Lowest four bits of 0x1234 and 255, 4 and 15:",
    lowest_four_bits(0x1234n), lowest_four_bits(255n));
console.log("-0x10, -16:", negative_hexadecimal());
console.log("-112, -112:", negative_decimal());
console.log("-0b101, -5:", negative_binary());
console.log("-9_223_372_036_854_775_807, -9223372036854775807:", lowest_literal());
console.log("Signed literals in expressions, -5 + -12 + -3 + -6, -26:", signed_in_expressions());
console.log("n -5 + n-1 for 10, 14:", subtraction_is_not_a_literal(10n));
console.log("-5 < -2 and -112 < 0 and -1 == 0 - 1, 1:", signed_comparison());

// An I32 is a plain JavaScript number, and an Int is a BigInt.
console.log("LIMIT + 1 and SMALLEST - 1 wrap around, -2147483648 and 2147483647:", i32_wraps_over(),
    i32_wraps_under());
console.log("46341 * 46341 wraps to -2147479015:", i32_product());
console.log("-7 / 2 goes toward zero, -3, and -7 < 7:", i32_divide(), Boolean(i32_is_less()));
console.log("40 + 2, and 10 + 5 - 3 * 4 / 6:", add(40, 2), i32_accumulate());
console.log("An I32 is made an Int with a cast, and an Int an I32 with int_to_i32:", widen(),
    narrow(123456n));
console.log("The average of -10 and 20 is made by JavaScript:", i32_call_javascript());
try {
    narrow(2147483648n);
} catch (error) {
    console.log("An Int that does not fit in an I32 traps:", error.message);
}

// An I64 is a BigInt for JavaScript, as an Int is, and an I32 is a plain number.
console.log("BIG + 1 wraps to -9223372036854775808, and 5000000000 * 3:", i64_wraps_over(), i64_large());
console.log("-7 / 2 goes toward zero, -3, and -7 < 7:", i64_divide(), Boolean(i64_is_less()));
console.log("10 + 5 - 3 * 4 / 6 is 8:", i64_accumulate());
console.log("An I64 and an Int are cast to each other:", to_int(12345678901n),
    to_i64(12345678901n), from_i32());
console.log("An I64 is made an I32 with int_to_i32, a plain number:", to_i32(123456n));
console.log("JavaScript doubles an I64:", i64_call_javascript());
try {
    to_i32(2147483648n);
} catch (error) {
    console.log("An I64 that does not fit in an I32 traps:", error.message);
}

// A U32 is a plain JavaScript number, negative above 2147483647, and a U64 is a BigInt, negative
// above 9223372036854775807, so `>>> 0` and `BigInt.asUintN(64, n)` give the unsigned number.
const unsigned32 = (n) => n >>> 0;
const unsigned64 = (n) => BigInt.asUintN(64, n);
console.log("HIGHEST + 1, 0 - 1 and HIGHEST * 2 wrap around, 0, 4294967295 and 4294967294:",
    unsigned32(unsigned_wraps_over()), unsigned32(unsigned_wraps_under()), unsigned32(unsigned_product()));
console.log("3000000000 / 2 is 1500000000, 3000000000 > 5, and 10 + 5 - 3 * 4 / 6 is 8:",
    unsigned32(unsigned_divide()), Boolean(is_greater()), unsigned32(unsigned_accumulate()));
console.log("BIG + BIG is 18446744073709551614, half of it is 9223372036854775807, and it is above BIG:",
    unsigned64(twice()), unsigned64(half_of_twice()), Boolean(is_twice_greater()));
console.log("0 - 1 is 18446744073709551615:", unsigned64(below_zero()));
console.log("-1 is the U64 18446744073709551615:", unsigned64(negative_to_u64(-1n)));
console.log("A Byte, a Rune, and a U32 made an Int, 200, 65 and 3000000000:",
    unsigned32(byte_to_u32()), unsigned32(rune_to_u32()), u32_to_int(3000000000 | 0));
console.log("A U32 made a float is exact, 3000000000:", u32_to_float(3000000000 | 0));
console.log("The fields of a packet, 3000000001 and 3000000000:", unsigned32(packet_size()),
    unsigned64(packet_offset()));
console.log("JavaScript halves a U32, 1500000000:", unsigned32(unsigned_call_javascript()));
