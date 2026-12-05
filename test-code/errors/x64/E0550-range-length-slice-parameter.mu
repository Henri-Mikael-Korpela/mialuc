package E0550_range_length_slice_parameter

copy :: proc(target: []Int, source: []Int) ->
    target[:2] = source[1:][:1]

main :: proc() Int ->
    a := [const]Int { 1, 2, 3 }
    copy(a, a)
    return 0
