// Vectors: the built-in types `Vec2`, `Vec3` and `Vec4`, their literals, the subscripts that reach
// their components, with indexes that are known when the program is compiled and when it runs, and
// vectors as values: copies, parameters, results, fields and elements. The exit code of the
// program is the number of wrong results, 0.

package vectors

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

check :: proc(name: C_Str, value: F64, expected: F64) Int ->
    puts(name)
    if value == expected ->
        return 0
    puts("  wrong")
    return 1

Particle :: struct ->
    place: Vec3
    speed: Vec3

sum_of_components :: proc(v: Vec3) F64 ->
    total := 0.0
    for i in 0..<3 ->
        total += v[i]
    return total

counted :: proc(n: Int) Vec4 ->
    result := Vec4 {}
    for i in 0..<4 ->
        result[i] = cast(F64)(n + i)
    return result

main :: proc() Int ->
    failures := 0

    a := Vec2 { 4, 8 }
    failures += check("a[0]", a[0], 4.0)
    failures += check("a[1]", a[1], 8.0)

    b := Vec3 { 1.5, -2, 3 + 4 }
    failures += check("b[0]", b[0], 1.5)
    failures += check("b[1]", b[1], -2.0)
    failures += check("b[2]", b[2], 7.0)

    zero := Vec4 {}
    failures += check("zero[3]", zero[3], 0.0)

    speed := 2.5
    c := Vec2 { speed, speed * 2.0 }
    failures += check("c[1]", c[1], 5.0)

    // Assigning a component, at a known index and at one that a variable holds.
    a[0] = 10.0
    a[1] += 1.0
    failures += check("a[0] after assignment", a[0], 10.0)
    failures += check("a[1] after +=", a[1], 9.0)
    i := 1
    a[i] = 20.0
    failures += check("a[i] after assignment", a[i], 20.0)
    failures += check("a[0] kept", a[0], 10.0)
    failures += check("sum_of_components(b)", sum_of_components(b), 6.5)
    made := counted(5)
    failures += check("result of a call", made[2], 7.0)

    // A vector is a value, so a copy is separate.
    d := a
    d[0] = 99.0
    failures += check("copy is separate", a[0], 10.0)
    failures += check("the copy", d[0], 99.0)

    particle := Particle { place = Vec3 { 1, 2, 3 }, speed = b }
    particle.place[i] = 40.0
    failures += check("field of a struct", particle.place[1], 40.0)
    failures += check("other field", particle.speed[2], 7.0)

    path := [2]Vec2 { Vec2 { 1, 2 }, Vec2 { 3, 4 } }
    path[i][i] = 44.0
    failures += check("element of an array", path[1][1], 44.0)
    failures += check("other element", path[0][i], 2.0)
    failures += check("a.x", a.x, 10.0)
    failures += check("a.y", a.y, 20.0)
    failures += check("b.z", b.z, 7.0)
    failures += check("particle.place.y", particle.place.y, 40.0)
    // Each component is also a field, which is assigned like one, also through a pointer.
    q := Vec4 { 1, 2, 3, 4 }
    q.w += 1.0
    pointer := @q
    pointer.x = 9.0
    failures += check("q[3]", q[3], 5.0)
    failures += check("q[0]", q[0], 9.0)
    failures += check("q.z", q.z, 3.0)

    return failures
