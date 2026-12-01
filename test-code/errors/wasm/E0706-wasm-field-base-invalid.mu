package E0706_wasm_field_base_invalid

Point :: struct ->
    x: Int
    y: Int

main :: proc() Int ->
    x := Point { x = 1, y = 2 }.x
    return 0
