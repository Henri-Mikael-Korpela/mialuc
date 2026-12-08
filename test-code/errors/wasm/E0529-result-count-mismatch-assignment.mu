package E0529_result_count_mismatch_assignment

pair :: proc() (Int, Bool) ->
    return 1, true

main :: proc() Int ->
    result := 0
    result = pair()
    return result
