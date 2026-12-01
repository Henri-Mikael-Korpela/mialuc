package E0522_match_pattern_type_mismatch

main :: proc() Int ->
    n := 1
    match n ->
        case "a" ->
            n = 2
        case ->
            n = 3
    return 0
