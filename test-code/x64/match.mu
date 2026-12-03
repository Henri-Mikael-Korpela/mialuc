// What a match statement takes as its subject and its patterns: a `Byte` matched with runes of
// ASCII, a `Rune`, and integers of every size. The exit code of the program is the number of wrong
// results, 0.

package match_cases

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

// A `Byte` is matched with runes of ASCII as well as with numbers, as it is compared with `==`: a
// rune in the range from 0 to 127 is the one byte that it is in UTF-8, so a range of characters is a
// range of bytes.

LETTER_A :: 'a'

is_name_byte :: proc(value: Byte) Bool ->
    match value ->
        case '0'..<='9' ->
            return true
        case 'A'..<='Z' ->
            return true
        case 'a'..<='z' ->
            return true
        case '-' ->
            return true
        case '_' ->
            return true
        case ->
            return false

/// A constant rune is a pattern, an end of a range can be a number, and cases share a block.
byte_rune_kind :: proc(value: Byte) Int ->
    match value ->
        case '\n' ->
        case '\r' ->
            return 1
        case ' '..<'0' ->
            return 2
        case LETTER_A ->
            return 3
        case 'b'..<=122 ->
            return 4
        case 128..<=255 ->
            return 5
        case ->
            return 0

/// The number of wrong results of the matches of a `Byte`.
check_byte_runes :: proc() Int ->
    wrong := 0
    bytes := [const]Byte { 97, 45, 98, 95, 90, 57, 32, 33 }
    count := 0
    for b in bytes ->
        if is_name_byte(b) ->
            count += 1
    wrong += check("name bytes are %lld", count, 6)
    wrong += check("a line feed is %lld", byte_rune_kind(10), 1)
    wrong += check("a carriage return is %lld", byte_rune_kind(13), 1)
    wrong += check("a space is %lld", byte_rune_kind(32), 2)
    wrong += check("a is %lld", byte_rune_kind(97), 3)
    wrong += check("c is %lld", byte_rune_kind(99), 4)
    wrong += check("200 is %lld", byte_rune_kind(200), 5)
    wrong += check("A is %lld", byte_rune_kind(65), 0)
    return wrong

// A `Rune` is matched with runes and with ranges of them, which are compared by their code points,
// so any character is a pattern, also one that takes several bytes.

/// A constant of a rune is a pattern, with its type or without it.
EURO :: '€'
NEW_LINE : Rune : '\n'

/// The number of bytes that the UTF-8 of a character takes, from the range that its code point is
/// in.
utf8_length :: proc(character: Rune) Int ->
    match character ->
        case '\000'..<'\u0080' ->
            return 1
        case '\u0080'..<'\u0800' ->
            return 2
        case '\u0800'..<'\U00010000' ->
            return 3
        case ->
            return 4

/// Single characters and ranges of them, an inclusive end, and cases that share a block.
rune_kind :: proc(character: Rune) Int ->
    match character ->
        case NEW_LINE ->
        case '\r' ->
            return 1
        case 'a'..<='z' ->
        case 'A'..<='Z' ->
            return 2
        case 'é' ->
            return 3
        case EURO ->
            return 4
        case '😀'..<='🙏' ->
            return 5
        case ->
            return 0

/// The lengths of the characters of a string, as the digits of one number.
rune_lengths_of :: proc(text: Str) Int ->
    total := 0
    for character in text ->
        total = total * 10 + utf8_length(character)
    return total

/// The kinds of the characters of a string, as the digits of one number.
rune_kinds_of :: proc(text: Str) Int ->
    total := 0
    for character in text ->
        total = total * 10 + rune_kind(character)
    return total

/// The number of wrong results of the matches of a `Rune`.
check_runes :: proc() Int ->
    wrong := 0
    // The first and the last character of each length.
    one := utf8_length('\000') * 10 + utf8_length('\x7f')
    two := utf8_length('\u0080') * 10 + utf8_length('\u07ff')
    three := utf8_length('\u0800') * 10 + utf8_length('\uffff')
    four := utf8_length('\U00010000') * 10 + utf8_length('\U0010ffff')
    wrong += check("one byte is %lld", one, 11)
    wrong += check("two bytes are %lld", two, 22)
    wrong += check("three bytes are %lld", three, 33)
    wrong += check("four bytes are %lld", four, 44)
    lengths := rune_lengths_of("aé€😀")
    wrong += check("the lengths of the characters are %lld", lengths, 1234)
    kinds := rune_kinds_of("\n\rqQé€😀😂🙏")
    wrong += check("the kinds of the characters are %lld", kinds, 112234555)
    others := rune_kinds_of("1 è₭🙐") + rune_kind('\U0001F5FF')
    wrong += check("other characters are %lld", others, 0)
    return wrong

// A match takes any integer as its subject: an `Int`, a `Byte`, an `I32`, an `I64`, a `U32` or a
// `U64`, with patterns that are constants of its type, ranges, and cases that share a block.

File_Error :: enum Int ->
    NONE
    NOT_FOUND
    ACCESS_DENIED
    OTHER

ERROR_FILE_NOT_FOUND : U32 : 2
ERROR_PATH_NOT_FOUND : U32 : 3
ERROR_ACCESS_DENIED : U32 : 5
LARGE : U32 : 3000000000
TOP : U64 : 9223372036854775807

error_from :: proc(code: U32) File_Error ->
    match code ->
        case ERROR_FILE_NOT_FOUND ->
        case ERROR_PATH_NOT_FOUND ->
            return .NOT_FOUND
        case ERROR_ACCESS_DENIED ->
            return .ACCESS_DENIED
        case ->
            return .OTHER

/// 1 when the error is the expected one.
is_error :: proc(code: U32, expected: File_Error) Int ->
    if error_from(code) == expected ->
        return 1
    return 0

size_class :: proc(size: U32) Int ->
    match size ->
        case 0 ->
            return 0
        case 1..<4096 ->
            return 1
        case 4096..<=LARGE ->
            return 2
        case ->
            return 3

sign_class :: proc(n: I32) Int ->
    match n ->
        case -1 ->
            return 10
        case -100..<-1 ->
            return 11
        case 0 ->
            return 12
        case 1..<=100 ->
            return 13
        case ->
            return 14

wide_class :: proc(n: U64) Int ->
    match n ->
        case 0 ->
            return 0
        case 1..<=TOP ->
            return 1
        case ->
            return 2

signed_wide_class :: proc(n: I64) Int ->
    match n ->
        case -5_000_000_000 ->
            return 1
        case 5_000_000_000 ->
            return 2
        case ->
            return 0

/// The number of wrong results of the matches of the integers of other sizes.
check_sized_integers :: proc() Int ->
    wrong := 0
    wrong += 1 - is_error(2, File_Error.NOT_FOUND)
    wrong += 1 - is_error(3, File_Error.NOT_FOUND)
    wrong += 1 - is_error(5, File_Error.ACCESS_DENIED)
    wrong += 1 - is_error(4, File_Error.OTHER)

    big : U32 = 4000000000
    wrong += size_class(0) - 0
    wrong += size_class(100) - 1
    wrong += size_class(4096) - 2
    wrong += size_class(LARGE) - 2
    wrong += size_class(big) - 3

    wrong += sign_class(-1) - 10
    wrong += sign_class(-50) - 11
    wrong += sign_class(0) - 12
    wrong += sign_class(100) - 13
    wrong += sign_class(101) - 14
    wrong += sign_class(-101) - 14

    zero : U64 = 0
    top : U64 = TOP
    above := top + 1
    wrong += wide_class(zero) - 0
    wrong += wide_class(top) - 1
    wrong += wide_class(above) - 2
    wrong += wide_class(zero - 1) - 2

    wrong += signed_wide_class(-5000000000) - 1
    wrong += signed_wide_class(5000000000) - 2
    wrong += signed_wide_class(5) - 0
    return wrong

main :: proc() Int ->
    return check_byte_runes() + check_runes() + check_sized_integers()
