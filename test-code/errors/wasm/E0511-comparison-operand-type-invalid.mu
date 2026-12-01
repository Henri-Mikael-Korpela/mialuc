package E0511_comparison_operand_type_invalid

main :: proc() Int ->
    n := 1
    x := n == "a"
    return 0
