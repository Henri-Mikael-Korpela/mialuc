package E0469_delete_key_invalid

main :: proc() Int ->
    ages := map[Str]Int{ "Bob" = 30 }
    delete_key(ages, "Bob")
    return 0
