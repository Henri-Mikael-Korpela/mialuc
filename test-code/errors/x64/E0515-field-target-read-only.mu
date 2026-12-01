package E0515_field_target_read_only

Point :: struct ->
    x: Int
    y: Int

move :: proc(p: Point) ->
    p.x = 3

main :: proc() Int ->
    return 0
