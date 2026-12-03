package E0450_type_pattern_unknown

main :: proc() Int ->
    n := 1
    match type_of(n) ->
        case Nope ->
            return 1
    return 0
