package E0522_match_pattern_rune_number

// A `Rune` is not a number, so a number is not a pattern of one.
main :: proc() Int ->
    character := 'a'
    match character ->
        case 97 ->
            return 1
        case ->
            return 0
