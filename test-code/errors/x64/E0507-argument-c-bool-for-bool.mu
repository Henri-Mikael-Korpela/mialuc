package E0507_argument_c_bool_for_bool

take :: proc(flag: Bool) ->
    return

main :: proc() Int ->
    ok : C_Bool = true
    take(ok)
    return 0
