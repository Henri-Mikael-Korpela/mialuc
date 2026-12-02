package E0439_attribute_argument_count_mismatch

key :: attr(name: Str)

Person :: struct ->
    name #(key): Str

main :: proc() Int ->
    return 0
