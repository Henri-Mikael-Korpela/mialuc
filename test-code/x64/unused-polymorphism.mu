// Polymorphic definitions that nothing uses, which are no code.

package unused_polymorphism

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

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

main :: proc() Int ->
    puts("Uncalled polymorphic definitions build.")
    return 0
