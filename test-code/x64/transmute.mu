// Transmute: `transmute([]Byte)text` gives the bytes of a `Str` as an array slice, which is a
// reinterpretation and not a copy, so the slice has the same memory as the string. A `Str` counts
// characters and a slice of bytes counts bytes, so the two lengths are the same only for the
// characters of the ASCII range. The output is plain ASCII, and the exit code of the program is the
// number of checks that failed, so 0 means that all of them passed.

package transmute_str

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

/// Prints `label` and gives 0 when `holds`, and 1 when it does not, with a line that says so.
check :: proc(label: C_Str, holds: Bool) Int ->
    puts(label)
    if holds ->
        return 0
    puts(str_to_c_str("    FAILED"))
    return 1

/// The bytes of `text`, which is what a procedure that takes bytes is given.
bytes_of_text :: proc(text: Str) []Byte ->
    return transmute([]Byte)text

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

main :: proc() Int ->
    failures := 0

    text: Str = "Hello, world!"
    bytes: []Byte = transmute([]Byte)text
    failures += check(str_to_c_str("an ASCII text has a byte for each character"), length_of(bytes) == length_of(text))
    failures += check(str_to_c_str("the first byte is H"), bytes[0] == 'H')
    failures += check(str_to_c_str("the last byte is !"), last_element_of(bytes) == '!')
    failures += check(str_to_c_str("the bytes are the text"), bytes == "Hello, world!")

    accented: Str = "h\u00e9!"
    accented_bytes := transmute([]Byte)accented
    failures += check(str_to_c_str("a text of 3 characters"), length_of(accented) == 3)
    failures += check(str_to_c_str("has 4 bytes, as an e with an accent has 2"), length_of(accented_bytes) == 4)
    failures += check(str_to_c_str("which are the UTF-8 of it"), accented_bytes[1] == 195 and accented_bytes[2] == 169)

    letters := bytes_of_text("abc")
    failures += check(str_to_c_str("a slice of the bytes"), letters[1:3] == "bc")
    empty := transmute([]Byte)""
    failures += check(str_to_c_str("the bytes of an empty text"), length_of(empty) == 0)


    counter := Counter { head = Head { kind = 1 }, count = 2 }
    count_through_head(@counter.head)
    failures += check(str_to_c_str("a pointer is transmuted to another pointer"), counter.count == 3)
    return failures
