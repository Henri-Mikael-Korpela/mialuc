package E0549_shift_operand_type_invalid

main :: proc() Int ->
    ready := true
    x := 1 << ready
    return 0
