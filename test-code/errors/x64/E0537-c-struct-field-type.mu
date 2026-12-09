package E0537_c_struct_field_type

import foreign libc

/// It is taken by value by a foreign procedure, so it has the layout of C, which has no `Str`.
Label :: struct ->
    text: Str
    size: C_Int

foreign libc ->
    puts :: proc(label: Label) C_Int -> ...

main :: proc() Int ->
    return 0
