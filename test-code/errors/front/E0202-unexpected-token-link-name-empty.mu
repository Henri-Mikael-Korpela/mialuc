package E0202_link_name_empty

import foreign libc

foreign libc ->
    show :: proc #(link_name("")) (content: C_Str) Int -> ...

main :: proc() Int ->
    return 0
