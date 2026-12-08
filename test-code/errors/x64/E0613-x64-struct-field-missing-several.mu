package E0613_x64_struct_field_missing_several

Box :: struct ->
    width: Int
    height: Int
    label: Str

Shelf :: struct ->
    box: Box

main :: proc() Int ->
    shelf := Shelf { box = { width = 1 } }
    return 0
