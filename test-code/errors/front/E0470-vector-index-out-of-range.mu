package vector_index_out_of_range

main :: proc() Int ->
    v := Vec2 { 1, 2 }
    x := v[2]
    return 0
