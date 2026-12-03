// Static reflection of structs: `type_info_of(Type).member_ids` has an ID for each field, which a
// for statement goes through while the program is compiled, `value.{id}` is the field of the ID,
// and `type_of` gives its type, which a match statement and a type parameter take.

package struct_reflection

Color :: enum Int ->
    RED
    GREEN

Point :: struct ->
    x: Int
    y: Int

Item :: struct ->
    id: Int
    title: Str
    visible: Bool
    color: Color
    at: Point

Pair :: struct($T: type_id) ->
    first: T
    second: T

/// The sum of the fields that are integers, and of those of the points in the struct.
sum_integers :: proc(value: ^$T) Int ->
    total := 0
    for id in type_info_of(T).member_ids ->
        match type_of(id) ->
            case Int ->
                total += value.{id}
            case Point ->
                total += sum_integers(%value.{id})
    return total

/// Multiplies the fields that are integers, and leaves the others as they are.
scale :: proc(value: ^$T, factor: Int) ->
    for id in type_info_of(T).member_ids ->
        match type_of(id) ->
            case Int ->
                value.{id} *= factor

/// Whether each field of the two is equal. A struct cannot be compared with `==`, so the fields of
/// a point are compared one by one. Only the block of the case of the type of a field is compiled
/// for it, so `==` is never given a point.
equal :: proc(a: ^$T, b: ^T) Bool ->
    same := true
    for id in type_info_of(T).member_ids ->
        match type_of(id) ->
            case Point ->
                same = same and equal(%a.{id}, %b.{id})
            case ->
                same = same and a.{id} == b.{id}
    return same

zero :: proc($T: type_id) T ->
    nothing : T
    return nothing

/// Gives every field the zero value of its type, which `type_of` gives the type parameter.
reset :: proc(value: ^$T) ->
    for id in type_info_of(T).member_ids ->
        value.{id} = zero(type_of(id))

/// A match of the type of any value, not only of a field.
kind_of :: proc(value: $T) Int ->
    match type_of(value) ->
        case Int ->
        case Byte ->
            return 1
        case Str ->
            return 2
        case Bool ->
            return 3
        case Color ->
            return 4
        case Point ->
            return 5
        case ->
            return 9

/// A digit for each field of the struct, in the order of the fields.
kinds_of_fields :: proc(value: ^$T) Int ->
    digits := 0
    for id in type_info_of(T).member_ids ->
        digits = digits * 10 + kind_of(value.{id})
    return digits

fields_count :: proc($T: type_id) Int ->
    return length_of(type_info_of(T).member_ids)

make_item :: proc() Item ->
    return Item { id = 1, title = "pen", visible = true, color = .GREEN, at = Point { x = 2, y = 3 } }

sum_of_the_integers :: proc() Int ->
    item := make_item()
    return sum_integers(%item)

kinds_of_the_fields :: proc() Int ->
    item := make_item()
    return kinds_of_fields(%item)

fields_of_an_item :: proc() Int ->
    return fields_count(Item)

fields_of_a_point :: proc() Int ->
    return fields_count(Point)

a_copy_is_equal :: proc() Bool ->
    item := make_item()
    other : Item
    for id in type_info_of(Item).member_ids ->
        other.{id} = item.{id}
    return equal(%item, %other)

a_changed_copy_is_equal :: proc() Bool ->
    item := make_item()
    other := make_item()
    other.at.y = 4
    return equal(%item, %other)

sum_after_scaling :: proc() Int ->
    item := make_item()
    scale(%item, 10)
    return sum_integers(%item)

sum_and_title_length_after_a_reset :: proc() Int ->
    item := make_item()
    reset(%item)
    return sum_integers(%item) * 10 + length_of(item.title)

sum_of_a_pair :: proc() Int ->
    pair := Pair(Int) { first = 20, second = 22 }
    return sum_integers(%pair)

item_name :: proc() Str ->
    return type_info_of(Item).name

pair_name :: proc() Str ->
    return type_info_of(Pair(Int)).name
