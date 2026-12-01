package E0202_unexpected_token_foreign_arrow_missing

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int

main :: proc() Int ->
    return 0
