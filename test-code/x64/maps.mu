// Maps, `map[K]V`: hash tables that store a value for each key.

package maps

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, value: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

Color :: enum Int ->
    RED
    GREEN

Point :: struct ->
    x: Int
    y: Int

Register :: struct ->
    ages: map[Str]Int

// A map literal gives each key its value. A key that is written twice has the later one.
ages_of_friends :: proc() map[Str]Int ->
    ages := map[Str]Int{
        "Alice" = 25,
        "Bob"   = 30,
        "John"  = 22,
        "Alice" = 26,
    }
    return ages

// A type parameter can be the type of the keys or of the values.
size_of_map :: proc(entries: map[$K]$V) Int ->
    return length_of(entries)

// 3
friends :: proc() Int ->
    ages := ages_of_friends()
    defer destroy(ages)
    return length_of(ages)

// 2 colors, 1 byte-sized number, and an empty map: 210
other_types :: proc() Int ->
    points := map[Color]Point{ .RED = Point { x = 1, y = 2 }, .GREEN = Point { x = 3, y = 4 } }
    defer destroy(points)
    names := map[U8]Str{ 7 = "seven" }
    defer destroy(names)
    nested := map[Rune]map[Bool][]Byte{}
    defer destroy(nested)
    return size_of_map(points) * 100 + size_of_map(names) * 10 + size_of_map(nested)

// A map that is not given a value is empty.
empty_field :: proc() Int ->
    register : Register
    defer destroy(register.ages)
    return length_of(register.ages)

check :: proc(label: C_Str, actual: Int, expected: Int, wrong: ^Int) ->
    if actual not= expected ->
        printf(label, actual)
        wrong^ += 1

main :: proc() Int ->
    wrong := 0
    check("friends: %lld\n", friends(), 3, @wrong)
    check("other types: %lld\n", other_types(), 210, @wrong)
    check("empty field: %lld\n", empty_field(), 0, @wrong)
    if wrong == 0 ->
        puts("maps: every result is right")
    return wrong
