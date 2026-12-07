// The general purpose allocator: it has no memory of its own, but gets each piece from the system
// when it is asked, so it grows as long as there is memory, and each piece is given back on its own
// with `destroy`. The output is plain ASCII, and the exit code of the program is the number of checks
// that failed, so 0 means that all of them passed.

package general_purpose

import foreign libc
import "mu:allocator"

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

/// Prints `label` and gives 0 when `holds`, and 1 when it does not, with a line that says so.
check :: proc(label: C_Str, holds: Bool) Int ->
    puts(label)
    if holds ->
        return 0
    puts(str_to_c_str("    FAILED"))
    return 1

main :: proc() Int ->
    failures := 0
    allocator := General_Purpose_Allocator { allocation_count = 0 }

    first, is_first := mu.general_purpose_allocate(@allocator, 3)
    second, is_second := mu.general_purpose_allocate(@allocator, 100000)
    failures += check(str_to_c_str("both are given"), is_first and is_second)
    failures += check(str_to_c_str("they have the sizes asked for"), length_of(first) == 3 and length_of(second) == 100000)
    failures += check(str_to_c_str("and are zero"), first[2] == 0 and last_element_of(second) == 0)
    first[0] = 7
    second[99999] = 9
    failures += check(str_to_c_str("and are two pieces of memory"), first[0] == 7 and second[0] == 0)
    destroy(first)
    destroy(second)

    // It grows with each piece, without memory that is given to it first.
    total := 0
    for i in 0..<1000 ->
        piece, is_given := mu.general_purpose_allocate(@allocator, 4096)
        if is_given ->
            total += length_of(piece)
        destroy(piece)
    failures += check(str_to_c_str("a thousand pieces"), total == 4096000)
    failures += check(str_to_c_str("which are counted"), allocator.allocation_count == 1002)

    _, is_negative := mu.general_purpose_allocate(@allocator, -1)
    failures += check(str_to_c_str("a size below zero is not given"), not is_negative)
    return failures
