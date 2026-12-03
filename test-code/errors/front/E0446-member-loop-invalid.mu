package E0446_member_loop_invalid

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    for id in type_info_of(Point).member_ids ->
        break
    return 0
