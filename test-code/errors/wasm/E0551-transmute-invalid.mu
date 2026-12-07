package E0551_transmute_invalid

main :: proc() Int ->
    bytes := [const]Byte { 72, 105 }
    text := transmute(Str)bytes
    return 0
