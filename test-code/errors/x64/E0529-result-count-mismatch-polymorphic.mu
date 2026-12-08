package E0529_result_count_mismatch_polymorphic

pair :: proc(value: $T) (T, Bool) ->
    return value, true

main :: proc() Int ->
    result := pair(1)
    return 0
