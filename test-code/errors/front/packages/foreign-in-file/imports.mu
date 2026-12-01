package foreign_in_file

import foreign libc

foreign libc ->
    puts :: proc(text: C_Str) -> ...
