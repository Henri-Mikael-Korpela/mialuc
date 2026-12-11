package E0558_map_value_address_invalid

Point :: struct ->
    x: Int

main :: proc() Int ->
    points := map[Str]Point{}
    return points["origin"].x
