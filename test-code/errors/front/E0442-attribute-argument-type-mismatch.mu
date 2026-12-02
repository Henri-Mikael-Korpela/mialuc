package E0442_attribute_argument_type_mismatch

key :: attr(name: Str)

Person :: struct ->
    name #(key(1)): Str

main :: proc() Int ->
    return 0
