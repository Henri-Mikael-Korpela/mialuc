package E0506_call_argument_count_mismatch_types

Point :: struct ->
    x: Int


move :: proc(point: ^Point, by: Int) ->
    point^.x += by

main :: proc() Int ->
    point := Point { x = 1 }
    move(@point, 2, "up", nil)
    return point.x
