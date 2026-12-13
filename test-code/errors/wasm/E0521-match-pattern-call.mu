package E0521_match_pattern_call

wanted :: proc() Str ->
    return "b"

main :: proc() Int ->
    name := "a"
    match name ->
        case wanted() ->
            return 1
        case ->
            return 0
