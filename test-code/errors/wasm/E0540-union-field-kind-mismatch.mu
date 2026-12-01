package E0540_union_field_kind_mismatch

Token_Kind :: enum Int ->
    IDENTIFIER
    INTEGER_LITERAL

Token :: struct ->
    kind: Token_Kind
    union match kind ->
        case .IDENTIFIER ->
            identifier: struct ->
                text: Str
        case .INTEGER_LITERAL ->
            integer_literal: struct ->
                value: Int

main :: proc() Int ->
    t := Token { kind = .IDENTIFIER, integer_literal = { value = 1 } }
    return 0
