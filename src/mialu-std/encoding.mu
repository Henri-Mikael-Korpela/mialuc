/// Encodings: how characters are written as bytes. They work on every target, as they only use the
/// language itself.
package mu

/// Makes a `Str` of `bytes`, and says whether it could: the second value is `false`, and the `Str`
/// is empty, when the bytes are not valid UTF-8 as RFC 3629 defines it. The `Str` views the bytes
/// without a copy, so it is good as long as they are, and a change to them is seen through it.
utf8_decode :: proc(bytes: []Byte) (Str, Bool) ->
    count := length_of(bytes)
    at := 0
    for at < count ->
        first := cast(Int)bytes[at]
        // How many bytes continue the first one, and the range of the byte that comes after it,
        // which rules out a character that is written longer than it needs, a surrogate and what is
        // above U+10FFFF.
        following := 0
        low := 0x80
        high := 0xBF
        if first >= 0x80 ->
            if first < 0xC2 or first > 0xF4 ->
                return "", false
            following = 1
            if first >= 0xE0 ->
                following = 2
            if first >= 0xF0 ->
                following = 3
            if first == 0xE0 ->
                low = 0xA0
            if first == 0xED ->
                high = 0x9F
            if first == 0xF0 ->
                low = 0x90
            if first == 0xF4 ->
                high = 0x8F
        if following >= count - at ->
            return "", false
        for i in 0..<following ->
            next := cast(Int)bytes[at + 1 + i]
            if next < low or next > high ->
                return "", false
            low = 0x80
            high = 0xBF
        at += following + 1
    return bytes_to_str(bytes), true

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
