package vector_compound_assignment

main :: proc() Int ->
    v := Vec2 { 1, 2 }
    i := 0
    v[i] += 1.0
    return 0
