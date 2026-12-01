package E0430_type_parameter_duplicate

first :: proc($T: type_id, value: $T) T ->
    return value
