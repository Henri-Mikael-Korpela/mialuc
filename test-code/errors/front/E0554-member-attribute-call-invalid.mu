package E0554_member_attribute_call_invalid

label :: attr(name: Str)

Person :: struct ->
    first #(label("firstName")): Int

main :: proc() Int ->
    for id in type_info_of(Person).member_ids ->
        name, has_label := type_member_get_attr(id, label)
    return 0
