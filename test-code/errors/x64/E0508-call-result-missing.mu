package E0508_call_result_missing

nothing :: proc() ->
    y := 1

main :: proc() Int ->
    x := nothing()
    return 0
