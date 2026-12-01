package E0707_wasm_foreign_target_unsupported

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

main :: proc() Int ->
    x := puts("a")
    return 0
