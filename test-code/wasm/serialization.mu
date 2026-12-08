// Encoding a struct to JSON with `mu:json`. The attribute of a field gives the name that it has in
// the JSON.

package serialization

import "mu:allocator"
import "mu:json"

Person :: struct ->
    age #(mu.json_attr_name("age")): Int
    first_name #(mu.json_attr_name("firstName")): Str
    last_name #(mu.json_attr_name("lastName")): Str

/// Returns the person as JSON, or the empty string when the encoding fails. The text is in the
/// memory of the arena, which is not destroyed, so that JavaScript can still read it.
encode_person :: proc() Str ->
    memory := make([]Byte, 4096)
    allocator := Arena_Allocator { memory = memory, used = 0 }

    person := Person {
        age = 90,
        first_name = "Bob",
        last_name = "Williams",
    }
    person_encoded, encoded_ok := mu.json_encode(@person, @allocator)
    if not encoded_ok ->
        return ""
    return person_encoded
