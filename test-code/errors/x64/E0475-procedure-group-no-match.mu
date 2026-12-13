package procedure_group_no_match

show_int :: proc(number: Int) ->
    return

show :: proc { show_int }

main :: proc() Int ->
    show(1.5)
    return 0
