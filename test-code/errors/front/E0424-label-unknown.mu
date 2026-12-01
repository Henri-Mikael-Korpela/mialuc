package E0424_label_unknown

main :: proc() Int ->
    for i in 0..<3 ->
        break missing
    return 0
