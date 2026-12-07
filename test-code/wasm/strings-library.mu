// The procedures of `mu:strings`.

package strings_library

import "mu:allocator"
import "mu:strings"

test_json :: proc() Bool ->
    builder := mu.str_builder_make()
    mu.str_builder_append_json_string(@builder, "a\"\n\x01é")
    result := mu.str_builder_to_str(@builder) == "\"a\\\"\\n\\u0001é\""
    destroy(builder.data[:])
    return result
