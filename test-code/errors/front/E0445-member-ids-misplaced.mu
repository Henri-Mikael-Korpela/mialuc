package E0445_member_ids_misplaced

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    ids := type_info_of(Point).member_ids
    return 0
