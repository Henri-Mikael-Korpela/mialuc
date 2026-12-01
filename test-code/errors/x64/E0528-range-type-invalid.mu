package E0528_range_type_invalid

main :: proc() Int ->
    for i in "a"..<3 ->
        return i
    return 0
