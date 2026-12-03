// A `C_Str` is the address of bytes that end with a zero, as a C string does, for passing text to
// code written in C. str_to_c_str makes one of a string literal or of a constant that is a string,
// which is in the read-only data of the program, and a literal and an untyped constant are a
// `C_Str` where one is wanted. `++` joins strings and runes when the program is compiled, so a
// joined string is in the read-only data too. The exit code of the program is 0.

package c_strings

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

/// A string that is made of numbers when the program is compiled.
VERSION :: int_to_str(1) ++ '.' ++ int_to_str(20) ++ '.' ++ int_to_str(300)

greeting :: "Hello from a constant!"
farewell :: "Goodbye from a constant!"

// A rune can be joined to a string on either side, and the result can be joined again.
exclamation :: '!'
excited :: greeting ++ exclamation ++ " " ++ '🚀'

// A constant that has the type Str can be joined as well.
framed : Str : '«' ++ excited ++ '»' ++ " " ++ farewell

say :: proc(text: C_Str) ->
    puts(text)

main :: proc() Int ->
    puts(str_to_c_str(greeting))
    say(str_to_c_str(farewell))
    puts(str_to_c_str(excited))
    say(str_to_c_str(framed))
    puts(str_to_c_str("<" ++ framed ++ '>'))
    // A string literal as it is, whose escape sequences are its UTF-8 bytes.
    puts("a\tb\u00e9\U0001F680 and a \"quote\"")
    puts(str_to_c_str(VERSION))
    return 0
