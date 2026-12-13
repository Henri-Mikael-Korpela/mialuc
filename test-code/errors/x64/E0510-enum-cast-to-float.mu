package E0510_enum_cast_to_float

Color :: enum Int ->
    RED
    GREEN

main :: proc() Int ->
    color := Color.GREEN
    value := cast(F64)color
    if value > 0.5 ->
        return 1
    return 0
