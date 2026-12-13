/// The vector types of the language, `Vec2`, `Vec3` and `Vec4`, are built in, like the types of the
/// hidden context. A program does not import this file or call what is in it: the compiler adds it
/// to a program that names a vector type, and turns what the program does with vectors into calls
/// of these procedures where the targets do not do it themselves.
///
/// The procedures are contextless, so that a procedure that has no context can use vectors.
package mu

/// The component of `v` at `index`, which traps when the vector has none there.
vec2_get :: proc #(contextless) (v: Vec2, index: Int) F64 ->
    components := [2]F64 { v[0], v[1] }
    return components[index]

vec3_get :: proc #(contextless) (v: Vec3, index: Int) F64 ->
    components := [3]F64 { v[0], v[1], v[2] }
    return components[index]

vec4_get :: proc #(contextless) (v: Vec4, index: Int) F64 ->
    components := [4]F64 { v[0], v[1], v[2], v[3] }
    return components[index]

/// Sets the component of `v` at `index` to `value`, which traps when the vector has none there.
vec2_set :: proc #(contextless) (v: ^Vec2, index: Int, value: F64) ->
    components := [2]F64 { v^[0], v^[1] }
    components[index] = value
    v^[0] = components[0]
    v^[1] = components[1]

vec3_set :: proc #(contextless) (v: ^Vec3, index: Int, value: F64) ->
    components := [3]F64 { v^[0], v^[1], v^[2] }
    components[index] = value
    v^[0] = components[0]
    v^[1] = components[1]
    v^[2] = components[2]

vec4_set :: proc #(contextless) (v: ^Vec4, index: Int, value: F64) ->
    components := [4]F64 { v^[0], v^[1], v^[2], v^[3] }
    components[index] = value
    v^[0] = components[0]
    v^[1] = components[1]
    v^[2] = components[2]
    v^[3] = components[3]
