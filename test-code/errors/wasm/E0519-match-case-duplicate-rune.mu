package E0519_match_case_duplicate_rune

// The euro sign is in the range above it, so its case could never run.
main :: proc() Int ->
    character := 'a'
    match character ->
        case '\u0800'..<'\U00010000' ->
            return 3
        case '€' ->
            return 4
        case ->
            return 0
