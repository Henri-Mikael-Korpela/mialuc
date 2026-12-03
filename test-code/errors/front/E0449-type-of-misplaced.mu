package E0449_type_of_misplaced

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    x := 1
    y := type_of(x)
    return 0
