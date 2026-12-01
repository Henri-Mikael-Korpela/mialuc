package E0435_struct_type_argument_count_mismatch

Pair :: struct($T: type_id) ->
    first: T
    second: T

main :: proc() Int ->
    pair : Pair(Int, Bool)
    return 0
