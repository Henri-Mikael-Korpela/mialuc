package procedure_group_not_called

show_int :: proc(number: Int) ->
    return

show :: proc { show_int }

main :: proc() Int ->
    other := show
    return 0
