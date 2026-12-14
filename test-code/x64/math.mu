// The functions of floating-point numbers of `mu:math`, which are the ones of the C library: each
// is checked against values that are known, to six decimals. The exit code is the number of wrong
// results, 0.

package math_functions

import "mu:math"
import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, name: C_Str, value: F64) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

check :: proc(wrong: ^Int, name: C_Str, value: F64, expected: F64) ->
    difference := value - expected
    if difference < -0.000001 or difference > 0.000001 ->
        printf("%s gave %f\n", name, value)
        wrong^ += 1

main :: proc() Int ->
    wrong := 0
    check(@wrong, "sin", mu.sin(0.0), 0.0)
    check(@wrong, "sin", mu.sin(1.5707963267948966), 1.0)
    check(@wrong, "sin", mu.sin(-0.5235987755982988), -0.5)
    check(@wrong, "cos", mu.cos(0.0), 1.0)
    check(@wrong, "cos", mu.cos(3.141592653589793), -1.0)
    check(@wrong, "cos", mu.cos(1.0471975511965976), 0.5)
    check(@wrong, "atan2", mu.atan2(0.0, 1.0), 0.0)
    check(@wrong, "atan2", mu.atan2(1.0, 1.0), 0.7853981633974483)
    check(@wrong, "atan2", mu.atan2(1.0, -1.0), 2.356194490192345)
    check(@wrong, "atan2", mu.atan2(-1.0, 0.0), -1.5707963267948966)
    check(@wrong, "sqrt", mu.sqrt(0.0), 0.0)
    check(@wrong, "sqrt", mu.sqrt(16.0), 4.0)
    check(@wrong, "sqrt", mu.sqrt(2.0), 1.4142135623730951)
    check(@wrong, "exp", mu.exp(0.0), 1.0)
    check(@wrong, "exp", mu.exp(1.0), 2.718281828459045)
    check(@wrong, "exp", mu.exp(-1.0), 0.36787944117144233)
    check(@wrong, "atan", mu.atan(0.0), 0.0)
    check(@wrong, "atan", mu.atan(1.0), 0.7853981633974483)
    check(@wrong, "atan", mu.atan(-1.0), -0.7853981633974483)
    check(@wrong, "tan", mu.tan(0.0), 0.0)
    check(@wrong, "tan", mu.tan(0.7853981633974483), 1.0)
    check(@wrong, "tan", mu.tan(-0.7853981633974483), -1.0)
    check(@wrong, "hypot", mu.hypot(3.0, 4.0), 5.0)
    check(@wrong, "hypot", mu.hypot(-5.0, 12.0), 13.0)
    check(@wrong, "hypot", mu.hypot(0.0, 0.0), 0.0)
    check(@wrong, "hypot", mu.hypot(2.0, 3.0, 6.0), 7.0)
    check(@wrong, "hypot", mu.hypot(-2.0, -3.0, -6.0), 7.0)
    check(@wrong, "hypot", mu.hypot(0.0, 0.0, 0.0), 0.0)
    // The squares of these are above the largest F64, but the length is not.
    huge := mu.exp(460.0)
    check(@wrong, "hypot", mu.hypot(3.0 * huge, 4.0 * huge) / huge, 5.0)
    check(@wrong, "min", mu.min(1.5, -2.5), -2.5)
    check(@wrong, "max", mu.max(1.5, -2.5), 1.5)
    check(@wrong, "clamp", mu.clamp(2.5, 0.0, 1.0), 1.0)
    check(@wrong, "clamp", mu.clamp(-2.5, 0.0, 1.0), 0.0)
    check(@wrong, "clamp", mu.clamp(0.5, 0.0, 1.0), 0.5)
    check(@wrong, "min", cast(F64)mu.min(3, 4), 3.0)
    check(@wrong, "max", cast(F64)mu.max(3, 4), 4.0)
    check(@wrong, "clamp", cast(F64)mu.clamp(50, 0, 10), 10.0)
    check(@wrong, "abs", mu.abs(-2.5), 2.5)
    check(@wrong, "abs", mu.abs(2.5), 2.5)
    check(@wrong, "abs", cast(F64)mu.abs(-7), 7.0)
    check(@wrong, "abs", cast(F64)mu.abs(7), 7.0)
    check(@wrong, "floor_int", cast(F64)mu.floor_int(2.5), 2.0)
    check(@wrong, "floor_int", cast(F64)mu.floor_int(-2.5), -3.0)
    check(@wrong, "floor_int", cast(F64)mu.floor_int(-3.0), -3.0)
    check(@wrong, "ceil_int", cast(F64)mu.ceil_int(2.5), 3.0)
    check(@wrong, "ceil_int", cast(F64)mu.ceil_int(-2.5), -2.0)
    check(@wrong, "ceil_int", cast(F64)mu.ceil_int(3.0), 3.0)
    check(@wrong, "round_int", cast(F64)mu.round_int(2.5), 3.0)
    check(@wrong, "round_int", cast(F64)mu.round_int(-2.5), -2.0)
    check(@wrong, "round_int", cast(F64)mu.round_int(-2.6), -3.0)
    check(@wrong, "round_int", cast(F64)mu.round_int(0.49999999999999994), 0.0)
    check(@wrong, "hypot", mu.hypot(2.0 * huge, 3.0 * huge, 6.0 * huge) / huge, 7.0)
    check(@wrong, "lerp", mu.lerp(2.0, 6.0, 0.25), 3.0)
    check(@wrong, "lerp", mu.lerp(2.0, 6.0, 1.5), 8.0)
    check(@wrong, "smoothstep", mu.smoothstep(1.0, 3.0, 0.0), 0.0)
    check(@wrong, "smoothstep", mu.smoothstep(1.0, 3.0, 1.5), 0.15625)
    check(@wrong, "smoothstep", mu.smoothstep(1.0, 3.0, 2.0), 0.5)
    check(@wrong, "smoothstep", mu.smoothstep(1.0, 3.0, 4.0), 1.0)
    check(@wrong, "wrap_angle", mu.wrap_angle(0.5), 0.5)
    check(@wrong, "wrap_angle", mu.wrap_angle(4.71238898038469), -1.5707963267948966)
    check(@wrong, "wrap_angle", mu.wrap_angle(-4.71238898038469), 1.5707963267948966)
    check(@wrong, "wrap_angle", mu.wrap_angle(13.066370614359172), 0.5)
    check(@wrong, "PI", mu.cos(mu.PI), -1.0)
    check(@wrong, "TAU", mu.TAU - 2.0 * mu.PI, 0.0)
    check(@wrong, "HALF_PI", mu.sin(mu.HALF_PI), 1.0)
    check(@wrong, "DEGREE", 180.0 * mu.DEGREE - mu.PI, 0.0)
    if wrong == 0 ->
        puts("math: every result is right")
    return wrong
