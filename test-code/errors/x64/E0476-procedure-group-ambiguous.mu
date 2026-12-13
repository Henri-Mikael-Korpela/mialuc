package procedure_group_ambiguous

first :: proc(number: I64) ->
    return

second :: proc(number: I32) ->
    return

show :: proc { first, second }

main :: proc() Int ->
    show(1)
    return 0
