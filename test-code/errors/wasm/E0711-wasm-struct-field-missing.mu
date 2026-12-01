package E0711_wasm_struct_field_missing

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    p := Point { x = 1 }
    return 0
