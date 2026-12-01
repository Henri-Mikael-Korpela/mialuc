package E0432_type_parameter_undeduced

zero :: proc($T: type_id) T ->
    nothing : T
    return nothing

main :: proc() Int ->
    return zero()
