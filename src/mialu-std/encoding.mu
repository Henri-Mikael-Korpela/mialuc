/// Encodings: how characters are written as bytes. They work on every target, as they only use the
/// language itself.
package mu

/// The number of bytes that the UTF-8 of a character takes.
utf8_length :: proc(character: Rune) Int ->
    match character ->
        case '\000'..<'\u0080' ->
            return 1
        case '\u0080'..<'ࠀ' ->
            return 2
        case 'ࠀ'..<'\U00010000' ->
            return 3
        case ->
            return 4
