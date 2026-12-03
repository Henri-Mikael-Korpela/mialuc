package E0448_type_of_unknown

zero :: proc($T: type_id) T ->
    nothing : T
    return nothing

Outer :: struct ->
    inner: struct ->
        a: Int

main :: proc() Int ->
    for id in type_info_of(Outer).member_ids ->
        value := zero(type_of(id))
    return 0
