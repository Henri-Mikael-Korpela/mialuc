package foreign_in_file

// The import of the C library in the other file is not of this one.
foreign libc ->
    strlen :: proc(text: C_Str) Int -> ...

length :: proc(text: C_Str) Int ->
    return strlen(text)
