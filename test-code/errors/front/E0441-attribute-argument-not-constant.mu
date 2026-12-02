package E0441_attribute_argument_not_constant

key :: attr(name: Str)

name_make :: proc() Str ->
    return "name"

Person :: struct ->
    name #(key(name_make())): Str

main :: proc() Int ->
    return 0
