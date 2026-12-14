// The procedures of `mu:math` that only use the language itself, so they work for WebAssembly too.
// The ones that are of the C library are checked in test-code/x64/math.mu.

package math_numbers

import "mu:math"

smallest :: proc(a: F64, b: F64) F64 ->
    return mu.min(a, b)

largest :: proc(a: F64, b: F64) F64 ->
    return mu.max(a, b)

held :: proc(number: F64) F64 ->
    return mu.clamp(number, 0.0, 1.0)

held_int :: proc(number: Int) Int ->
    return mu.clamp(number, 0, 10)

magnitude :: proc(number: F64) F64 ->
    return mu.abs(number)

magnitude_int :: proc(number: Int) Int ->
    return mu.abs(number)

floored :: proc(number: F64) Int ->
    return mu.floor_int(number)

ceiled :: proc(number: F64) Int ->
    return mu.ceil_int(number)

rounded :: proc(number: F64) Int ->
    return mu.round_int(number)

between :: proc(amount: F64) F64 ->
    return mu.lerp(2.0, 6.0, amount)

eased :: proc(number: F64) F64 ->
    return mu.smoothstep(1.0, 3.0, number)

turn :: proc(degrees: F64) F64 ->
    return degrees * mu.DEGREE

constants_agree :: proc() Bool ->
    return mu.TAU == 2.0 * mu.PI and mu.PI == 2.0 * mu.HALF_PI
