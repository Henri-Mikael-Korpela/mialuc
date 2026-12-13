/// The vector types of the language, `Vec2`, `Vec3` and `Vec4`, are built in, like the types of the
/// hidden context. A program does not import this file or call what is in it: the compiler adds it
/// to a program that names a vector type, and turns what the program does with vectors into calls
/// of these procedures where the targets do not do it themselves.
///
/// The procedures are contextless, so that a procedure that has no context can use vectors.
package mu

/// The component of `v` at `index`, which traps when the vector has none there.
vec2_get :: proc #(contextless) (v: Vec2, index: Int) F64 ->
    components := [2]F64 { v.x, v.y }
    return components[index]

vec3_get :: proc #(contextless) (v: Vec3, index: Int) F64 ->
    components := [3]F64 { v.x, v.y, v.z }
    return components[index]

vec4_get :: proc #(contextless) (v: Vec4, index: Int) F64 ->
    components := [4]F64 { v.x, v.y, v.z, v.w }
    return components[index]

/// Sets the component of `v` at `index` to `value`, which traps when the vector has none there.
vec2_set :: proc #(contextless) (v: ^Vec2, index: Int, value: F64) ->
    components := [2]F64 { v.x, v.y }
    components[index] = value
    v.x = components[0]
    v.y = components[1]

vec3_set :: proc #(contextless) (v: ^Vec3, index: Int, value: F64) ->
    components := [3]F64 { v.x, v.y, v.z }
    components[index] = value
    v.x = components[0]
    v.y = components[1]
    v.z = components[2]

vec4_set :: proc #(contextless) (v: ^Vec4, index: Int, value: F64) ->
    components := [4]F64 { v.x, v.y, v.z, v.w }
    components[index] = value
    v.x = components[0]
    v.y = components[1]
    v.z = components[2]
    v.w = components[3]

/// `a + b`, component by component.
vec2_add :: proc #(contextless) (a: Vec2, b: Vec2) Vec2 ->
    return Vec2 { a.x + b.x, a.y + b.y }

vec3_add :: proc #(contextless) (a: Vec3, b: Vec3) Vec3 ->
    return Vec3 { a.x + b.x, a.y + b.y, a.z + b.z }

vec4_add :: proc #(contextless) (a: Vec4, b: Vec4) Vec4 ->
    return Vec4 { a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w }

/// `a += b`.
vec2_add_assign :: proc #(contextless) (a: ^Vec2, b: Vec2) ->
    a.x += b.x
    a.y += b.y

vec3_add_assign :: proc #(contextless) (a: ^Vec3, b: Vec3) ->
    a.x += b.x
    a.y += b.y
    a.z += b.z

vec4_add_assign :: proc #(contextless) (a: ^Vec4, b: Vec4) ->
    a.x += b.x
    a.y += b.y
    a.z += b.z
    a.w += b.w

/// `a - b`, component by component.
vec2_subtract :: proc #(contextless) (a: Vec2, b: Vec2) Vec2 ->
    return Vec2 { a.x - b.x, a.y - b.y }

vec3_subtract :: proc #(contextless) (a: Vec3, b: Vec3) Vec3 ->
    return Vec3 { a.x - b.x, a.y - b.y, a.z - b.z }

vec4_subtract :: proc #(contextless) (a: Vec4, b: Vec4) Vec4 ->
    return Vec4 { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w }

/// `a -= b`.
vec2_subtract_assign :: proc #(contextless) (a: ^Vec2, b: Vec2) ->
    a.x -= b.x
    a.y -= b.y

vec3_subtract_assign :: proc #(contextless) (a: ^Vec3, b: Vec3) ->
    a.x -= b.x
    a.y -= b.y
    a.z -= b.z

vec4_subtract_assign :: proc #(contextless) (a: ^Vec4, b: Vec4) ->
    a.x -= b.x
    a.y -= b.y
    a.z -= b.z
    a.w -= b.w

/// `a * b`, component by component.
vec2_multiply :: proc #(contextless) (a: Vec2, b: Vec2) Vec2 ->
    return Vec2 { a.x * b.x, a.y * b.y }

vec3_multiply :: proc #(contextless) (a: Vec3, b: Vec3) Vec3 ->
    return Vec3 { a.x * b.x, a.y * b.y, a.z * b.z }

vec4_multiply :: proc #(contextless) (a: Vec4, b: Vec4) Vec4 ->
    return Vec4 { a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w }

/// `a *= b`.
vec2_multiply_assign :: proc #(contextless) (a: ^Vec2, b: Vec2) ->
    a.x *= b.x
    a.y *= b.y

vec3_multiply_assign :: proc #(contextless) (a: ^Vec3, b: Vec3) ->
    a.x *= b.x
    a.y *= b.y
    a.z *= b.z

vec4_multiply_assign :: proc #(contextless) (a: ^Vec4, b: Vec4) ->
    a.x *= b.x
    a.y *= b.y
    a.z *= b.z
    a.w *= b.w

/// `a / b`, component by component.
vec2_divide :: proc #(contextless) (a: Vec2, b: Vec2) Vec2 ->
    return Vec2 { a.x / b.x, a.y / b.y }

vec3_divide :: proc #(contextless) (a: Vec3, b: Vec3) Vec3 ->
    return Vec3 { a.x / b.x, a.y / b.y, a.z / b.z }

vec4_divide :: proc #(contextless) (a: Vec4, b: Vec4) Vec4 ->
    return Vec4 { a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w }

/// `a /= b`.
vec2_divide_assign :: proc #(contextless) (a: ^Vec2, b: Vec2) ->
    a.x /= b.x
    a.y /= b.y

vec3_divide_assign :: proc #(contextless) (a: ^Vec3, b: Vec3) ->
    a.x /= b.x
    a.y /= b.y
    a.z /= b.z

vec4_divide_assign :: proc #(contextless) (a: ^Vec4, b: Vec4) ->
    a.x /= b.x
    a.y /= b.y
    a.z /= b.z
    a.w /= b.w

/// `v * factor`, where `factor` is an integer or a float, which each component is multiplied by.
vec2_scale :: proc #(contextless) (v: Vec2, factor: $T) Vec2 ->
    f := cast(F64)factor
    return Vec2 { v.x * f, v.y * f }

vec3_scale :: proc #(contextless) (v: Vec3, factor: $T) Vec3 ->
    f := cast(F64)factor
    return Vec3 { v.x * f, v.y * f, v.z * f }

vec4_scale :: proc #(contextless) (v: Vec4, factor: $T) Vec4 ->
    f := cast(F64)factor
    return Vec4 { v.x * f, v.y * f, v.z * f, v.w * f }

/// `factor * v`.
vec2_scaled :: proc #(contextless) (factor: $T, v: Vec2) Vec2 ->
    f := cast(F64)factor
    return Vec2 { f * v.x, f * v.y }

vec3_scaled :: proc #(contextless) (factor: $T, v: Vec3) Vec3 ->
    f := cast(F64)factor
    return Vec3 { f * v.x, f * v.y, f * v.z }

vec4_scaled :: proc #(contextless) (factor: $T, v: Vec4) Vec4 ->
    f := cast(F64)factor
    return Vec4 { f * v.x, f * v.y, f * v.z, f * v.w }

/// `v *= factor`.
vec2_scale_assign :: proc #(contextless) (v: ^Vec2, factor: $T) ->
    f := cast(F64)factor
    v.x *= f
    v.y *= f

vec3_scale_assign :: proc #(contextless) (v: ^Vec3, factor: $T) ->
    f := cast(F64)factor
    v.x *= f
    v.y *= f
    v.z *= f

vec4_scale_assign :: proc #(contextless) (v: ^Vec4, factor: $T) ->
    f := cast(F64)factor
    v.x *= f
    v.y *= f
    v.z *= f
    v.w *= f

/// The nearest float to `number`. A `U64` is not cast to a float, so it is made of its halves, which
/// an `Int` holds.
u64_to_f64 :: proc #(contextless) (number: U64) F64 ->
    one : U64 = 1
    half := cast(Int)(number >> 1)
    last := cast(Int)(number & one)
    return cast(F64)half * 2.0 + cast(F64)last

/// The same three for a factor that is a `U64`.
vec2_scale_u64 :: proc #(contextless) (v: Vec2, factor: U64) Vec2 ->
    return vec2_scale(v, u64_to_f64(factor))

vec2_scaled_u64 :: proc #(contextless) (factor: U64, v: Vec2) Vec2 ->
    return vec2_scale(v, u64_to_f64(factor))

vec2_scale_assign_u64 :: proc #(contextless) (v: ^Vec2, factor: U64) ->
    vec2_scale_assign(v, u64_to_f64(factor))

vec3_scale_u64 :: proc #(contextless) (v: Vec3, factor: U64) Vec3 ->
    return vec3_scale(v, u64_to_f64(factor))

vec3_scaled_u64 :: proc #(contextless) (factor: U64, v: Vec3) Vec3 ->
    return vec3_scale(v, u64_to_f64(factor))

vec3_scale_assign_u64 :: proc #(contextless) (v: ^Vec3, factor: U64) ->
    vec3_scale_assign(v, u64_to_f64(factor))

vec4_scale_u64 :: proc #(contextless) (v: Vec4, factor: U64) Vec4 ->
    return vec4_scale(v, u64_to_f64(factor))

vec4_scaled_u64 :: proc #(contextless) (factor: U64, v: Vec4) Vec4 ->
    return vec4_scale(v, u64_to_f64(factor))

vec4_scale_assign_u64 :: proc #(contextless) (v: ^Vec4, factor: U64) ->
    vec4_scale_assign(v, u64_to_f64(factor))

/// `v / divisor`, where `divisor` is an integer or a float, which each component is divided by.
vec2_shrink :: proc #(contextless) (v: Vec2, divisor: $T) Vec2 ->
    d := cast(F64)divisor
    return Vec2 { v.x / d, v.y / d }

vec3_shrink :: proc #(contextless) (v: Vec3, divisor: $T) Vec3 ->
    d := cast(F64)divisor
    return Vec3 { v.x / d, v.y / d, v.z / d }

vec4_shrink :: proc #(contextless) (v: Vec4, divisor: $T) Vec4 ->
    d := cast(F64)divisor
    return Vec4 { v.x / d, v.y / d, v.z / d, v.w / d }

/// `v /= divisor`.
vec2_shrink_assign :: proc #(contextless) (v: ^Vec2, divisor: $T) ->
    d := cast(F64)divisor
    v.x /= d
    v.y /= d

vec3_shrink_assign :: proc #(contextless) (v: ^Vec3, divisor: $T) ->
    d := cast(F64)divisor
    v.x /= d
    v.y /= d
    v.z /= d

vec4_shrink_assign :: proc #(contextless) (v: ^Vec4, divisor: $T) ->
    d := cast(F64)divisor
    v.x /= d
    v.y /= d
    v.z /= d
    v.w /= d

/// The same two for a divisor that is a `U64`.
vec2_shrink_u64 :: proc #(contextless) (v: Vec2, divisor: U64) Vec2 ->
    return vec2_shrink(v, u64_to_f64(divisor))

vec2_shrink_assign_u64 :: proc #(contextless) (v: ^Vec2, divisor: U64) ->
    vec2_shrink_assign(v, u64_to_f64(divisor))

vec3_shrink_u64 :: proc #(contextless) (v: Vec3, divisor: U64) Vec3 ->
    return vec3_shrink(v, u64_to_f64(divisor))

vec3_shrink_assign_u64 :: proc #(contextless) (v: ^Vec3, divisor: U64) ->
    vec3_shrink_assign(v, u64_to_f64(divisor))

vec4_shrink_u64 :: proc #(contextless) (v: Vec4, divisor: U64) Vec4 ->
    return vec4_shrink(v, u64_to_f64(divisor))

vec4_shrink_assign_u64 :: proc #(contextless) (v: ^Vec4, divisor: U64) ->
    vec4_shrink_assign(v, u64_to_f64(divisor))
