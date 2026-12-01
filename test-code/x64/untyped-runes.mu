// A rune literal, and a constant of one that has no type, are untyped: each is a `Byte` wherever a
// `Byte` is wanted and the rune is in the ASCII range, from 0 to 127, and a `Rune` everywhere else.
// So bytes are looked for, ordered and made with characters, without a cast. The exit code is the
// number of wrong results, 0.

package untyped_runes

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int, expected: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// Untyped runes, which have no type of their own.
ZERO :: '0'
NINE :: '9'
SPACE :: ' '
QUESTION :: '?'

/// A typed constant of a `Byte`, from a rune.
DOT : Byte : '.'

/// A comparison and an operator of bits of constants.
IS_DIGIT_ORDERED :: DOT < ZERO and ZERO < NINE
LOWER_BIT :: DOT | SPACE

Pair :: struct ->
    first: Byte
    second: Byte

separator #(static) : Byte = SPACE

check :: proc(wrong: ^Int, number: Int, expected: Int) ->
    if number not= expected ->
        printf("result %lld is not %lld\n", number, expected)
        wrong^ += 1

/// A rune is ordered with a byte, on either side.
is_digit :: proc(value: Byte) Bool ->
    return value >= ZERO and '9' >= value

/// A rune is a value that is returned where a `Byte` is.
digit_or_question :: proc(value: Byte) Byte ->
    if is_digit(value) ->
        return value
    return QUESTION

/// The number that the digits at the start of the bytes make.
number_of :: proc(bytes: []Byte) Int ->
    number := 0
    for value in bytes ->
        if value < ZERO or value > NINE ->
            break
        number = number * 10 + cast(Int)value - cast(Int)ZERO
    return number

main :: proc() Int ->
    wrong := 0

    text := [const]Byte { '4', '2', '.', 'x' }
    check(%wrong, number_of(text[:]), 42)
    check(%wrong, cast(Int)digit_or_question(text[0]), 52)
    check(%wrong, cast(Int)digit_or_question(text[2]), 63)

    // A definition, an assignment, a field, an element and a dynamic array.
    value : Byte = ZERO
    value = 'a'
    check(%wrong, cast(Int)value, 97)
    value = value & '_'
    check(%wrong, cast(Int)value, 65)
    pair := Pair { first = SPACE, second = 'b' }
    pair.first = NINE
    check(%wrong, cast(Int)pair.first + cast(Int)pair.second, 155)
    filled := [3]Byte { .. = QUESTION }
    filled[1] = DOT
    check(%wrong, cast(Int)filled[0] + cast(Int)filled[1], 109)
    collected := [dynamic]Byte
    append(%collected, ZERO, '1', SPACE)
    check(%wrong, length_of(collected), 3)
    check(%wrong, cast(Int)collected[1], 49)
    check(%wrong, cast(Int)separator, 32)
    check(%wrong, cast(Int)LOWER_BIT, 46)
    if not IS_DIGIT_ORDERED ->
        check(%wrong, 0, 1)

    // Where nothing wants a `Byte`, the constant is a `Rune`, which any character is.
    character := ZERO
    character = '€'
    check(%wrong, cast(Int)character, 8364)
    for found in "a0" ->
        if found == ZERO ->
            check(%wrong, cast(Int)found, 48)
    check(%wrong, length_of("x" ++ ZERO), 2)

    if wrong == 0 ->
        puts("untyped runes: every result is right")
    return wrong
