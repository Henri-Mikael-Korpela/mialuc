// A Str is two numbers: the address of its bytes in memory, and their count.
// A procedure that returns one gives them as an array.
const name = get_name();
console.log("Address and length:", name);

// Str(...) reads the bytes, and makes a JavaScript string of them.
console.log("Name:", Str(name));

// `==` and `not=` compare two strings by their bytes: they are the same when they have the same
// length and the same bytes. Strings have no order, so `<` is an error.
console.log("print == print, and print not= run:", Boolean(is_same_command()),
    Boolean(is_other_command()));
console.log("A longer string, and one with a different byte, are not the same:",
    Boolean(is_longer_the_same()), Boolean(is_other_byte_the_same()));
console.log("Nothing is the same as the empty string, and not as text:",
    Boolean(is_empty_the_same()), Boolean(is_nothing_the_same_as_text()));
console.log("A result is compared as a parameter:", Boolean(is_greeting_hello()));
console.log("The people called Alice, which is 2:", count_alices());

// A constant that is a string is a procedure without parameters.
// A Str parameter takes the two numbers, so `...` passes a string on.
console.log("Greeting:", Str(greeting()));
console.log("Echo:", Str(echo(...greeting())));
console.log("Second:", Str(last_text(1, ...greeting(), ...empty())));
// `++` joins strings and runes when the program is compiled.
console.log("Excited:", Str(excited()));
console.log("Framed:", Str(framed()));
console.log("Framed again:", Str(framed_again()));

// A string is its address and length, and `Str` reads the text of them, so what is shown is the text
// that the escape sequences stand for. `JSON.stringify` writes the control characters back as
// escape sequences, so that they can be seen.
console.log("Letters:", JSON.stringify(Str(escaped_spaces())));
console.log("Controls, 7 8 27 12 11:", [...Str(escaped_controls())].map(c => c.codePointAt(0)).join(" "));
console.log("Quotes:", JSON.stringify(Str(escaped_quotes())));
console.log("Numbers, AAAA A:", Str(escaped_numbers()));
console.log("Non ASCII, é 日本 🚀:", Str(escaped_non_ascii()));
console.log("Joined:", JSON.stringify(Str(escaped_joined())));
console.log("Not a constant:", JSON.stringify(Str(escaped_described())));
console.log("Characters, 3:", escaped_character_count());
console.log("Second character, é U+E9:", "U+" + escaped_second_character().toString(16).toUpperCase());

// A for statement over a string goes through its characters, as Runes, which are plain numbers for
// JavaScript: their code points.
console.log("Héllo has 5 characters, though 6 bytes:", count_characters());
console.log("The code points of aé€🚀z add up to 137456:", sum_of_code_points());
console.log("The vowels of Héllo, wörld, which are é, o and ö:", count_vowels());
console.log("break and continue, 2 and 3:", count_before_comma(), count_without_commas());
console.log("A string that has no value has no characters:", count_nothing());

// A string is subscripted by the character, and a Rune is a plain number for JavaScript, its code
// point, so 'ä' is 228. An index that is outside of the string traps, as it does for an array.
console.log("The first and the second character of äiti, 228 and 105:", first_character(),
    second_character());
console.log("Characters of 1, 2, 3 and 4 bytes:",
    [0n, 1n, 2n, 3n, 4n].map((index) => character_at(index)));
console.log("aé€🚀z has 5 characters, though it has 11 bytes:", character_count());
console.log("A string without a value has no characters:", Boolean(is_empty()));
try {
    character_at(5n);
} catch (error) {
    console.log("An index that is not below the number of characters traps:", error.message);
}

// A slice of a string is a string, so JavaScript gets it as an address and a length, and Str(...)
// reads the bytes. It views the bytes of the string that it is a slice of.
console.log("text[0:5] and text[7:12] of Hello, World!:", Str(hello()), Str(world()));
console.log("The bounds are characters, so äiti[1:4] and äiti[0:2] are:", Str(without_first()),
    Str(with_first()));
console.log("An empty slice has 0 characters:", empty_slice_length());
console.log("A slice of a slice, and the Rune at index 2 of World, which is r, 114:", Str(inner()),
    third_character_of_world());
console.log("The whole string is a slice too:", Str(slice_past_the_end(5n)));
try {
    slice_past_the_end(6n);
} catch (error) {
    console.log("A bound that is past the end traps:", error.message);
}

// A Str is returned as the address of its bytes and their count, which Str() reads.
console.log("s[0:12], s[:12], s[0:] and s[:] are the same string, 0:", whole_string());
console.log("\"hello, world\"[:5] and [7:] are hello and world:", Str(start()), Str(end()));
console.log("s[7:7 + 3] and s[7:][:3] are both wor:", Str(chunk(7, 3)), Str(chunk_of_a_slice(7, 3)));
console.log("t[2:][:1] of \"añ🚀é!\" is 🚀, t[2:] has 3 characters and t[:2] has 2:", Str(characters()),
    bounded_character_count());
try {
    low_bound_past_the_end(6);
} catch (error) {
    console.log("\"hello\"[6:] traps:", error.message);
}
console.log("\"hello\"[5:] has no characters, and does not trap:", low_bound_past_the_end(5));

// try_str_to_int gives the number that a string is and whether it was a number. JavaScript calls
// procedures that return one of them, and an Int is a BigInt.
console.log("1234 and -42:", parse_number(), parse_negative());
console.log("abc, the empty string, - and 12a are not numbers:", Boolean(is_word_a_number()),
    Boolean(is_empty_a_number()), Boolean(is_sign_a_number()), Boolean(is_trailing_text_a_number()));
console.log("The largest and the smallest Int:", largest(), smallest());
console.log("One more than either is not a number:", Boolean(is_too_large_a_number()),
    Boolean(is_too_small_a_number()));
console.log("Strings that are variables, 40 and 2:", sum_of_two());

// The text of a number that is known when the program is compiled is a constant string.
console.log("The version is 1.20.300, which is 8 characters long:", version_length());
console.log("The smallest number is 20 characters long:", least_length());
