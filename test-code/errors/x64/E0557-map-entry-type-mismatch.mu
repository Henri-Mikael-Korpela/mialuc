package E0557_map_entry_type_mismatch

main :: proc() Int ->
    ages := map[Str]Int{ "Alice" = 25 }
    age := ages[1]
    return age
