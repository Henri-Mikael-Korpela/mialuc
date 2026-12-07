/// Strings: making a `Str` of bytes. They work on every target, as they only use the language itself.
package mu

import "mu:allocator"
import "mu:encoding"
import "mu:unicode"

Str_Builder :: struct ->
    data: [dynamic]Byte

str_builder_append_bool :: proc(builder: ^Str_Builder, value: Bool) ->
    if value ->
        str_builder_append_str(builder, "true")
    else ->
        str_builder_append_str(builder, "false")

/// Adds the byte `value` to the end of the bytes of `builder`, as it is. It is not checked, see
/// `str_builder_to_str`.
str_builder_append_byte :: proc(builder: ^Str_Builder, value: Byte) ->
    append(@builder.data, value)

/// Adds `bytes` to the end of the bytes of `builder`, as they are. They are not checked, see
/// `str_builder_to_str`.
str_builder_append_bytes :: proc(builder: ^Str_Builder, bytes: []Byte) ->
    for value in bytes ->
        append(@builder.data, value)

/// Adds the decimal text of `number` to the end of the bytes of `builder`, with a minus sign before
/// the digits of a negative number.
str_builder_append_int :: proc(builder: ^Str_Builder, number: Int) ->
    // The digits are found from the last one to the first. The smallest `Int` has no positive
    // counterpart, so the number is not negated as a whole, only each digit of it.
    digits := [20]Byte { .. = 0 }
    count := 0
    rest := number
    for ->
        digit := rest mod 10
        if digit < 0 ->
            digit = 0 - digit
        // A digit is from 48 to 57, so it is always a `Byte`.
        character, _ := try_int_to_byte(48 + digit)
        digits[count] = character
        count += 1
        rest /= 10
        if rest == 0 ->
            break
    if number < 0 ->
        append(@builder.data, '-')
    for index in 0..<count ->
        append(@builder.data, digits[count - 1 - index])

/// Adds `text` to the builder as a string of JSON: between double quotes, with a backslash before a
/// double quote and a backslash, and the control characters below U+0020 as escapes. Other
/// characters are added as their UTF-8, which JSON allows.
str_builder_append_json_string :: proc(builder: ^Str_Builder, text: Str) ->
    hex_digits := transmute([]Byte)"0123456789abcdef"
    str_builder_append_byte(builder, '"')
    // Every byte of a character outside ASCII is 128 or more, so none of them is taken for one that
    // is escaped.
    for value in transmute([]Byte)text ->
        number := cast(Int)value
        if number >= 32 and number not= 34 and number not= 92 ->
            str_builder_append_byte(builder, value)
            continue
        match number ->
            case 8 ->
                str_builder_append_str(builder, "\\b")
            case 9 ->
                str_builder_append_str(builder, "\\t")
            case 10 ->
                str_builder_append_str(builder, "\\n")
            case 12 ->
                str_builder_append_str(builder, "\\f")
            case 13 ->
                str_builder_append_str(builder, "\\r")
            case 34 ->
                str_builder_append_str(builder, "\\\"")
            case 92 ->
                str_builder_append_str(builder, "\\\\")
            case ->
                str_builder_append_str(builder, "\\u00")
                str_builder_append_byte(builder, hex_digits[number / 16])
                str_builder_append_byte(builder, hex_digits[number mod 16])
    str_builder_append_byte(builder, '"')

/// Adds the UTF-8 of `value` to the end of the bytes of `builder`.
str_builder_append_rune :: proc(builder: ^Str_Builder, value: Rune) ->
    // Casting to 4 bytes gives the UTF-8 of the character, of which only the first `count` are used.
    encoded := cast([4]Byte)value
    for index in 0..<utf8_length(value) ->
        append(@builder.data, encoded[index])

/// Adds the UTF-8 of `text` to the end of the bytes of `builder`.
str_builder_append_str :: proc(builder: ^Str_Builder, text: Str) ->
    str_builder_append_bytes(builder, transmute([]Byte)text)

str_builder_destroy :: proc(builder: ^Str_Builder) ->
    destroy(builder.data)

str_builder_make :: proc(allocator: ^Allocator) Str_Builder ->
    return Str_Builder{ data = make([dynamic]Byte, 0, allocator) }

/// The `Str` of the bytes of `builder`, which views them without a copy, so it is only good until
/// the next append, as that can move the bytes. It is empty when the bytes are not valid UTF-8.
str_builder_to_str :: proc(builder: ^Str_Builder) Str ->
    text, is_valid := utf8_decode(builder.data[:])
    // Bytes that were appended as they are may not be valid UTF-8, and then the `Str` is empty.
    if not is_valid ->
        return ""
    return text

/// Finds the first place where `substring` is in `text`, and gives the slice of `text` that starts
/// there and goes to its end, and `true`. It is `""` and `false` when `text` does not have it. The
/// slice views the bytes of `text`, so nothing is copied. The empty substring is at the start.
str_find_first_substring :: proc(text: Str, substring: Str) (Str, Bool) ->
    bytes := transmute([]Byte)text
    wanted := transmute([]Byte)substring
    for start in 0..<length_of(bytes) - length_of(wanted) + 1 ->
        if bytes[start:start + length_of(wanted)] == wanted ->
            // A match of valid UTF-8 starts at the start of a character.
            return bytes_to_str(bytes[start:]), true
    return "", false

/// Whether `text` has no uppercase letter of ASCII, `A` to `Z`, so that `str_to_lowercase_ascii`
/// would not change it. Other characters are not looked at, so the empty text is lowercase.
str_is_lowercase_ascii :: proc(text: Str) Bool ->
    for value in transmute([]Byte)text ->
        if value >= 'A' and value <= 'Z' ->
            return false
    return true

/// Whether `text` has no character that has a lowercase letter in Unicode, see `unicode_lowercase`,
/// so that `str_to_lowercase_unicode` would not change it. A text without letters is lowercase.
str_is_lowercase_unicode :: proc(text: Str) Bool ->
    for character in text ->
        code := cast(Int)character
        if unicode_lowercase(code) not= code ->
            return false
    return true

/// Splits `text` at every place where `separator` is, and gives the parts, in order. A separator at
/// the start or the end, or two next to each other, give an empty part, and an empty separator gives
/// `text` as the only part. The parts are slices of `text`, so no text is copied. The array slice of
/// them is of `context.allocator`: `destroy` gives it back when the allocator is a general purpose
/// one, and an arena gives it back when it is reset. The program stops when an arena has no room.
str_split_many :: proc(text: Str, separator: Str) []Str ->
    // The parts are counted first, so that the slice is made once.
    count := 1
    rest := text
    for ->
        _, after, found := str_split_once(rest, separator)
        if not found ->
            break
        rest = after
        count += 1
    parts := make([]Str, count, context.allocator)
    rest = text
    for index in 0..<count ->
        part, after, _ := str_split_once(rest, separator)
        parts[index] = part
        rest = after
    return parts

/// Splits `text` at the first place where `separator` is: gives what is before it, what is after it,
/// and `true`. Both are slices of `text`, so nothing is copied. When `text` does not have the
/// separator, or the separator is empty, it is `text`, `""` and `false`.
str_split_once :: proc(text: Str, separator: Str) (Str, Str, Bool) ->
    if separator == "" ->
        return text, "", false
    rest, found := str_find_first_substring(text, separator)
    if not found ->
        return text, "", false
    bytes := transmute([]Byte)text
    before_count := length_of(bytes) - length_of(transmute([]Byte)rest)
    after_start := before_count + length_of(transmute([]Byte)separator)
    return bytes_to_str(bytes[:before_count]), bytes_to_str(bytes[after_start:]), true

/// Gives a copy of `text` with the letters from `A` to `Z` as lowercase ones, and other characters as
/// they are, and whether there was memory for it. The memory is of `context.allocator`: give it back
/// with `mu.deallocate(context.allocator, transmute([]Byte)lowercase)`.
str_to_lowercase_ascii :: proc(text: Str) (Str, Bool) ->
    bytes := transmute([]Byte)text
    copy, is_given := allocate(context.allocator, length_of(bytes))
    if not is_given ->
        return "", false
    for index in 0..<length_of(bytes) ->
        value := bytes[index]
        if value >= 'A' and value <= 'Z' ->
            // A lowercase letter of ASCII is 32 after its uppercase one, so it is a `Byte`.
            lowered, _ := try_int_to_byte(cast(Int)value + 32)
            value = lowered
        copy[index] = value
    return bytes_to_str(copy), true

/// Gives a copy of `text` with each character as its lowercase letter, see `unicode_lowercase`, and
/// whether there was memory for it. The copy can have another number of bytes than `text`. The
/// memory is of `context.allocator`: give it back with
/// `mu.deallocate(context.allocator, transmute([]Byte)lowercase)`.
str_to_lowercase_unicode :: proc(text: Str) (Str, Bool) ->
    size := 0
    for character in text ->
        size += utf8_code_length(unicode_lowercase(cast(Int)character))
    copy, is_given := allocate(context.allocator, size)
    if not is_given ->
        return "", false
    at := 0
    for character in text ->
        at += utf8_encode_code(unicode_lowercase(cast(Int)character), copy[at:])
    return bytes_to_str(copy), true

/// Makes a `Str` of `bytes`, which is a text of the ASCII range only, and says whether it could: the
/// second value is `false`, and the `Str` is empty, when a byte is 128 or more, which is not a
/// character of the ASCII range.
try_bytes_to_str_ascii :: proc(bytes: []Byte) (Str, Bool) ->
    for value in bytes ->
        if value > 127 ->
            return "", false
    // Every character of the ASCII range is one byte of UTF-8, so these bytes are valid.
    text, is_valid := utf8_decode(bytes)
    return text, is_valid
