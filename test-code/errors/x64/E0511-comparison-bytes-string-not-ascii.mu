package errors

main :: proc() Int ->
    bytes := [const]Byte { 195, 169 }
    same := bytes[:] == "é"
    return 0
