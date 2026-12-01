package E0712_wasm_type_info_misplaced

Color :: enum Int ->
    RED
    GREEN

main :: proc() Int ->
    n := type_info_of(Color) == type_info_of(Color)
    return 0
