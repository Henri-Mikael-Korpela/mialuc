// A vector times and divided by a number: integers and floats of every kind, `*=` and `/=`.

package vector_scaling

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

check :: proc(name: C_Str, v: Vec3, x: F64, y: F64, z: F64) Int ->
    puts(name)
    if v.x == x and v.y == y and v.z == z ->
        return 0
    puts("  wrong")
    return 1

double :: proc(n: Int) Int ->
    return n * 2

widen :: proc(v: Vec2) Vec3 ->
    return Vec3 { v.x, v.y, 0 }

narrow :: proc(v: Vec4) Vec3 ->
    return Vec3 { v.x, v.y, v.w }

main :: proc() Int ->
    failures := 0
    v := Vec3 { 1.0, -2.0, 4.0 }
    n := 3
    f := 0.5
    small : F32 = 1.5
    byte_sized : U8 = 4
    signed : I32 = -1
    large : U64 = 5

    failures += check("v * 2", v * 2, 2.0, -4.0, 8.0)
    failures += check("2 * v", 2 * v, 2.0, -4.0, 8.0)
    failures += check("v * 0.5", v * 0.5, 0.5, -1.0, 2.0)
    failures += check("0.5 * v", 0.5 * v, 0.5, -1.0, 2.0)
    failures += check("v * n", v * n, 3.0, -6.0, 12.0)
    failures += check("n * v", n * v, 3.0, -6.0, 12.0)
    failures += check("v * f", v * f, 0.5, -1.0, 2.0)
    failures += check("f * v", f * v, 0.5, -1.0, 2.0)
    failures += check("v * small", v * small, 1.5, -3.0, 6.0)
    failures += check("byte_sized * v", byte_sized * v, 4.0, -8.0, 16.0)
    failures += check("v * signed", v * signed, -1.0, 2.0, -4.0)
    failures += check("v * large", v * large, 5.0, -10.0, 20.0)
    failures += check("large * v", large * v, 5.0, -10.0, 20.0)
    failures += check("v * double(n)", v * double(n), 6.0, -12.0, 24.0)
    failures += check("(v + v) * 2", (v + v) * 2, 4.0, -8.0, 16.0)
    failures += check("Vec2", widen(2 * Vec2 { 1, 2 }), 2.0, 4.0, 0.0)
    failures += check("Vec4", narrow(Vec4 { 1, 2, 3, 4 } * n), 3.0, 6.0, 12.0)
    assigned := v
    assigned *= 2
    failures += check("*= int", assigned, 2.0, -4.0, 8.0)
    assigned *= f
    failures += check("*= float", assigned, 1.0, -2.0, 4.0)
    assigned *= large
    failures += check("*= U64", assigned, 5.0, -10.0, 20.0)
    path := [1]Vec3 { v }
    path[0] *= n
    failures += check("element *=", path[0], 3.0, -6.0, 12.0)
    failures += check("v / 2", v / 2, 0.5, -1.0, 2.0)
    failures += check("v / 0.5", v / 0.5, 2.0, -4.0, 8.0)
    failures += check("v / n", v / n, 0.3333333333333333, -0.6666666666666666, 1.3333333333333333)
    failures += check("v / f", v / f, 2.0, -4.0, 8.0)
    failures += check("v / small", v / small, 0.6666666666666666, -1.3333333333333333, 2.6666666666666665)
    failures += check("v / byte_sized", v / byte_sized, 0.25, -0.5, 1.0)
    failures += check("v / signed", v / signed, -1.0, 2.0, -4.0)
    failures += check("v / large", v / large, 0.2, -0.4, 0.8)
    failures += check("v / double(n)", v / double(n), 0.16666666666666666, -0.3333333333333333, 0.6666666666666666)
    failures += check("(v + v) / 2", (v + v) / 2, 1.0, -2.0, 4.0)
    quotient := v
    quotient /= n
    failures += check("/= int", quotient, 0.3333333333333333, -0.6666666666666666, 1.3333333333333333)
    quotient /= f
    quotient /= large
    failures += check("/= float, U64", quotient, 0.13333333333333333, -0.26666666666666666, 0.5333333333333333)
    path[0] /= n
    failures += check("element /=", path[0], 1.0, -2.0, 4.0)

    return failures
