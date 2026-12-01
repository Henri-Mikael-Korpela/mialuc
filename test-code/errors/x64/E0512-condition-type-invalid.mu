package E0512_condition_type_invalid

main :: proc() Int ->
    if "a" ->
        return 1
    return 0
