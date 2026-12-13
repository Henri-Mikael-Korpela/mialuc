package E0519_match_case_duplicate_variable

main :: proc() Int ->
    name := "a"
    wanted := "b"
    match name ->
        case wanted ->
            return 1
        case wanted ->
            return 2
        case ->
            return 0
