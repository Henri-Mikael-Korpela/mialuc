// A rune literal, and a constant of one that has no type, are untyped: each is a `Byte` wherever a
// `Byte` is wanted and the rune is in the ASCII range, from 0 to 127, and a `Rune` everywhere else.

package untyped_runes

ZERO :: '0'
NINE :: '9'
QUESTION :: '?'

DOT : Byte : '.'

separator #(static) : Byte = ' '

/// The number that the digits at the start of the bytes make.
number_of :: proc(bytes: []Byte) Int ->
    number := 0
    for value in bytes ->
        if value < ZERO or value > NINE ->
            break
        number = number * 10 + cast(Int)value - cast(Int)ZERO
    return number

parsed :: proc() Int ->
    text := [const]Byte { '4', '2', DOT, 'x' }
    return number_of(text[:])

/// A rune is a value that is returned where a `Byte` is.
digit_or_question :: proc(value: Byte) Byte ->
    if value >= ZERO and '9' >= value ->
        return value
    return QUESTION

changed :: proc() Int ->
    value : Byte = ZERO
    value = 'a'
    value = value & '_'
    elements := [3]Byte { .. = QUESTION }
    elements[1] = value
    separator = DOT
    return cast(Int)elements[0] + cast(Int)elements[1] + cast(Int)separator

/// Where nothing wants a `Byte`, the constant is a `Rune`, which any character is.
as_rune :: proc() Rune ->
    character := ZERO
    character = '€'
    return character
