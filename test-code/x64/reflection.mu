// Static reflection: what a program knows about its own types while it is compiled, of enums and of
// structs. Each procedure is checked against the result that the language gives, and the exit code
// of the program is the number of wrong results, 0.

package type_reflection

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

// Enums: `type_info_of` gives the name and the members of an enum, which are a table in the data of
// the program.

Color :: enum Int ->
    RED
    GREEN
    BLUE

Color_Members #(static) := type_info_of(Color).members

sum_of_numbers :: proc() Int ->
    total := 0
    for member in type_info_of(Color).members ->
        total += member.value
    return total

// Structs: `type_info_of(Type).member_ids` has an ID for each field, which a for statement goes
// through while the program is compiled, `value.{id}` is the field of the ID, and `type_of` gives
// its type, which a match statement and a type parameter take.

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
                total += sum_integers(@value.{id})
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
                same = same and equal(@a.{id}, @b.{id})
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

number_of :: proc(value: Bool) Int ->
    if value ->
        return 1
    return 0

check :: proc(name: C_Str, actual: Int, expected: Int, wrong: ^Int) ->
    printf("%d  ", actual)
    puts(name)
    if actual not= expected ->
        wrong^ += 1

main :: proc() Int ->
    wrong := 0
    check("number of members of Color", length_of(Color_Members), 3, @wrong)
    check("sum of the numbers of Color", sum_of_numbers(), 3, @wrong)
    puts(str_to_c_str(Color_Members[1].name))
    puts(str_to_c_str(type_info_of(Color).name))

    item := Item { id = 1, title = "pen", visible = true, color = .GREEN, at = Point { x = 2, y = 3 } }
    check("sum of the integers", sum_integers(@item), 6, @wrong)
    check("kinds of the fields", kinds_of_fields(@item), 12345, @wrong)
    check("number of fields of an item", fields_count(Item), 5, @wrong)
    check("number of fields of a point", fields_count(Point), 2, @wrong)

    other : Item
    for id in type_info_of(Item).member_ids ->
        other.{id} = item.{id}
    check("a copy is equal", number_of(equal(@item, @other)), 1, @wrong)
    other.at.y = 4
    check("a changed copy is not equal", number_of(equal(@item, @other)), 0, @wrong)

    scale(@item, 10)
    check("sum after scaling the id", sum_integers(@item), 15, @wrong)
    reset(@item)
    check("sum after a reset", sum_integers(@item), 0, @wrong)
    check("length of the title after a reset", length_of(item.title), 0, @wrong)

    pair := Pair(Int) { first = 20, second = 22 }
    check("sum of a pair", sum_integers(@pair), 42, @wrong)
    puts(str_to_c_str(type_info_of(Item).name))
    puts(str_to_c_str(type_info_of(Pair(Int)).name))
    return wrong
