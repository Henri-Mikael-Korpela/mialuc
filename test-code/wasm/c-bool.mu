// C_Bool: the `bool` of C. It is a type of its own, so a `Bool` is made one with a cast, and the
// other way round, and an untyped `true` or `false` is one where one is wanted. It is a truth value
// for a condition, `not`, `and` and `or`. In an array it takes one byte, as in C, so JavaScript
// reads and writes an array of them as a `Uint8Array`, and a function of JavaScript gives one as a
// boolean.

package c_bool

import foreign js "functions"

foreign js ->
    fill_alternating :: proc(target: ^C_Bool, count: Int) -> ...
    is_even :: proc(number: Int) C_Bool -> ...

ENABLED : C_Bool : true
DISABLED : C_Bool : false

/// A parameter and a result of a procedure of the program are a `C_Bool` too.
flipped :: proc(flag: C_Bool) C_Bool ->
    return cast(C_Bool)(not flag)

/// An untyped truth value and constants are a `C_Bool` where one is wanted, and compared with one.
constants :: proc() Int ->
    flag : C_Bool = true
    other := DISABLED
    total := 0
    if flag == ENABLED ->
        total += 1
    if flag not= other ->
        total += 10
    if other == false ->
        total += 100
    return total

/// A `C_Bool` is a truth value for a condition, `not`, `and` and `or`.
conditions :: proc() Int ->
    flag : C_Bool = true
    other : C_Bool = false
    total := 0
    if flag ->
        total += 1
    if not other ->
        total += 10
    if flag and not other ->
        total += 100
    if other or flag ->
        total += 1000
    return total

/// A cast makes a `Bool` of it and the other way round, and an `Int` of either.
casts :: proc() Int ->
    flag : C_Bool = true
    truth := cast(Bool)flag
    back := cast(C_Bool)truth
    total := cast(Int)flag + cast(Int)back
    if truth ->
        total += 10
    return total + cast(Int)flipped(flag)

/// JavaScript writes the bytes 1, 0, 1, 0 into the array, and the program counts the true ones.
count_alternating :: proc() Int ->
    flags := [4]C_Bool { false, false, false, false }
    fill_alternating(@flags[0], length_of(flags))
    count := 0
    for flag in flags ->
        if flag ->
            count += 1
    return count

/// Writing one element through a pointer leaves the ones next to it.
neighbours :: proc() Int ->
    flags := [3]C_Bool { true, false, true }
    pointer := @flags[1]
    pointer^ = true
    total := 0
    for flag in flags ->
        if flag ->
            total += 1
    return total

/// A dynamic array and an array slice have elements of a byte as well.
dynamic_flags :: proc() Int ->
    flags := [dynamic]C_Bool
    append(@flags, true, false, true)
    count := 0
    for flag in flags ->
        if flag ->
            count += 1
    return count + length_of(flags[1:])

/// A function of JavaScript that returns a boolean gives a `C_Bool`.
evens :: proc() Int ->
    count := 0
    for number in 0..<10 ->
        if is_even(number) ->
            count += 1
    return count
