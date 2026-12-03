package E0444_member_id_expected

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    point := Point { x = 1, y = 2 }
    index := 0
    return point.{index}
