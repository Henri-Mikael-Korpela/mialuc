package E0534_struct_field_type_mismatch

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    p := Point { x = "a", y = 1 }
    return 0
