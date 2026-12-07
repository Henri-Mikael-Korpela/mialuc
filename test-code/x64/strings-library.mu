// The procedures of `mu:strings`. The exit code of the program is the number of wrong results, 0.

package strings_library

import "mu:allocator"
import "mu:strings"

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

/// Prints the name of the check, and counts it as wrong when it does not hold.
check :: proc(name: C_Str, holds: Bool) Int ->
    puts(name)
    if holds ->
        return 0
    puts(" (wrong)")
    return 1

main :: proc() Int ->
    wrong := 0
    json := mu.str_builder_make()
    mu.str_builder_append_json_string(@json, "a\"b\\c\n\r\t\x01\x1F é€")
    wrong += check("a string of JSON", mu.str_builder_to_str(@json) == "\"a\\\"b\\\\c\\n\\r\\t\\u0001\\u001f é€\"")
    destroy(json.data[:])

    rest, found := mu.str_find_first_substring("päivä, päivä", "vä")
    wrong += check("a substring is found", found and rest == "vä, päivä")
    whole, found_empty := mu.str_find_first_substring("abc", "")
    wrong += check("the empty one is at the start", found_empty and whole == "abc")
    at_end, found_end := mu.str_find_first_substring("abc", "c")
    wrong += check("one at the end", found_end and at_end == "c")
    none, found_none := mu.str_find_first_substring("abc", "abcd")
    wrong += check("a longer one is not found", not found_none and none == "")

    return wrong
