// The procedures of `mu:strings`.

package strings_library

import "mu:allocator"
import "mu:strings"

test_json :: proc() Bool ->
    builder := mu.str_builder_make(context.allocator)
    mu.str_builder_append_json_string(@builder, "a\"\n\x01é")
    result := mu.str_builder_to_str(@builder) == "\"a\\\"\\n\\u0001é\""
    destroy(builder.data[:])
    return result

test_find :: proc() Bool ->
    rest, found := mu.str_find_first_substring("päivä, päivä", "vä")
    none, found_none := mu.str_find_first_substring("ab", "abc")
    return found and rest == "vä, päivä" and not found_none and none == ""

test_once :: proc() Bool ->
    key, value, is_split := mu.str_split_once("ä€=€ö", "=")
    return is_split and key == "ä€" and value == "€ö"

test_is_ascii :: proc() Bool ->
    return mu.str_is_lowercase_ascii("abc Ä") and not mu.str_is_lowercase_ascii("abZ")

test_is_unicode :: proc() Bool ->
    return mu.str_is_lowercase_unicode("ä ω я") and not mu.str_is_lowercase_unicode("aΩ")

test_to_ascii :: proc() Bool ->
    lower, is_lower := mu.str_to_lowercase_ascii("AbZ Ä")
    result := is_lower and lower == "abz Ä"
    mu.deallocate(context.allocator, transmute([]Byte)lower)
    return result

test_to_unicode :: proc() Bool ->
    lower, is_lower := mu.str_to_lowercase_unicode("ÄΩ Ⱥ K 𐐀")
    result := is_lower and lower == "äω ⱥ k 𐐨"
    mu.deallocate(context.allocator, transmute([]Byte)lower)
    return result

test_split_many :: proc() Bool ->
    parts := mu.str_split_many("a,bö,", ",")
    result := length_of(parts) == 3 and parts[1] == "bö" and parts[2] == ""
    destroy(parts)
    return result
