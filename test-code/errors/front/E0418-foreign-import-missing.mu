package E0418_foreign_import_missing

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

main :: proc() Int ->
    return 0
