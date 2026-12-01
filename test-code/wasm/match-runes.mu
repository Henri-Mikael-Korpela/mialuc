// A `Rune` is matched with runes and with ranges of them, which are compared by their code points,
// so any character is a pattern, also one that takes several bytes.

package match_runes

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

lengths :: proc() Int ->
    return lengths_of("aé€😀")

kinds :: proc() Int ->
    return kinds_of("\n\rqQé€😀😂🙏")

others :: proc() Int ->
    return kinds_of("1 è₭🙐") + kind_of('\U0001F5FF')
