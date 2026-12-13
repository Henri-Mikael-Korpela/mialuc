// Polymorphic definitions that nothing uses, which are no code.

package unused_polymorphism

Pair :: struct($T: type_id) ->
    first: T
    second: T

sum :: proc(values: []$T) T ->
    total := values[0]
    for i in 1..<length_of(values) ->
        total += values[i]
    return total

first_of :: proc(pair: Pair($T)) T ->
    return pair.first

wrong_count :: proc() Int ->
    return 0
