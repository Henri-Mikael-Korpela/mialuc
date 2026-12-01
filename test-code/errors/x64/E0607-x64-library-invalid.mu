package E0607_x64_library_invalid

import foreign kernel32 "Kernel32.lib"

foreign kernel32 ->
    GetTickCount :: proc() Int -> ...

main :: proc() Int ->
    x := GetTickCount()
    return 0
