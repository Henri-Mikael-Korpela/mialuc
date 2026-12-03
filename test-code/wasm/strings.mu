// Strings: how they are returned, compared, joined, escaped, gone through, subscripted, sliced and
// converted. What passes a string to JavaScript as a `C_Str` is in c-strings.mu.

package strings

// A procedure that returns a string.

/// Returns a string literal.
get_name :: proc() Str ->
    return "Bob"

/// Two strings are the same when they have the same bytes, so they are compared with `==` and
/// `not=`, and they have no order.
is_same_command :: proc() Bool ->
    command := "print"
    return command == "print"

is_other_command :: proc() Bool ->
    command := "print"
    return command not= "run"

/// A string with a different length is not the same, nor is one with a different byte.
is_longer_the_same :: proc() Bool ->
    command := "print"
    return command == "printed"

is_other_byte_the_same :: proc() Bool ->
    command := "print"
    return command == "prinT"

/// The empty string is the same as another empty string only.
is_empty_the_same :: proc() Bool ->
    nothing : Str
    return nothing == ""

is_nothing_the_same_as_text :: proc() Bool ->
    nothing : Str
    return nothing == "text"

/// Strings that are compared are also a parameter, a result and a field.
is_hello :: proc(text: Str) Bool ->
    return text == "hello"

greet :: proc() Str ->
    return "hello"

Person :: struct ->
    name: Str

count_alices :: proc() Int ->
    people := [const]Person { Person { name = "Alice" }, Person { name = "Bob" }, Person { name = "Alice" } }
    count := 0
    for person in people ->
        if person.name == "Alice" ->
            count += 1
    return count

is_greeting_hello :: proc() Bool ->
    return is_hello(greet())

// String constants and procedures that take and return strings. Strings are UTF-8, so the
// last constant has characters that take more than one byte.

/// A string constant. The module holds its bytes, and its name is replaced by them.
greeting :: "Hello, world"

/// Returns the string that it is given.
echo :: proc(text: Str) Str ->
    return text

/// Returns the last of its parameters, to show that strings are passed in any position.
last_text :: proc(count: Int, text: Str, other: Str) Str ->
    return other

/// Returns a string without characters.
empty :: proc() Str ->
    return ""

/// A string constant of characters that are 2, 3 and 4 bytes long in UTF-8.
non_ascii :: "héllo, 日本語, 😀"

/// A rune constant, which `++` can join to a string.
exclamation :: '!'

/// Strings and runes are joined with `++` when the program is compiled, so the module has the
/// joined text and nothing is joined when it runs. A rune can be on either side, and the result is
/// a string, so it can be joined again.
excited :: greeting ++ exclamation ++ " " ++ '🚀'

/// A constant that has the type `Str` can be joined too. Characters of any size are written as
/// their UTF-8 bytes.
framed : Str : '«' ++ excited ++ '»' ++ non_ascii

/// Joins where it is used, as in a constant.
framed_again :: proc() Str ->
    return "<" ++ framed ++ '>'

// A string literal can have the escape sequences of a rune literal: a backslash and one of a b e
// f n r t v \ ' or ", three octal digits, x and two hexadecimal digits, u and four, or U and eight.
// Each stands for one character, which is part of the string as its UTF-8 bytes.

/// The characters that have a letter: tab, new line and carriage return.
escaped_spaces :: "one\ttwo\nthree\rfour"

/// The control characters bell, backspace, escape, form feed and vertical tab.
escaped_controls :: "\a\b\e\f\v"

/// The characters that end a string or an escape sequence are written with an escape sequence.
escaped_quotes :: "say \"hi\", a backslash \\ and a quote \'"

/// The same character in every form: `A` is 65, which is 101 in octal and 41 in hexadecimal.
escaped_numbers :: "\101\x41\u0041\U00000041 A"

/// Characters that take more than one byte in UTF-8, written by their code points.
escaped_non_ascii :: "\u00e9 \u65e5\u672c \U0001F680"

/// Escape sequences are joined like the other text of a string.
escaped_joined :: "a\n" ++ "b\t" ++ 'c'

/// A string that is not a constant has them too.
escaped_described :: proc() Str ->
    return "tab:\t, quote:\""

/// The number of characters of a string, which is not the number of its bytes.
escaped_character_count :: proc() Int ->
    return length_of("\u00e9\U0001F680\x41")

/// The character at an index of a string that has an escape sequence.
escaped_second_character :: proc() Rune ->
    text := "\x41\u00e9"
    return text[1]

/// A for statement over a string goes through its characters, which are code points, and the
/// iterator is a `Rune`. "Héllo" has 5 characters, though it takes 6 bytes.
count_characters :: proc() Int ->
    count := 0
    for character in "Héllo" ->
        count += 1
    return count

/// The code points are 97, 233, 8364, 128640 and 122: characters of 1, 2, 3 and 4 bytes.
sum_of_code_points :: proc() Int ->
    total := 0
    for character in "aé€🚀z" ->
        total += cast(Int)character
    return total

/// The iterator is a `Rune`, so it is compared with a rune literal.
count_vowels :: proc() Int ->
    text := "Héllo, wörld"
    vowels := 0
    for character in text ->
        if character == 'é' or character == 'ö' or character == 'o' ->
            vowels += 1
    return vowels

/// `continue` and `break` work as in any for statement.
count_before_comma :: proc() Int ->
    count := 0
    for character in "ab,cd" ->
        if character == ',' ->
            break
        count += 1
    return count

count_without_commas :: proc() Int ->
    count := 0
    for character in "a,b,c" ->
        if character == ',' ->
            continue
        count += 1
    return count

/// An empty string, and one that has no value, have no characters.
count_nothing :: proc() Int ->
    nothing : Str
    count := 0
    for character in nothing ->
        count += 1
    return count

/// A string is bytes, but it is subscripted by the character, which is a code point and not a byte:
/// `s[0]` of "äiti" is the `Rune` 'ä', which takes two bytes, and `s[1]` is 'i'.
first_character :: proc() Rune ->
    s := "äiti"
    return s[0]

second_character :: proc() Rune ->
    s := "äiti"
    return s[1]

/// A character can take 1, 2, 3 or 4 bytes. The code points are 97, 233, 8364, 128640 and 122.
character_at :: proc(index: Int) Rune ->
    s := "aé€🚀z"
    return s[index]

/// `length_of` of a string is its number of characters, and not its number of bytes.
character_count :: proc() Int ->
    s := "aé€🚀z"
    return length_of(s)

is_empty :: proc() Bool ->
    nothing : Str
    return length_of(nothing) == 0

/// A slice of a string, `s[low:high]`, is another string: the characters from `low` up to, and not
/// including, `high`. Unlike the subscript, which gives one character, it makes a string, and it
/// does not copy: the string views bytes of the one that it is a slice of.
hello :: proc() Str ->
    text := "Hello, World!"
    return text[0:5]

world :: proc() Str ->
    text := "Hello, World!"
    return text[7:12]

/// The bounds are characters, and not bytes: ä takes two bytes.
without_first :: proc() Str ->
    s := "äiti"
    return s[1:4]

with_first :: proc() Str ->
    s := "äiti"
    return s[0:2]

/// A slice that has no characters is the empty string.
empty_slice_length :: proc() Int ->
    text := "Hello"
    return length_of(text[2:2])

/// A slice of a slice, and a slice that is subscripted.
inner :: proc() Str ->
    text := "Hello, World!"
    return text[7:13][1:4]

third_character_of_world :: proc() Rune ->
    text := "Hello, World!"
    return text[7:12][2]

/// A bound outside of the string traps, as an index outside of an array does.
slice_past_the_end :: proc(high: Int) Str ->
    text := "Hello"
    return text[0:high]

// The bounds of the slice of a string can be left out as well: `s[:3]` starts at the first character,
// `s[3:]` goes to the last, and `s[:]` has all of them. The bounds count characters and not bytes,
// as when they are written, so each of the characters of "añ🚀é!" is one, though it is one to four
// bytes. A chunk of a string, `s[offset:offset + length]`, can be written `s[offset:][:length]` too.

/// The four ways to write the whole string, which are all the same string.
whole_string :: proc() Int ->
    s := "hello, world"
    wrong := 0
    if s[0:12] not= s ->
        wrong += 1
    if s[:12] not= s ->
        wrong += 10
    if s[0:] not= s ->
        wrong += 100
    if s[:] not= s ->
        wrong += 1000
    return wrong

start :: proc() Str ->
    s := "hello, world"
    return s[:5]

end :: proc() Str ->
    s := "hello, world"
    return s[7:]

/// A chunk of the string, in the two ways to write it.
chunk :: proc(offset: Int, length: Int) Str ->
    s := "hello, world"
    return s[offset:offset + length]

chunk_of_a_slice :: proc(offset: Int, length: Int) Str ->
    s := "hello, world"
    return s[offset:][:length]

/// The bounds count characters: t[:2] is añ, t[2:] is 🚀é!, and t[2:][:1] is 🚀.
characters :: proc() Str ->
    t := "añ🚀é!"
    return t[2:][:1]

bounded_character_count :: proc() Int ->
    t := "añ🚀é!"
    return length_of(t[2:]) * 10 + length_of(t[:2])

/// A low bound past the number of characters traps, as it does with the high bound written.
low_bound_past_the_end :: proc(first: Int) Int ->
    s := "hello"
    return length_of(s[first:])

/// The built-in procedure `try_str_to_int` gives two values: the number that a string is, and
/// whether it was one. A number is an optional `-` and one or more of the digits 0 to 9, and
/// nothing else, that fits in an `Int`.
parse_number :: proc() Int ->
    number, is_ok := try_str_to_int("1234")
    return number

parse_negative :: proc() Int ->
    number, is_ok := try_str_to_int("-42")
    return number

/// A string that is not a number gives 0, and false.
is_word_a_number :: proc() Bool ->
    number, is_ok := try_str_to_int("abc")
    return is_ok

is_empty_a_number :: proc() Bool ->
    number, is_ok := try_str_to_int("")
    return is_ok

is_sign_a_number :: proc() Bool ->
    number, is_ok := try_str_to_int("-")
    return is_ok

is_trailing_text_a_number :: proc() Bool ->
    number, is_ok := try_str_to_int("12a")
    return is_ok

/// The largest and the smallest `Int` fit, and one more does not.
largest :: proc() Int ->
    number, is_ok := try_str_to_int("9223372036854775807")
    return number

smallest :: proc() Int ->
    number, is_ok := try_str_to_int("-9223372036854775808")
    return number

is_too_large_a_number :: proc() Bool ->
    number, is_ok := try_str_to_int("9223372036854775808")
    return is_ok

is_too_small_a_number :: proc() Bool ->
    number, is_ok := try_str_to_int("-9223372036854775809")
    return is_ok

/// A string that is a variable is converted the same way.
sum_of_two :: proc() Int ->
    first := "40"
    second := "2"
    a, a_ok := try_str_to_int(first)
    b, b_ok := try_str_to_int(second)
    return a + b

/// `int_to_str` makes the decimal text of an integer that is known when the program is compiled, so
/// the result is a constant string, which can be joined with `++`, compared and measured.
MAJOR :: 1
MINOR :: 20
PATCH : I32 : 300
LEAST :: -9223372036854775807 - 1

VERSION :: int_to_str(MAJOR) ++ '.' ++ int_to_str(MINOR) ++ '.' ++ int_to_str(PATCH)

is_version :: proc(text: Str) Bool ->
    return text == VERSION

/// The number of runes of the version, 1.20.300, which is 8.
version_length :: proc() Int ->
    return length_of(VERSION)

/// The text of the smallest number, which has a minus sign and 19 digits.
least_length :: proc() Int ->
    return length_of(int_to_str(LEAST))

is_minus_seven :: proc(text: Str) Bool ->
    return text == int_to_str(-7)
