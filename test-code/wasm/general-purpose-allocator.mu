// The general purpose allocator: it has no memory of its own, but gets each piece from the heap of the
// module when it is asked, which grows the memory when it is full, and each piece is given back on
// its own with `destroy`.

package general_purpose

import "mu:allocator"

/// Two pieces, of which the second is larger than a page of the memory, and what is in them.
two_pieces :: proc() Int ->
    allocator := General_Purpose_Allocator { allocation_count = 0 }
    first, is_first := mu.general_purpose_allocate(@allocator, 3)
    second, is_second := mu.general_purpose_allocate(@allocator, 100000)
    result := 0
    if is_first and is_second ->
        first[0] = 7
        result = length_of(first) + length_of(second) + cast(Int)first[0] + cast(Int)second[0]
    destroy(first)
    destroy(second)
    return result * 10 + allocator.allocation_count

/// A thousand pieces, one after the other, which are given back, so the memory is used again.
many_pieces :: proc() Int ->
    allocator := General_Purpose_Allocator { allocation_count = 0 }
    total := 0
    for i in 0..<1000 ->
        piece, is_given := mu.general_purpose_allocate(@allocator, 4096)
        if is_given ->
            total += length_of(piece)
        destroy(piece)
    return total

/// Whether a size below zero is not given.
negative_is_refused :: proc() Bool ->
    allocator := General_Purpose_Allocator { allocation_count = 0 }
    _, is_given := mu.general_purpose_allocate(@allocator, -1)
    return not is_given and allocator.allocation_count == 0
