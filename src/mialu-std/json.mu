// TODO: This code is broken, I am just trying to design
// reflection so that it works with JSON
package mu

import "mu:allocator"
import "mu:strings"

json_attr_name :: attr(name: Str)

json_encode :: proc($T: type_id, value: ^T, allocator: ^Allocator) (Str, Bool) ->
    result := str_builder_make(allocator)
    defer str_builder_destroy(@result)

    ->
        str_builder_append_rune(@result, '{')
        defer str_builder_append_rune(@result, '}')

        is_first := true

        for member_id in type_info_of(T).member_ids ->
            field_json_name := type_member_get_attr(member_id, json_attr_name)

            if not is_first ->
                str_builder_append_rune(@result, ',')
            is_first = false

            // TODO: Add string escaping
            str_builder_append_rune(@result, '"')
            str_builder_append_str(@result, field_json_name)
            str_builder_append_str(@result, "\":")

            match type_of(member_id) ->
                case Bool ->
                    str_builder_append_bool(@result, value.{member_id})
                case Int ->
                    str_builder_append_int(@result, value.{member_id})
                case Str ->
                    // TODO: Add string escaping
                    str_builder_append_rune(@result, '"')
                    str_builder_append_str(@result, value.{member_id})
                    str_builder_append_rune(@result, '"')
                case ->
                    // Unsupported member type for JSON encoding
                    return "", false

    return str_builder_to_str(@result), true