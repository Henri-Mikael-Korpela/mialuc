package errors

WORD :: "f"

main :: proc() Int ->
    word := [const]Byte { 105, 102 }
    same := WORD not= word
    return 0
