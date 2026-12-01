package E0416_global_value_not_constant

base :: proc() Int ->
    return 1

counter #(static) := base()

main :: proc() Int ->
    return 0
