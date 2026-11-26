package errors

main :: proc() Int ->
    word := [const]Byte { 105, 102, 33 }
    same := word == "if"
    return 0
