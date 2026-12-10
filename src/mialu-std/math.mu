/// Numbers: the smallest and the largest of two, and a number held between two others, which work
/// on every target, as they only use the language itself, and functions of floating-point numbers,
/// which are the ones of the C library, so they are for `x64-win32` only. A program for another
/// target can import the file for the others.
package mu

import foreign libc

/// The functions of the C library have their names here with `c_` before them, so that the
/// procedures of this file can have the names that C has.
foreign libc ->
    c_cos :: proc #(link_name("cos")) (angle: F64) F64 -> ...
    c_sin :: proc #(link_name("sin")) (angle: F64) F64 -> ...

/// Gives `number`, or `lowest` when it is below it, or `highest` when it is above it. `lowest` is
/// not above `highest`.
clamp :: proc(number: Int, lowest: Int, highest: Int) Int ->
    return min(max(number, lowest), highest)

/// Gives the cosine of `angle`, which is in radians. It is `cos` of the C library, so it is for
/// `x64-win32` only.
cos :: proc(angle: F64) F64 ->
    return c_cos(angle)

/// Gives the larger of `a` and `b`.
max :: proc(a: Int, b: Int) Int ->
    if a > b ->
        return a
    return b

/// Gives the smaller of `a` and `b`.
min :: proc(a: Int, b: Int) Int ->
    if a < b ->
        return a
    return b

/// Gives the sine of `angle`, which is in radians. It is `sin` of the C library, so it is for
/// `x64-win32` only.
sin :: proc(angle: F64) F64 ->
    return c_sin(angle)
