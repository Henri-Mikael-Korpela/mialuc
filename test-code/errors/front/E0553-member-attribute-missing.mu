package E0553_member_attribute_missing

label :: attr(name: Str)

Person :: struct ->
    first #(label("firstName")): Int
    age: Int

main :: proc() Int ->
    total := 0
    for id in type_info_of(Person).member_ids ->
        name := type_member_get_attr(id, label)
        total += length_of(name)
    return total
