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
    json := mu.str_builder_make(context.allocator)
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

    key, value, is_split := mu.str_split_once("Host: localhost: 8000", ": ")
    wrong += check("split at the first separator", is_split and key == "Host" and value == "localhost: 8000")
    left, right, is_found := mu.str_split_once("abc", "=")
    wrong += check("no separator", not is_found and left == "abc" and right == "")
    first, second, is_empty := mu.str_split_once("abc", "")
    wrong += check("an empty separator", not is_empty and first == "abc" and second == "")

    wrong += check("lowercase ASCII", mu.str_is_lowercase_ascii("abc 123 @[ Ä") and mu.str_is_lowercase_ascii(""))
    wrong += check("uppercase ASCII", not mu.str_is_lowercase_ascii("abZ") and not mu.str_is_lowercase_ascii("A"))

    wrong += check("lowercase Unicode", mu.str_is_lowercase_unicode("abc ä ω я ß 1"))
    wrong += check("uppercase Unicode", not mu.str_is_lowercase_unicode("Ä") and not mu.str_is_lowercase_unicode("aΩ") and not mu.str_is_lowercase_unicode("𐐀"))

    lower, is_lower := mu.str_to_lowercase_ascii("Content-TYPE @[ Ä")
    wrong += check("to lowercase ASCII", is_lower and lower == "content-type @[ Ä")
    mu.deallocate(context.allocator, transmute([]Byte)lower)

    unicode, is_unicode := mu.str_to_lowercase_unicode("ABC ÄÖ ΩЯ Ⱥ K İ 𐐀 Ā ā 1€")
    wrong += check("to lowercase Unicode", is_unicode and unicode == "abc äö ωя ⱥ k i 𐐨 ā ā 1€")
    mu.deallocate(context.allocator, transmute([]Byte)unicode)

    memory := [4]Byte { .. = 0 }
    arena := Arena_Allocator { memory = memory, used = 0 }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    previous := context.allocator
    context.allocator = @allocator
    too_large, is_given := mu.str_to_lowercase_unicode("ABCDE")
    context.allocator = previous
    wrong += check("no memory", not is_given and too_large == "")

    parts := mu.str_split_many("a,bö,,c,", ",")
    wrong += check("split at every separator", length_of(parts) == 5 and parts[0] == "a" and parts[1] == "bö" and parts[2] == "" and parts[3] == "c" and parts[4] == "")
    destroy(parts)
    lines := mu.str_split_many("one\r\ntwo", "\r\n")
    wrong += check("a long separator", length_of(lines) == 2 and lines[0] == "one" and lines[1] == "two")
    destroy(lines)
    unsplit := mu.str_split_many("abc", "")
    wrong += check("an empty separator gives one part", length_of(unsplit) == 1 and unsplit[0] == "abc")
    destroy(unsplit)

    room := make([]Byte, 128)
    parts_arena := Arena_Allocator { memory = room, used = 0 }
    parts_allocator := Allocator { arena = @parts_arena, general_purpose = nil }
    kept := context.allocator
    context.allocator = @parts_allocator
    from_arena := mu.str_split_many("x y", " ")
    context.allocator = kept
    wrong += check("the parts are of the context allocator", parts_arena.used > 0 and from_arena[1] == "y")
    destroy(room)

    return wrong
