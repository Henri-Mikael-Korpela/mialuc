package E0443_member_id_misplaced

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    total := 0
    for id in type_info_of(Point).member_ids ->
        total += id
    return total
