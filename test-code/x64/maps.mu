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

// The value of a key is read with the key between brackets. A key that the map does not have gives
// the default value of the type of the values: 25 * 100 + 0
read_ages :: proc() Int ->
    ages := ages_of_friends()
    defer destroy(ages)
    age := ages["John"]
    return (age + 3) * 100 + ages["nobody"]

// A struct, a string and a value of another map: 3 + 5 + 7 + 0
read_other_values :: proc() Int ->
    points := map[Color]Point{ .GREEN = Point { x = 3, y = 4 } }
    defer destroy(points)
    names := map[U8]Str{ 7 = "seven" }
    defer destroy(names)
    inner := map[Int]Int{ 1 = 7 }
    defer destroy(inner)
    outer := map[Str]map[Int]Int{ "inner" = inner }
    defer destroy(outer)
    point := points[.GREEN]
    missing := points[.RED]
    return point.x + length_of(names[7]) + outer["inner"][1] + missing.x

// A map refers to its entries, so a key that is set through a parameter is in the caller's map.
add_friend :: proc(ages: map[Str]Int) ->
    ages["Zoe"] = 40

// Setting a key that the map does not have adds it, and setting one that it has updates its value:
// 28 * 1000 + 26 * 100 + 40 * 1 + 5 keys * 10000
set_ages :: proc() Int ->
    ages := ages_of_friends()
    defer destroy(ages)
    ages["Mike"] = 28
    ages["Alice"] = 26
    add_friend(ages)
    return ages["Mike"] * 1000 + ages["Alice"] * 100 + ages["Zoe"] + length_of(ages) * 100000

// The table grows as keys are set, and keeps every one: the sum of 0 to 999
many_keys :: proc() Int ->
    numbers : map[Int]Int
    defer destroy(numbers)
    for i in 0..<1000 ->
        numbers[i * 7] = i
    for i in 0..<1000 ->
        numbers[i * 7] = numbers[i * 7] + 1
    total := 0
    for i in 0..<1000 ->
        total += numbers[i * 7] - 1
    return total * 10000 + length_of(numbers)

// The second of two values says whether the map has the key, which tells a key with the value 0 from
// a key that is not there.
age_or :: proc(ages: map[Str]Int, name: Str, missing: Int) Int ->
    age, exists := ages[name]
    if exists ->
        return age
    return missing

// Alice is 25, Baby is 0 and exists, Bob does not exist, and neither does a key of an empty map:
// 25 * 1000 + 0 * 100 + 7 * 10 + 3
check_keys :: proc() Int ->
    ages := map[Str]Int{ "Alice" = 25, "Baby" = 0 }
    defer destroy(ages)
    none : map[Str]Int
    return age_or(ages, "Alice", 7) * 1000 + age_or(ages, "Baby", 7) * 100 + age_or(ages, "Bob", 7) * 10 + age_or(none, "x", 3)

// `delete_key` removes a key and its value, also from a map that is a parameter.
forget :: proc(ages: map[Str]Int, name: Str) ->
    delete_key(@ages, name)

// 3 keys, then without Bob and John 1, and Alice is left: 3 * 1000 + 1 * 100 + 0 * 10 + 26
remove_keys :: proc() Int ->
    ages := ages_of_friends()
    defer destroy(ages)
    before := length_of(ages)
    delete_key(@ages, "Bob")
    delete_key(@ages, "nobody")
    forget(ages, "John")
    _, has_bob := ages["Bob"]
    return before * 1000 + length_of(ages) * 100 + cast(Int)has_bob * 10 + ages["Alice"]

// Keys are set and removed many times, and the map has the ones that a list of them says: 0 wrong
set_and_remove :: proc() Int ->
    numbers := map[Int]Int{}
    defer destroy(numbers)
    expected := make([]Int, 300)
    defer destroy(expected)
    state := 1
    for step in 0..<20000 ->
        state = (state * 75 + 74) %% 65537
        key := state %% 300
        if state / 300 %% 3 == 0 ->
            delete_key(@numbers, key)
            expected[key] = 0
        else ->
            numbers[key] = step + 1
            expected[key] = step + 1
    wrong := 0
    count := 0
    for key in 0..<300 ->
        value, exists := numbers[key]
        if value not= expected[key] or exists not= (expected[key] not= 0) ->
            wrong += 1
        if exists ->
            count += 1
    if count not= length_of(numbers) ->
        wrong += 1
    return wrong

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
    check("read ages: %lld\n", read_ages(), 2500, @wrong)
    check("read other values: %lld\n", read_other_values(), 15, @wrong)
    check("set ages: %lld\n", set_ages(), 530640, @wrong)
    check("many keys: %lld\n", many_keys(), 4995001000, @wrong)
    check("check keys: %lld\n", check_keys(), 25073, @wrong)
    check("remove keys: %lld\n", remove_keys(), 3126, @wrong)
    check("set and remove: %lld\n", set_and_remove(), 0, @wrong)
    if wrong == 0 ->
        puts("maps: every result is right")
    return wrong
