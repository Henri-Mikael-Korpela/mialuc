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
