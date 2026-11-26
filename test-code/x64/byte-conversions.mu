// `try_int_to_byte` makes a `Byte` of an `Int`, and says whether it could: the number must be from
// 0 to 255, and for any other one the `Byte` is 0 and the second value is `false`. The exit code of
// the program is the number of wrong results, 0.

package byte_conversions

import "mu:slices"
import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

/// A polymorphic procedure whose type parameter is the type of what it is given.
same :: proc(value: $T) T ->
    return value

/// The number of the byte of `number`, and 1000 more when there is one.
converted :: proc(number: Int) Int ->
    value, is_byte := try_int_to_byte(number)
    if is_byte ->
        return cast(Int)value + 1000
    return cast(Int)value

main :: proc() Int ->
    wrong := 0

    wrong += check("0 is %lld", converted(0), 1000)
    wrong += check("1 is %lld", converted(1), 1001)
    wrong += check("255 is %lld", converted(255), 1255)
    wrong += check("256 is %lld", converted(256), 0)
    wrong += check("-1 is %lld", converted(-1), 0)
    wrong += check("-256 is %lld", converted(-256), 0)
    // A number whose low byte is one, which is not cut down to it.
    wrong += check("4294967297 is %lld", converted(4294967297), 0)
    wrong += check("the largest Int is %lld", converted(9223372036854775807), 0)
    wrong += check("the smallest Int is %lld", converted(-9223372036854775807 - 1), 0)

    // Either value can be left out.
    only, _ := try_int_to_byte(65)
    wrong += check("only the byte is %lld", cast(Int)only, 65)
    _, is_only := try_int_to_byte(300)
    asked := 0
    if is_only ->
        asked = 1
    wrong += check("only whether there is one is %lld", asked, 0)

    // The values are a `Byte` and a `Bool`: they are used as ones, also to give a polymorphic
    // procedure its type.
    first, is_first := try_int_to_byte(107)
    found := -2
    if is_first and first == 'k' ->
        letters := [const]Byte { 111, 107 }
        found = mu.find_first_index_of(letters[:], first)
    wrong += check("the byte is found at %lld", found, 1)
    wrong += check("the byte alone gives the type: %lld", cast(Int)same(first), 107)
    asked_again := 0
    if same(is_first) ->
        asked_again = 1
    wrong += check("and so does the truth value: %lld", asked_again, 1)

    // A loop over the numbers that have a byte, and the first that does not.
    count := 0
    for number in 0..<1000 ->
        value, is_byte := try_int_to_byte(number)
        if not is_byte ->
            break
        if cast(Int)value == number ->
            count += 1
    wrong += check("numbers with a byte are %lld", count, 256)

    // A call whose values are not used.
    try_int_to_byte(5)
    return wrong
