// C_Bool: the `bool` of C. It is a type of its own, so a `Bool` is made one with a cast, and the
// other way round, and an untyped `true` or `false` is one where one is wanted. It is a truth value
// for a condition, `not`, `and` and `or`, and it takes one byte in an array and what a pointer
// points to, as `bool` does in C. Only its lowest byte is read from what C gives: C does not say
// what the rest of a register is, so a result that C returns is cut to its lowest byte. The exit
// code is the number of wrong results, 0.

package c_bool

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int, expected: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...
    memcpy :: proc(target: ^Byte, source: ^C_Bool, count: Int) ^Byte -> ...
    /// `strlen` gives a `size_t`, and it is declared with a `C_Bool` here on purpose, to see that
    /// only its lowest byte is the value: 256 has the lowest byte 0, so it is false.
    strlen :: proc(text: ^Byte) C_Bool -> ...

ENABLED : C_Bool : true
DISABLED : C_Bool : false

Settings :: struct ->
    fullscreen: C_Bool
    vsync: C_Bool

check :: proc(wrong: ^Int, number: Int, expected: Int) ->
    if number not= expected ->
        printf("result %lld is not %lld\n", number, expected)
        wrong^ += 1

/// A parameter and a result of a procedure of the program are a `C_Bool` too.
flipped :: proc(flag: C_Bool) C_Bool ->
    return cast(C_Bool)(not flag)

/// A procedure that C can call has no context, and takes and gives a `C_Bool` as C does.
both :: proc #(contextless) (first: C_Bool, second: C_Bool) C_Bool ->
    return cast(C_Bool)(first and second)

/// The length of the text that is made of `count` letters, as C measures it.
length_of_letters :: proc(count: Int) C_Bool ->
    letters := make([]Byte, count + 1)
    for i in 0..<count ->
        letters[i] = 'a'
    letters[count] = 0
    result := strlen(@letters[0])
    destroy(letters)
    return result

main :: proc() Int ->
    wrong := 0

    // An untyped truth value is a `C_Bool` where one is wanted, and so is a constant of that type.
    flag : C_Bool = true
    other := DISABLED
    check(@wrong, cast(Int)flag, 1)
    check(@wrong, cast(Int)other, 0)
    check(@wrong, cast(Int)(flag == ENABLED), 1)
    check(@wrong, cast(Int)(flag not= other), 1)
    check(@wrong, cast(Int)(other == false), 1)

    // A `C_Bool` is a truth value for a condition, `not`, `and` and `or`.
    total := 0
    if flag ->
        total += 1
    if not other ->
        total += 10
    if flag and not other ->
        total += 100
    if other or flag ->
        total += 1000
    check(@wrong, total, 1111)

    // A cast makes a `Bool` of it and the other way round.
    truth := cast(Bool)flag
    check(@wrong, cast(Int)truth, 1)
    check(@wrong, cast(Int)(cast(C_Bool)(1 == 2)), 0)
    check(@wrong, cast(Int)flipped(flag), 0)
    check(@wrong, cast(Int)flipped(other), 1)

    // A procedure that C can call, through a pointer to it.
    call := both
    check(@wrong, cast(Int)call(true, true), 1)
    check(@wrong, cast(Int)call(true, false), 0)

    // The elements of an array take one byte each, as in C, so C copies them as bytes.
    flags := [4]C_Bool { true, false, true, true }
    bytes := [4]Byte { 9, 9, 9, 9 }
    memcpy(@bytes[0], @flags[0], 4)
    check(@wrong, cast(Int)bytes[0], 1)
    check(@wrong, cast(Int)bytes[1], 0)
    check(@wrong, cast(Int)bytes[3], 1)

    // Writing through a pointer writes one byte and leaves the elements next to it.
    pointer := @flags[1]
    pointer^ = true
    memcpy(@bytes[0], @flags[0], 4)
    check(@wrong, cast(Int)bytes[0] + cast(Int)bytes[1] + cast(Int)bytes[2], 3)

    // A dynamic array and an array slice have elements of a byte too.
    grown := [dynamic]C_Bool
    append(@grown, true, false, true)
    count := 0
    for value in grown ->
        if value ->
            count += 1
    check(@wrong, count, 2)
    allocated := make([]C_Bool, 3)
    allocated[2] = true
    memcpy(@bytes[0], @allocated[0], 3)
    check(@wrong, cast(Int)bytes[0] + cast(Int)bytes[2], 1)
    destroy(allocated)

    // A field of a struct is a word, and a `C_Bool` too.
    settings := Settings { fullscreen = true, vsync = false }
    settings.vsync = flipped(settings.vsync)
    check(@wrong, cast(Int)settings.fullscreen + cast(Int)settings.vsync, 2)

    // The result of C is cut to its lowest byte: 1 letter is 1, which is true, 256 letters are
    // 0x100, whose lowest byte is 0, and 257 are 0x101, which is true again. A real `bool` is 0
    // or 1 in its lowest byte, and the rest of the register is what the program does not read.
    check(@wrong, cast(Int)length_of_letters(1), 1)
    check(@wrong, cast(Int)length_of_letters(0), 0)
    check(@wrong, cast(Int)length_of_letters(256), 0)
    check(@wrong, cast(Int)length_of_letters(257), 1)

    if wrong == 0 ->
        puts("C_Bool: every result is right")
    return wrong
