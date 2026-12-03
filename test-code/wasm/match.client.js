// A match statement runs the block of the first case whose pattern its subject matches, and the
// default case, `case ->`, when none does. The subject is an Int, a Byte, a Str or an enum.
console.log("An Int, a Str and ranges:", Str(match_with_integers()), "/",
    Str(match_with_strings()), "/", Str(match_with_ranges()));

// A match of an enum has a case for every member, or it is `#(partial)`. For JavaScript a member
// is its number, counted from 0, as a BigInt, so RED is 0n, GREEN is 1n and BLUE is 2n.
console.log("Every member of Color:", Str(match_with_enum(0n)), Str(match_with_enum(1n)),
    Str(match_with_enum(2n)));
console.log("A partial match, BLUE has no case:", Str(match_partially_with_enum(0n)),
    Str(match_partially_with_enum(2n)));
console.log("Cases without a block share the next block, so only ALPHA is true:",
    Boolean(is_alpha(0n)), Boolean(is_alpha(1n)), Boolean(is_alpha(2n)), Boolean(is_alpha(3n)));
console.log("Members written with their enum, 1, 2 and 3:", match_with_qualified_members(0n),
    match_with_qualified_members(1n), match_with_qualified_members(2n));

// Patterns are constants: literals, named constants and arithmetic of them, and ranges.
const numbers = [-1, 0, 1, 9, 10, 99, 100, 101, 200, 201, -5];
console.log("Classified:", numbers.map((n) => `${n} is ${Str(classify(n))}`).join(", "));
console.log("Days 6, 7 and 25 are free, 5 is not:", Boolean(is_weekend_or_holiday(6)),
    Boolean(is_weekend_or_holiday(7)), Boolean(is_weekend_or_holiday(25)),
    Boolean(is_weekend_or_holiday(5)));

// "go" is 1, "stop" and "halt" share 2, "gone" is 3, "" is 0 and "g" matches no string, so -1.
console.log("Commands, 1 + 20 + 200 + 3000 + 0 - 100000:", parse_commands());
console.log("Bytes: zero 0, digit 1, letters 2, 255 is 3, space 4, so 432210:", byte_kinds());

console.log("No case runs for 3, so the result stays 1, and 1 and 2 give 10 and 20:",
    no_case_runs(3), no_case_runs(1), no_case_runs(2));
console.log("The subject is computed once, so the call count is 1 and the result 100:",
    subject_is_computed_once());
console.log("Multiples of 3 up to 9, as continue skips the rest of the other passes, 18:",
    sum_until_stop());
console.log("Nested matches, 10, 11, 20 and 20:", nested_match(0n, 0), nested_match(0n, 5),
    nested_match(1n, 0), nested_match(2n, 0));
console.log("A defer in a case runs at its end, 214, and the default case 34:", defer_in_case(1),
    defer_in_case(2));
console.log("A deferred match runs last, 92 for GREEN:", deferred_match(1n));

// A Byte is matched with runes of ASCII, and with ranges of them.
console.log("'x', '7', 'Q', '-', '_' are in a name, ' ' and '!' are not:", Boolean(is_name_byte(120)),
    Boolean(is_name_byte(55)), Boolean(is_name_byte(81)), Boolean(is_name_byte(45)),
    Boolean(is_name_byte(95)), Boolean(is_name_byte(32)), Boolean(is_name_byte(33)));
console.log("Bytes of a name in a-b_Z9 !, 6:", count_name_bytes());
console.log("Line feed 1, carriage return 1, space 2, 'a' 3, 'c' 4, 200 is 5, 'A' is 0, so 543211:", byte_rune_kinds());

// A Rune is matched with runes, and with ranges of them. JavaScript passes a Rune as its code point.
const code = (character) => character.codePointAt(0);
console.log("The UTF-8 of 'a', 'é', '€' and '😀' takes 1, 2, 3 and 4 bytes:",
    utf8_length(code("a")), utf8_length(code("é")), utf8_length(code("€")), utf8_length(code("😀")));
console.log("The last characters of 1, 2, 3 and 4 bytes:", utf8_length(0x7f), utf8_length(0x7ff),
    utf8_length(0xffff), utf8_length(0x10ffff));
console.log("The lengths of the characters of a string, 1234:", rune_lengths());
console.log("Their kinds, a line break 1, a letter 2, 'é' 3, '€' 4, a face 5, so 112234555:", rune_kinds());
console.log("Other characters match the default case, 0:", other_runes());

// The cases of a match on a U32, an I32 and a U64 compare without or with a sign as their type does.
console.log("Codes 2, 3, 5 and 4 give NOT_FOUND, NOT_FOUND, ACCESS_DENIED and OTHER, 1 1 2 3:",
    error_number(2), error_number(3), error_number(5), error_number(4));
console.log("Sizes 0, 100, 4096, 3000000000 and 4000000000 are 0, 1, 2, 2 and 3:",
    size_class(0), size_class(100), size_class(4096), size_class(3000000000 | 0), large_size());
console.log("Signs -1, -50, 0, 100, 101 and -101 are 10, 11, 12, 13, 14 and 14:",
    sign_class(-1), sign_class(-50), sign_class(0), sign_class(100), sign_class(101),
    sign_class(-101));
console.log("The U64 values 0, the largest Int, one above it and 0 - 1 are 0, 1, 2 and 2:",
    wide_class(0n), wide_class(9223372036854775807n), above_top(), wide_class(-1n));
console.log("The I64 values -5000000000, 5000000000 and 5 are 1, 2 and 0:",
    signed_wide_class(-5000000000n), signed_wide_class(5000000000n), signed_wide_class(5n));
