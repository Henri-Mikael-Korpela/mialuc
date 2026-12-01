package E0414_match_attribute_unknown

Color :: enum Int ->
    RED

main :: proc() Int ->
    c := Color.RED
    match #(loose) c ->
        case .RED ->
            c = Color.RED
    return 0
