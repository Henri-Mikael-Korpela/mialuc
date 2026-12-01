package E0539_union_discriminant_invalid

Token :: struct ->
    kind: Int
    union match kind ->
        case .A ->
            value: Int

main :: proc() Int ->
    return 0
