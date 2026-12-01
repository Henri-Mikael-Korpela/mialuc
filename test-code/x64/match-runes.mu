// A `Rune` is matched with runes and with ranges of them, which are compared by their code points,
// so any character is a pattern, also one that takes several bytes. The exit code of the program is
// the number of wrong results, 0.

package match_runes

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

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
kind_of :: proc(character: Rune) Int ->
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
lengths_of :: proc(text: Str) Int ->
    total := 0
    for character in text ->
        total = total * 10 + utf8_length(character)
    return total

/// The kinds of the characters of a string, as the digits of one number.
kinds_of :: proc(text: Str) Int ->
    total := 0
    for character in text ->
        total = total * 10 + kind_of(character)
    return total

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

main :: proc() Int ->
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
    lengths := lengths_of("aé€😀")
    wrong += check("the lengths of the characters are %lld", lengths, 1234)
    kinds := kinds_of("\n\rqQé€😀😂🙏")
    wrong += check("the kinds of the characters are %lld", kinds, 112234555)
    others := kinds_of("1 è₭🙐") + kind_of('\U0001F5FF')
    wrong += check("other characters are %lld", others, 0)
    return wrong
