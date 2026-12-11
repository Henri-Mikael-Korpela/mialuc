package E0468_map_compound_assignment

main :: proc() Int ->
    ages := map[Str]Int{ "Alice" = 25 }
    ages["Alice"] += 1
    return 0
