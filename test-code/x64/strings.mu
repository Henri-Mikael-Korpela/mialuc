// Strings: how they are made, compared, escaped, gone through, subscripted, sliced and converted.
// What passes a string to C as a `C_Str` is in c-strings.mu. The exit code of the program is the
// number of wrong results, 0.

package strings

import "mu:strings"

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int, second: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number, 0)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

// `mu.try_bytes_to_str_ascii` of `mu:strings` makes a `Str` of bytes of the ASCII range, and says
// that it could, or gives the empty string and `false` when a byte is not of the range.

/// The number of wrong results of bytes made a `Str`.
check_bytes_to_str :: proc() Int ->
    wrong := 0
    word := [4]Byte { 119, 97, 115, 109 }
    text, is_ascii := mu.try_bytes_to_str_ascii(word)
    wrong += check("wasm is ASCII: %lld", number_of(is_ascii), 1)
    wrong += check("and has %lld characters", length_of(text), 4)
    wrong += check("and is wasm: %lld", number_of(text == "wasm"), 1)

    part, is_part := mu.try_bytes_to_str_ascii(word[1:3])
    wrong += check("a part of the bytes is ASCII: %lld", number_of(is_part), 1)
    wrong += check("and is as: %lld", number_of(part == "as"), 1)

    none, is_none := mu.try_bytes_to_str_ascii(word[0:0])
    wrong += check("no bytes are ASCII: %lld", number_of(is_none), 1)
    wrong += check("and are the empty string: %lld", length_of(none), 0)

    edge := [2]Byte { 127, 0 }
    edge_text, is_edge := mu.try_bytes_to_str_ascii(edge)
    wrong += check("127 and 0 are ASCII: %lld", number_of(is_edge), 1)
    wrong += check("and are %lld characters", length_of(edge_text), 2)

    accent := [3]Byte { 99, 97, 195 }
    accent_text, is_accent := mu.try_bytes_to_str_ascii(accent)
    wrong += check("a byte of 195 is not ASCII: %lld", number_of(is_accent), 0)
    wrong += check("and the text is empty: %lld", length_of(accent_text), 0)

    limit := [1]Byte { 128 }
    limit_text, is_limit := mu.try_bytes_to_str_ascii(limit)
    wrong += check("a byte of 128 is not ASCII: %lld", number_of(is_limit), 0)
    return wrong

// Strings compared with `==` and `not=`: two strings are the same when they have the same bytes.
// The operands are string literals, constants, `Str` variables, parameters, results, fields and
// elements, and the comparison is also the condition of an if statement and part of `and` and
// `or`.

NAME : Str : "Mialu"
SAME_NAME :: "Mialu"

Person :: struct ->
    name: Str
    age: Int

/// A `Bool` is 1 or 0.
number_of :: proc(is_true: Bool) Int ->
    if is_true ->
        return 1
    return 0

is_hello :: proc(text: Str) Bool ->
    return text == "hello"

greeting :: proc(is_formal: Bool) Str ->
    if is_formal ->
        return "Good day"
    return "Hi"

/// The number of wrong results of comparisons.
check_comparisons :: proc() Int ->
    wrong := 0

    // Literals and constants, which the compiler compares.
    wrong += check("literal == literal is %lld", number_of("go" == "go"), 1)
    wrong += check("literal not= literal is %lld", number_of("go" not= "gone"), 1)
    wrong += check("constant == literal is %lld", number_of(SAME_NAME == "Mialu"), 1)

    // Variables, which are compared when the program runs.
    word := greeting(false)
    same := greeting(false)
    other := greeting(true)
    wrong += check("variable == same is %lld", number_of(word == same), 1)
    wrong += check("variable == other is %lld", number_of(word == other), 0)
    wrong += check("variable not= other is %lld", number_of(word not= other), 1)
    wrong += check("variable not= same is %lld", number_of(word not= same), 0)
    wrong += check("variable == literal is %lld", number_of(word == "Hi"), 1)
    wrong += check("literal == variable is %lld", number_of("Hi" == word), 1)
    wrong += check("variable not= literal is %lld", number_of(word not= "Hi"), 0)

    // Different lengths, and the same length with a different byte at each place.
    wrong += check("prefix is %lld", number_of(word == "H"), 0)
    wrong += check("longer is %lld", number_of(word == "Hii"), 0)
    wrong += check("first byte is %lld", number_of(word == "Ki"), 0)
    wrong += check("last byte is %lld", number_of(word == "Hj"), 0)
    wrong += check("different case is %lld", number_of(word == "hi"), 0)

    // The empty string is the same as another one only.
    nothing : Str
    wrong += check("nothing == empty is %lld", number_of(nothing == ""), 1)
    wrong += check("nothing == word is %lld", number_of(nothing == word), 0)
    wrong += check("word not= nothing is %lld", number_of(word not= nothing), 1)

    // A typed constant, a parameter, a result, a field and an element.
    wrong += check("typed constant is %lld", number_of(NAME == "Mialu"), 1)
    wrong += check("parameter is %lld", number_of(is_hello("hello")), 1)
    wrong += check("parameter other is %lld", number_of(is_hello("help")), 0)
    wrong += check("result is %lld", number_of(greeting(true) == "Good day"), 1)
    person := Person { name = "Eve", age = 40 }
    wrong += check("field is %lld", number_of(person.name == "Eve"), 1)
    wrong += check("field other is %lld", number_of(person.name == "Adam"), 0)
    names := [const]Str { "Bob", "Alice", "Charlie" }
    wrong += check("element is %lld", number_of(names[1] == "Alice"), 1)
    wrong += check("elements are %lld", number_of(names[0] == names[2]), 0)

    // As a condition, with `and` and `or`, and in a loop, which compares many times.
    if word == "Hi" and word not= other ->
        wrong += check("condition is %lld", 1, 1)
    else ->
        wrong += check("condition is %lld", 0, 1)
    wrong += check("or is %lld", number_of(word == "no" or word == "Hi"), 1)
    count := 0
    for name in names ->
        if name not= "Alice" ->
            count += 1
    wrong += check("names that are not Alice are %lld", count, 2)

    // The same bytes in two places are the same strings.
    joined : Str = "Mi" ++ "alu"
    wrong += check("joined is %lld", number_of(joined == NAME), 1)

    return wrong

// A string literal can have the escape sequences of a rune literal, and each stands for one
// character, which is part of the string as its UTF-8 bytes. The results are the ones that the
// language specification gives.

/// The strings that have a letter escape, where the length is the number of characters.
escaped_letters :: proc() Int ->
    text := "a\tb\nc\rd"
    return length_of(text) * 1000 + cast(Int)text[1] * 10 + cast(Int)text[3]

/// The same character written in every form is the same character.
escaped_numbers :: proc() Int ->
    text := "\101\x41\u0041\U00000041"
    wrong := 0
    for character in text ->
        if character not= 'A' ->
            wrong += 1
    return length_of(text) * 10 + wrong

/// Characters of more than one byte, by their code points.
escaped_non_ascii :: proc() Int ->
    text := "\u00e9\u65e5\U0001F680"
    total := 0
    if text[0] == 'é' ->
        total += 1
    if text[1] == '日' ->
        total += 10
    if text[2] == '🚀' ->
        total += 100
    return total

/// A quote and a backslash in a string, which would end it or start an escape sequence.
escaped_quotes :: proc() Int ->
    text := "\"\\\'"
    return length_of(text) * 1000 + cast(Int)text[0] + cast(Int)text[1] + cast(Int)text[2]

/// Escape sequences in text that is joined when the program is compiled.
escaped_joined :: proc() Int ->
    text := "a\n" ++ "b\t" ++ 'c'
    return length_of(text) * 100 + cast(Int)text[1]

/// The number of wrong results of escape sequences.
check_escapes :: proc() Int ->
    wrong := 0
    wrong += check("escaped_letters() is %lld", escaped_letters(), 7100)
    wrong += check("escaped_numbers() is %lld", escaped_numbers(), 40)
    wrong += check("escaped_non_ascii() is %lld", escaped_non_ascii(), 111)
    wrong += check("escaped_quotes() is %lld", escaped_quotes(), 3000 + 34 + 92 + 39)
    wrong += check("escaped_joined() is %lld", escaped_joined(), 510)
    return wrong

// A for statement over a string goes through its characters, which are code points, and the
// iterator is a `Rune`: `for character in "Héllo"` runs 5 times, though the string has 6 bytes. The
// iteration decodes the UTF-8 as it goes, so it takes as long as the string, which a loop over
// the indexes of a subscript does not. `break` and `continue` work as in any for statement.

count_characters :: proc(text: Str) Int ->
    count := 0
    for character in text ->
        count += 1
    return count

/// The sum of the code points of a string.
sum_of_code_points :: proc(text: Str) Int ->
    total := 0
    for character in text ->
        total += cast(Int)character
    return total

/// The number of wrong results of for statements over strings.
check_iteration :: proc() Int ->
    wrong := 0

    wrong += check("Héllo has %lld characters", count_characters("Héllo"), 5)
    wrong += check("abc has %lld characters", count_characters("abc"), 3)
    wrong += check("empty has %lld characters", count_characters(""), 0)
    nothing : Str
    wrong += check("nothing has %lld characters", count_characters(nothing), 0)
    wrong += check("mixed has %lld characters", count_characters("aé€🚀z"), 5)

    // The code points of 1, 2, 3 and 4 bytes: 97 + 233 + 8364 + 128640 + 122.
    wrong += check("sum is %lld", sum_of_code_points("aé€🚀z"), 137456)
    wrong += check("ASCII sum is %lld", sum_of_code_points("abc"), 294)

    // The characters come in order, and an iterator is a Rune that can be compared.
    order := 0
    for character in "äiti" ->
        order = order * 1000 + cast(Int)character
    wrong += check("order is %lld", order, 228105116105)

    vowels := 0
    for character in "Héllo, wörld" ->
        if character == 'é' or character == 'ö' or character == 'o' ->
            vowels += 1
    wrong += check("vowels are %lld", vowels, 3)

    // `break` and `continue`.
    skipped := 0
    for character in "a,b,c" ->
        if character == ',' ->
            continue
        skipped += 1
    wrong += check("without commas %lld", skipped, 3)
    before_comma := 0
    for character in "ab,cd" ->
        if character == ',' ->
            break
        before_comma += 1
    wrong += check("before the comma %lld", before_comma, 2)

    // A slice, a variable and a nested loop.
    text := "Hello, World!"
    inner := 0
    for character in text[7:12] ->
        inner += 1
    wrong += check("a slice has %lld characters", inner, 5)
    pairs := 0
    for first in "ab" ->
        for second in "xyz" ->
            pairs += 1
    wrong += check("pairs are %lld", pairs, 6)
    return wrong

// A string is bytes, but it is subscripted by the character, which is a code point and not a byte:
// `s[0]` of "äiti" is the `Rune` 'ä', which is two bytes, and `s[1]` is 'i'. A subscript has to walk
// over the string from its start, one character after the other, so it takes as long as the index
// is large. `length_of` of a string is the number of its characters too, and not its bytes.

TITLE : Str : "Älä"

code_point :: proc(text: Str, index: Int) Int ->
    return cast(Int)text[index]

/// The number of wrong results of subscripts.
check_subscripts :: proc() Int ->
    wrong := 0

    // One byte for each character.
    plain := "abc"
    wrong += check("a is %lld", cast(Int)plain[0], 97)
    wrong += check("c is %lld", cast(Int)plain[2], 99)
    wrong += check("length of abc is %lld", length_of(plain), 3)

    // Two bytes for the first character: ä is U+00E4.
    s := "äiti"
    wrong += check("first is %lld", cast(Int)s[0], 228)
    wrong += check("second is %lld", cast(Int)s[1], 105)
    wrong += check("last is %lld", cast(Int)s[3], 105)
    wrong += check("characters are %lld", length_of(s), 4)
    wrong += check("a Rune is a Rune: %lld", number_of_equal(s[1], 'i'), 1)

    // Characters of 1, 2, 3 and 4 bytes.
    mixed := "aé€🚀z"
    wrong += check("a is %lld", cast(Int)mixed[0], 97)
    wrong += check("é is %lld", cast(Int)mixed[1], 233)
    wrong += check("€ is %lld", cast(Int)mixed[2], 8364)
    wrong += check("rocket is %lld", cast(Int)mixed[3], 128640)
    wrong += check("z is %lld", cast(Int)mixed[4], 122)
    wrong += check("characters of mixed are %lld", length_of(mixed), 5)

    // A computed index, a parameter and a typed constant.
    index := 1
    wrong += check("computed is %lld", cast(Int)mixed[index + 1], 8364)
    wrong += check("parameter is %lld", code_point("héllo", 1), 233)
    wrong += check("constant is %lld", cast(Int)TITLE[0], 196)
    wrong += check("constant length is %lld", length_of(TITLE), 3)

    // The empty string has no characters.
    nothing : Str
    wrong += check("nothing has %lld", length_of(nothing), 0)
    wrong += check("empty has %lld", length_of(""), 0)

    // A loop that reads every character.
    total := 0
    for i in 0..<length_of(mixed) ->
        total += 1
    wrong += check("visited %lld", total, 5)
    return wrong

number_of_equal :: proc(a: Rune, b: Rune) Int ->
    if a == b ->
        return 1
    return 0

// A slice of a string, `s[low:high]`, is another string: the characters from `low` up to, and not
// including, `high`. The bounds count characters, as the subscript does, and not bytes, and the
// string that it makes views the bytes of the one that it is a slice of. A bound that is outside of
// the string stops the program.

/// Whether a slice has the characters that are written, which is also a test of `==`.
is_same :: proc(text: Str, expected: Str) Int ->
    if text == expected ->
        return 1
    return 0

part_of :: proc(text: Str, low: Int, high: Int) Str ->
    return text[low:high]

/// The number of wrong results of slices.
check_slices :: proc() Int ->
    wrong := 0

    text := "Hello, World!"
    hello := text[0:5]
    world := text[7:12]
    wrong += check("Hello is %lld", is_same(hello, "Hello"), 1)
    wrong += check("World is %lld", is_same(world, "World"), 1)
    wrong += check("Hello length is %lld", length_of(hello), 5)
    wrong += check("whole is %lld", is_same(text[0:13], text), 1)
    wrong += check("last is %lld", is_same(text[12:13], "!"), 1)

    // An empty slice, at the start, in the middle and at the end.
    wrong += check("empty at start is %lld", length_of(text[0:0]), 0)
    wrong += check("empty in the middle is %lld", length_of(text[6:6]), 0)
    wrong += check("empty at end is %lld", length_of(text[13:13]), 0)
    wrong += check("empty is the empty string %lld", is_same(text[4:4], ""), 1)

    // The bounds are characters, not bytes: ä takes two bytes and € three.
    s := "äiti"
    wrong += check("ä is %lld", is_same(s[0:1], "ä"), 1)
    wrong += check("iti is %lld", is_same(s[1:4], "iti"), 1)
    wrong += check("äi is %lld", is_same(s[0:2], "äi"), 1)
    wrong += check("äi has %lld characters", length_of(s[0:2]), 2)
    mixed := "a€b🚀c"
    wrong += check("€b is %lld", is_same(mixed[1:3], "€b"), 1)
    wrong += check("rocket is %lld", is_same(mixed[3:4], "🚀"), 1)
    wrong += check("rocket code point is %lld", cast(Int)mixed[3:4][0], 128640)

    // A slice of a slice, a computed bound and a parameter.
    inner := text[7:13][1:4]
    wrong += check("slice of a slice is %lld", is_same(inner, "orl"), 1)
    low := 2
    wrong += check("computed is %lld", is_same(text[low:low + 3], "llo"), 1)
    wrong += check("parameter is %lld", is_same(part_of("héllo", 1, 3), "él"), 1)

    // A slice is a string like any other, subscripted and compared.
    wrong += check("subscript of a slice is %lld", cast(Int)text[7:12][0], 87)
    wrong += check("not= is %lld", is_same(text[0:4], "Hello"), 0)
    return wrong

// The bounds of the slice of a string can be left out as well: `s[:3]` starts at the first character,
// `s[3:]` goes to the last, and `s[:]` has all of them. The bounds count characters and not bytes,
// as when they are written, so each of the characters of "añ🚀é" is one, though it is one to four
// bytes. A chunk of a string, `s[offset:offset + length]`, can be written `s[offset:][:length]` too.

/// A slice without a high bound in a procedure that has nothing else on the stack of values, which
/// needs a word for the bound less than one that has it.
rest :: proc(text: Str) Int ->
    return length_of(text[1:])

/// The number of wrong results of slices with bounds left out.
check_left_out_bounds :: proc() Int ->
    wrong := 0
    s := "hello, world"

    // The four ways to write the whole string.
    wrong += check("s[0:12] is the string: %lld", is_same(s[0:12], s), 1)
    wrong += check("s[:12] is the string: %lld", is_same(s[:12], s), 1)
    wrong += check("s[0:] is the string: %lld", is_same(s[0:], s), 1)
    wrong += check("s[:] is the string: %lld", is_same(s[:], s), 1)

    // The start and the end of the string.
    wrong += check("s[:5] is hello: %lld", is_same(s[:5], "hello"), 1)
    wrong += check("s[7:] is world: %lld", is_same(s[7:], "world"), 1)
    wrong += check("s[12:] has no characters: %lld", length_of(s[12:]), 0)
    wrong += check("s[:0] has no characters: %lld", length_of(s[:0]), 0)

    // A chunk of the string, in the two ways to write it.
    offset := 7
    length := 3
    wrong += check("s[offset:offset + length] is wor: %lld", is_same(s[offset:offset + length], "wor"), 1)
    wrong += check("s[offset:][:length] is wor: %lld", is_same(s[offset:][:length], "wor"), 1)
    wrong += check("s[:5][1:][:3] is ell: %lld", is_same(s[:5][1:][:3], "ell"), 1)

    // The bounds count characters, so bytes of a character are never cut.
    t := "añ🚀é!"
    wrong += check("t[:2] is añ: %lld", is_same(t[:2], "añ"), 1)
    wrong += check("t[2:] is 🚀é!: %lld", is_same(t[2:], "🚀é!"), 1)
    wrong += check("t[2:][:1] is 🚀: %lld", is_same(t[2:][:1], "🚀"), 1)
    wrong += check("t[4:] is !: %lld", is_same(t[4:], "!"), 1)
    wrong += check("t[:] has %lld characters", length_of(t[:]), length_of(t))
    wrong += check("rest(s) has the characters %lld", rest(s), 11)
    return wrong

// The built-in procedure `try_str_to_int`, which makes an `Int` of a string and says whether the
// string was one: an optional `-` and one or more of the digits 0 to 9, and nothing else, that
// fits in an `Int`. For any other string the number is 0 and the second value is false.

/// Prints a line with the number and whether it was a number, and counts it as wrong when it is
/// not what was expected.
check_converted :: proc(format: C_Str, number: Int, is_ok: Bool, expected: Int, expected_ok: Bool) Int ->
    is_ok_number := 0
    if is_ok ->
        is_ok_number = 1
    printf(format, number, is_ok_number)
    if number == expected and is_ok == expected_ok ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

/// Converts a string that is only known when the program runs.
convert :: proc(text: Str) (Int, Bool) ->
    number, is_ok := try_str_to_int(text)
    return number, is_ok

/// The number of wrong results of `try_str_to_int`.
check_to_integer :: proc() Int ->
    wrong := 0

    number, is_ok := try_str_to_int("0")
    wrong += check_converted("0 is %lld, ok %lld", number, is_ok, 0, true)
    seven, seven_ok := try_str_to_int("7")
    wrong += check_converted("7 is %lld, ok %lld", seven, seven_ok, 7, true)

    first, first_ok := try_str_to_int("42")
    wrong += check_converted("42 is %lld, ok %lld", first, first_ok, 42, true)
    second, second_ok := try_str_to_int("-42")
    wrong += check_converted("-42 is %lld, ok %lld", second, second_ok, -42, true)
    third, third_ok := try_str_to_int("-0")
    wrong += check_converted("-0 is %lld, ok %lld", third, third_ok, 0, true)
    fourth, fourth_ok := try_str_to_int("0042")
    wrong += check_converted("0042 is %lld, ok %lld", fourth, fourth_ok, 42, true)

    // The largest and the smallest Int fit, and one more does not.
    largest, largest_ok := try_str_to_int("9223372036854775807")
    wrong += check_converted("largest is %lld, ok %lld", largest - 9223372036854775806, largest_ok, 1, true)
    smallest, smallest_ok := try_str_to_int("-9223372036854775808")
    smallest_plus := smallest + 9223372036854775807
    wrong += check_converted("smallest is %lld, ok %lld", smallest_plus, smallest_ok, -1, true)
    over, over_ok := try_str_to_int("9223372036854775808")
    wrong += check_converted("over is %lld, ok %lld", over, over_ok, 0, false)
    under, under_ok := try_str_to_int("-9223372036854775809")
    wrong += check_converted("under is %lld, ok %lld", under, under_ok, 0, false)
    long, long_ok := try_str_to_int("99999999999999999999")
    wrong += check_converted("long is %lld, ok %lld", long, long_ok, 0, false)

    // What is not a number.
    nothing, nothing_ok := try_str_to_int("")
    wrong += check_converted("empty is %lld, ok %lld", nothing, nothing_ok, 0, false)
    sign, sign_ok := try_str_to_int("-")
    wrong += check_converted("- is %lld, ok %lld", sign, sign_ok, 0, false)
    plus, plus_ok := try_str_to_int("+5")
    wrong += check_converted("+5 is %lld, ok %lld", plus, plus_ok, 0, false)
    space, space_ok := try_str_to_int(" 5")
    wrong += check_converted("space 5 is %lld, ok %lld", space, space_ok, 0, false)
    trailing, trailing_ok := try_str_to_int("5 ")
    wrong += check_converted("5 space is %lld, ok %lld", trailing, trailing_ok, 0, false)
    letters, letters_ok := try_str_to_int("12a")
    wrong += check_converted("12a is %lld, ok %lld", letters, letters_ok, 0, false)
    word, word_ok := try_str_to_int("abc")
    wrong += check_converted("abc is %lld, ok %lld", word, word_ok, 0, false)
    twice, twice_ok := try_str_to_int("--5")
    wrong += check_converted("--5 is %lld, ok %lld", twice, twice_ok, 0, false)
    below, below_ok := try_str_to_int("/")
    wrong += check_converted("/ is %lld, ok %lld", below, below_ok, 0, false)
    above, above_ok := try_str_to_int(":")
    wrong += check_converted(": is %lld, ok %lld", above, above_ok, 0, false)

    // A string that is known only when the program runs, and one that is a variable.
    name := "123"
    value, value_ok := convert(name)
    wrong += check_converted("variable is %lld, ok %lld", value, value_ok, 123, true)
    rune_text := "12" ++ "34"
    joined, joined_ok := try_str_to_int(rune_text)
    wrong += check_converted("joined is %lld, ok %lld", joined, joined_ok, 1234, true)
    nothing_text : Str
    unset, unset_ok := try_str_to_int(nothing_text)
    wrong += check_converted("a Str without a value is %lld, ok %lld", unset, unset_ok, 0, false)

    // The value can be left out.
    _, only_ok := try_str_to_int("9")
    wrong += check_converted("only ok is %lld, ok %lld", 0, only_ok, 0, true)
    return wrong

// `int_to_str` makes the decimal text of an integer that is known when the program is compiled, so
// the result is a constant string: it can be joined with `++`, compared and given to a
// constant.

MAJOR :: 1
MINOR :: 20
PATCH : I32 : 300
LEAST :: -9223372036854775807 - 1

VERSION :: int_to_str(MAJOR) ++ '.' ++ int_to_str(MINOR) ++ '.' ++ int_to_str(PATCH)
SUM :: int_to_str(MAJOR + MINOR)

/// Prints the name of the check, and counts it as wrong when it did not hold.
check_true :: proc(name: C_Str, is_true: Bool) Int ->
    if is_true ->
        puts(name)
        return 0
    puts("wrong:")
    puts(name)
    return 1

/// The number of wrong results of `int_to_str`.
check_int_to_str :: proc() Int ->
    wrong := 0
    wrong += check_true("zero", int_to_str(0) == "0")
    wrong += check_true("a literal", int_to_str(42) == "42")
    wrong += check_true("negative", int_to_str(-7) == "-7")
    wrong += check_true("the largest", int_to_str(9223372036854775807) == "9223372036854775807")
    wrong += check_true("the smallest", int_to_str(LEAST) == "-9223372036854775808")
    wrong += check_true("an I32", int_to_str(PATCH) == "300")
    wrong += check_true("arithmetic", SUM == "21")
    wrong += check_true("joined", VERSION == "1.20.300")
    wrong += check_true("length", length_of(VERSION) == 8)
    text := int_to_str(MINOR)
    wrong += check_true("a variable", text == "20")
    return wrong

main :: proc() Int ->
    wrong := 0
    wrong += check_bytes_to_str()
    wrong += check_comparisons()
    wrong += check_escapes()
    wrong += check_iteration()
    wrong += check_subscripts()
    wrong += check_slices()
    wrong += check_left_out_bounds()
    wrong += check_to_integer()
    wrong += check_int_to_str()
    return wrong
