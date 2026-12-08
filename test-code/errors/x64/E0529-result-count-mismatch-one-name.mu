package E0529_result_count_mismatch_one_name

pair :: proc() (Int, Bool) ->
    return 1, true

main :: proc() Int ->
    result := pair()
    return 0
