package E0205_link_name_not_foreign

square :: proc #(link_name("sqrt")) (number: Int) Int ->
    return number * number

main :: proc() Int ->
    return 0
