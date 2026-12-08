// Transmute: `transmute([]Byte)text` gives the bytes of a `Str` as an array slice, which is a
// reinterpretation and not a copy, so the slice has the same memory as the string. A `Str` counts
// characters and a slice of bytes counts bytes, so the two lengths are the same only for the
// characters of the ASCII range. In WebAssembly both are an address and a number of bytes, so the
// slice is the same two values and the transmute writes no instruction.

package transmute_str

/// The bytes of `text`, which is what a procedure that takes bytes is given.
bytes_of_text :: proc(text: Str) []Byte ->
    return transmute([]Byte)text

/// The number of bytes of a text of the ASCII range, which is the number of its characters.
ascii_length :: proc() Int ->
    text: Str = "Hello, world!"
    bytes: []Byte = transmute([]Byte)text
    return length_of(bytes)

/// The number of bytes of a text with an e with an accent, which takes 2 bytes, and 3 characters.
accented_length :: proc() Int ->
    text: Str = "h\u00e9!"
    bytes := transmute([]Byte)text
    return length_of(bytes) * 10 + length_of(text)

/// The sum of the bytes of "abc", 97 + 98 + 99.
byte_sum :: proc() Int ->
    total := 0
    for value in bytes_of_text("abc") ->
        total += cast(Int)value
    return total

/// Whether the bytes are the text, which is compared byte by byte.
bytes_are_text :: proc() Bool ->
    bytes := transmute([]Byte)"Hello"
    return bytes == "Hello" and bytes[0] == 'H' and last_element_of(bytes) == 'o'

/// The bytes of an empty text.
empty_length :: proc() Int ->
    bytes := transmute([]Byte)""
    return length_of(bytes)

/// A struct that starts with another one, which a pointer to the first part is transmuted back to.
Head :: struct ->
    kind: Int

Counter :: struct ->
    head: Head
    count: Int

/// Gets the whole `Counter` back from a pointer to its first part, and counts.
count_through_head :: proc(head: ^Head) ->
    counter := transmute(^Counter)head
    counter.count += 1

transmuted_count :: proc() Int ->
    counter := Counter { head = Head { kind = 1 }, count = 2 }
    count_through_head(@counter.head)
    return counter.count
