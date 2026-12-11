package E0467_map_key_type_invalid

main :: proc() Int ->
    prices := map[F64]Int{ 1.5 = 2 }
    return 0
