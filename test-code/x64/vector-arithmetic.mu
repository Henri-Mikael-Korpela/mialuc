// Vector arithmetic: the operators of two vectors, component by component, and their compound
// assignments, to variables, fields, elements and through pointers.

package vector_arithmetic

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

check :: proc(name: C_Str, v: Vec4, x: F64, y: F64, z: F64, w: F64) Int ->
    puts(name)
    if v.x == x and v.y == y and v.z == z and v.w == w ->
        return 0
    puts("  wrong")
    return 1

Body :: struct ->
    place: Vec2
    speed: Vec2

widen :: proc(v: Vec2) Vec4 ->
    return Vec4 { v.x, v.y, 0, 0 }

widen3 :: proc(v: Vec3) Vec4 ->
    return Vec4 { v.x, v.y, v.z, 0 }

first :: proc(a: $T, b: T) T ->
    return a

main :: proc() Int ->
    failures := 0
    a := Vec4 { 8, 12, 20, 36 }
    b := Vec4 { 2, 3, 4, 6 }
    p := Vec2 { 8, 12 }
    q := Vec2 { 2, 3 }
    r := Vec3 { 8, 12, 20 }
    s := Vec3 { 2, 3, 4 }
    body := Body { place = p, speed = q }
    path := [2]Vec2 { p, q }
    i := 1

    // Addition.
    failures += check("a + b", a + b, 10.0, 15.0, 24.0, 42.0)
    failures += check("p + q", widen(p + q), 10.0, 15.0, 0.0, 0.0)
    failures += check("r + s", widen3(r + s), 10.0, 15.0, 24.0, 0.0)
    failures += check("a + b + b", a + b + b, 12.0, 18.0, 28.0, 48.0)
    failures += check("generic argument", first(a + b, a), 10.0, 15.0, 24.0, 42.0)
    sum := a + b
    sum += b
    failures += check("sum += b", sum, 12.0, 18.0, 28.0, 48.0)
    body.place += body.speed
    failures += check("field +=", widen(body.place), 10.0, 15.0, 0.0, 0.0)
    path[i] += path[0]
    failures += check("element +=", widen(path[1]), 10.0, 15.0, 0.0, 0.0)
    pointer := @sum
    pointer^ += sum
    failures += check("through a pointer", sum, 24.0, 36.0, 56.0, 96.0)

    // Subtraction.
    failures += check("a - b", a - b, 6.0, 9.0, 16.0, 30.0)
    failures += check("p - q", widen(p - q), 6.0, 9.0, 0.0, 0.0)
    failures += check("r - s", widen3(r - s), 6.0, 9.0, 16.0, 0.0)
    failures += check("twice", a - b - b, 4.0, 6.0, 12.0, 24.0)
    sr := a
    sr -= b
    failures += check("-=", sr, 6.0, 9.0, 16.0, 30.0)
    sr_path := [2]Vec2 { p, q }
    sr_path[i] -= sr_path[0]
    failures += check("element -=", widen(sr_path[1]), -6.0, -9.0, 0.0, 0.0)

    // Multiplication.
    failures += check("a * b", a * b, 16.0, 36.0, 80.0, 216.0)
    failures += check("p * q", widen(p * q), 16.0, 36.0, 0.0, 0.0)
    failures += check("r * s", widen3(r * s), 16.0, 36.0, 80.0, 0.0)
    failures += check("twice", a * b * b, 32.0, 108.0, 320.0, 1296.0)
    mr := a
    mr *= b
    failures += check("*=", mr, 16.0, 36.0, 80.0, 216.0)
    mr_path := [2]Vec2 { p, q }
    mr_path[i] *= mr_path[0]
    failures += check("element *=", widen(mr_path[1]), 16.0, 36.0, 0.0, 0.0)

    // Division.
    failures += check("a / b", a / b, 4.0, 4.0, 5.0, 6.0)
    failures += check("p / q", widen(p / q), 4.0, 4.0, 0.0, 0.0)
    failures += check("r / s", widen3(r / s), 4.0, 4.0, 5.0, 0.0)
    failures += check("twice", a / b / b, 2.0, 1.3333333333333333, 1.25, 1.0)
    dr := a
    dr /= b
    failures += check("/=", dr, 4.0, 4.0, 5.0, 6.0)
    dr_path := [2]Vec2 { p, q }
    dr_path[i] /= dr_path[0]
    failures += check("element /=", widen(dr_path[1]), 0.25, 0.25, 0.0, 0.0)

    return failures
