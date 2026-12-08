package serialization

import "mu:allocator"
import "mu:json"
import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, value: C_Str) -> ...
    puts   :: proc(message: C_Str) -> ...

Person :: struct ->
    age #(mu.json_attr_name("age")): Int
    first_name #(mu.json_attr_name("firstName")): Str
    last_name #(mu.json_attr_name("lastName")): Str

main :: proc() Int ->
    memory := make([]Byte, 4096)
    defer destroy(memory)

    allocator := Arena_Allocator { memory = memory, used = 0 }

    person := Person {
        age = 90,
        first_name = "Bob",
        last_name = "Williams",
    }
    person_encoded, encoded_ok := mu.json_encode(@person, @allocator)
    if not encoded_ok ->
        puts("Encoding failed\n")
        return 1
    printf("Output: %s\n", str_to_c_str(person_encoded))
    return 0
