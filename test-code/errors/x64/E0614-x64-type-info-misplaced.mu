package E0614_x64_type_info_misplaced

Color :: enum Int ->
    RED
    GREEN

main :: proc() Int ->
    n := type_info_of(Color) == type_info_of(Color)
    return 0
