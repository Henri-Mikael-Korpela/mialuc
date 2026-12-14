/// Numbers: the smallest and the largest of two, and a number held between two others, which work
/// on every target, as they only use the language itself, and functions of floating-point numbers
/// that are the ones of the C library, so they are for `x64-win32` only. A program for another
/// target can import the file for the others.
package mu

import foreign libc

/// Radians in a degree.
DEGREE :: 0.017453292519943295
/// Half of `PI`, a quarter of a turn in radians.
HALF_PI :: 1.57079632679489661923
/// Half a turn in radians.
PI :: 3.14159265358979323846
/// A whole turn in radians.
TAU :: 6.28318530717958647692

/// The functions of the C library have their names here with `c_` before them, so that the
/// procedures of this file can have the names that C has.
foreign libc ->
    c_atan :: proc #(link_name("atan")) (ratio: F64) F64 -> ...
    c_atan2 :: proc #(link_name("atan2")) (y: F64, x: F64) F64 -> ...
    c_cos :: proc #(link_name("cos")) (angle: F64) F64 -> ...
    c_exp :: proc #(link_name("exp")) (power: F64) F64 -> ...
    c_hypot :: proc #(link_name("_hypot")) (x: F64, y: F64) F64 -> ...
    c_sin :: proc #(link_name("sin")) (angle: F64) F64 -> ...
    c_sqrt :: proc #(link_name("sqrt")) (number: F64) F64 -> ...
    c_tan :: proc #(link_name("tan")) (angle: F64) F64 -> ...

/// Gives `number` without its sign. The smallest `Int` has no positive number of its own, and
/// comes back as it is.
abs :: proc { abs_f64, abs_int }

abs_f64 :: proc(number: F64) F64 ->
    // Zero is in this case too, so that -0.0 comes back as 0.0.
    if number <= 0.0 ->
        return 0.0 - number
    return number

abs_int :: proc(number: Int) Int ->
    if number < 0 ->
        return 0 - number
    return number

/// Gives the angle in radians, above -pi/2 and below pi/2, whose tangent is `ratio`. It is `atan` of
/// the C library, so it is for `x64-win32` only.
atan :: proc(ratio: F64) F64 ->
    return c_atan(ratio)

/// Gives the angle in radians, above -pi and not above pi, from the positive x axis to the point
/// (`x`, `y`). The signs of both say which quarter it is in. It is `atan2` of the C library, so it is
/// for `x64-win32` only.
atan2 :: proc(y: F64, x: F64) F64 ->
    return c_atan2(y, x)

/// Gives the smallest whole number that is not below `number`, which has to fit in an `Int`.
ceil_int :: proc(number: F64) Int ->
    whole := cast(Int)number
    if cast(F64)whole < number ->
        return whole + 1
    return whole

/// Gives `number`, or `lowest` when it is below it, or `highest` when it is above it. `lowest` is
/// not above `highest`.
clamp :: proc { clamp_f64, clamp_int }

clamp_f64 :: proc(number: F64, lowest: F64, highest: F64) F64 ->
    return min_f64(max_f64(number, lowest), highest)

clamp_int :: proc(number: Int, lowest: Int, highest: Int) Int ->
    return min_int(max_int(number, lowest), highest)

/// Gives the cosine of `angle`, which is in radians. It is `cos` of the C library, so it is for
/// `x64-win32` only.
cos :: proc(angle: F64) F64 ->
    return c_cos(angle)

/// Gives Euler's number raised to `power`. It is `exp` of the C library, so it is for `x64-win32`
/// only.
exp :: proc(power: F64) F64 ->
    return c_exp(power)

/// Gives the largest whole number that is not above `number`, which has to fit in an `Int`.
floor_int :: proc(number: F64) Int ->
    // The cast drops the fraction, which is upwards for a negative number.
    whole := cast(Int)number
    if cast(F64)whole > number ->
        return whole - 1
    return whole

/// Gives the square root of the sum of the squares of the arguments, without the squares
/// overflowing on the way. With two it is the length of the hypotenuse of the right triangle whose
/// other sides are `x` and `y`. It is `_hypot` of the C library, which is the name that `hypot` has
/// there, so it is for `x64-win32` only.
hypot :: proc { hypot2, hypot3 }

hypot2 :: proc(x: F64, y: F64) F64 ->
    return c_hypot(x, y)

hypot3 :: proc(x: F64, y: F64, z: F64) F64 ->
    return c_hypot(c_hypot(x, y), z)

/// Gives the number that is the part `amount` of the way from `from` to `to`: `from` for 0.0, `to`
/// for 1.0, and a number beyond them for an `amount` outside of those.
lerp :: proc(from: F64, to: F64, amount: F64) F64 ->
    return from + (to - from) * amount

/// Gives the larger of `a` and `b`.
max :: proc { max_f64, max_int }

max_f64 :: proc(a: F64, b: F64) F64 ->
    if a > b ->
        return a
    return b

max_int :: proc(a: Int, b: Int) Int ->
    if a > b ->
        return a
    return b

/// Gives the smaller of `a` and `b`.
min :: proc { min_f64, min_int }

min_f64 :: proc(a: F64, b: F64) F64 ->
    if a < b ->
        return a
    return b

min_int :: proc(a: Int, b: Int) Int ->
    if a < b ->
        return a
    return b

/// Gives the whole number that is nearest to `number`, and the upper one of two that are as near,
/// as `Math.round` of JavaScript does. `number` has to fit in an `Int`.
round_int :: proc(number: F64) Int ->
    whole := floor_int(number)
    // Not `floor_int(number + 0.5)`, where the sum rounds up to 1.0 for the largest number below 0.5.
    if number - cast(F64)whole >= 0.5 ->
        return whole + 1
    return whole

/// Gives the sine of `angle`, which is in radians. It is `sin` of the C library, so it is for
/// `x64-win32` only.
sin :: proc(angle: F64) F64 ->
    return c_sin(angle)

/// Gives 0.0 for a `number` at `low` or below, 1.0 at `high` or above, and between them a smooth
/// step from the one to the other, which is flat at both ends. `low` is below `high`.
smoothstep :: proc(low: F64, high: F64, number: F64) F64 ->
    t := clamp_f64((number - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)

/// Gives the square root of `number`, and a number that is not one for a negative `number`. It is
/// `sqrt` of the C library, so it is for `x64-win32` only.
sqrt :: proc(number: F64) F64 ->
    return c_sqrt(number)

/// Gives the tangent of `angle`, which is in radians. It is `tan` of the C library, so it is for
/// `x64-win32` only.
tan :: proc(angle: F64) F64 ->
    return c_tan(angle)

/// Gives the angle from -pi to pi that points the same way as `angle`, which is in radians. It
/// calls functions of the C library, so it is for `x64-win32` only.
wrap_angle :: proc(angle: F64) F64 ->
    return atan2(sin(angle), cos(angle))
