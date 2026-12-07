// The built-in `type_member_get_attr`, which gives the values of an attribute of the field that a
// member ID stands for, one for each parameter of the attribute, when the program is compiled. A
// match of the type of the member leaves out the cases that are not its type, so a field only needs
// the attributes that the code that is left asks for. The exit code of the program is the number of
// wrong results, 0.

package member_attributes

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...

PREFIX :: "user_"

label :: attr(name: Str)
limit :: attr(low: Int, high: Byte)

Account :: struct ->
    id #(label(PREFIX ++ "id"))(limit(1, 9)): Int
    age #(label("age"))(limit(0, 150)): Int
    title: Str

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        return 0
    return 1

main :: proc() Int ->
    labels := 0
    lows := 0
    highs := 0
    for id in type_info_of(Account).member_ids ->
        match type_of(id) ->
            case Int ->
                name := type_member_get_attr(id, label)
                labels += length_of(name)
                low, high := type_member_get_attr(id, limit)
                lows += low
                highs += cast(Int)high

    wrong := check("the labels have %lld bytes\n", labels, 10)
    wrong += check("the lowest values add up to %lld\n", lows, 1)
    wrong += check("the highest values add up to %lld\n", highs, 159)
    return wrong
