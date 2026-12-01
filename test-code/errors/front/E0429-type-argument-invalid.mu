package E0429_type_argument_invalid

zero :: proc($T: type_id) T ->
    nothing : T
    return nothing

main :: proc() Int ->
    return zero(5)
