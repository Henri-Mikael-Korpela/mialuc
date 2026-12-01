package E0606_x64_foreign_target_unsupported

import foreign js "functions"

foreign js ->
    alert :: proc(msg: Str) -> ...

main :: proc() Int ->
    alert("a")
    return 0
