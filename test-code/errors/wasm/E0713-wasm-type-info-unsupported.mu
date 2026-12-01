package E0713_wasm_type_info_unsupported

Point :: struct ->
    x: Int
    y: Int

info #(static) := type_info_of(Point).members

main :: proc() Int ->
    return 0
