package E0447_type_info_field_unknown

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    members := type_info_of(Point).members
    return 0
