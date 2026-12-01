package E0703_wasm_built_in_unsupported

main :: proc() Int ->
    s := "a"
    x := str_to_c_str(s)
    return 0
