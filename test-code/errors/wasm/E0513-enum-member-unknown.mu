package E0513_enum_member_unknown

Color :: enum Int ->
    RED
    GREEN

main :: proc() Int ->
    c := Color.PURPLE
    return 0
