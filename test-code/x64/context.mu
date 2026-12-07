// The context: every procedure of the language has a hidden first parameter, the pointer to a
// `Context`, which the keyword `context` is a use of, so a procedure reads `context.allocator`, the
// allocator that its caller is using, which is a general purpose one until the program changes it. A
// call of a procedure passes the context of the caller on to it, also through a pointer to a
// procedure, and a call of a foreign procedure passes nothing, as C has no context. The output is
// plain ASCII, and the exit code of the program is the number of checks that failed, so 0 means
// that all of them passed.

package context_use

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

/// How many bytes of the arena that the caller is using are given out, or -1 when it uses none.
used_by_caller :: proc() Int ->
    if context.allocator.arena == nil ->
        return -1
    return context.allocator.arena.used

/// Calls `used_by_caller`, which gets the context of this procedure from it.
used_deeper :: proc() Int ->
    return used_by_caller()

/// A procedure that is given to another one is called with the context of that one.
call_with_context :: proc(f: ^proc() Int) Int ->
    return f()

/// Gives the allocator of the context an arena for the time of the procedure, as a scope does, and
/// gives back what a procedure that it calls saw.
with_arena :: proc(memory: []Byte) Int ->
    arena := Arena_Allocator { memory = memory, used = 5 }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    previous := context.allocator
    context.allocator = @allocator
    seen := used_deeper()
    context.allocator = previous
    return seen

main :: proc() Int ->
    failures := 0

    failures += check(str_to_c_str("the program starts with a general purpose allocator"), not (context.allocator.general_purpose == nil) and context.allocator.arena == nil)
    failures += check(str_to_c_str("a procedure sees no arena"), used_by_caller() == -1)

    piece, is_given := mu.allocate(context.allocator, 10)
    failures += check(str_to_c_str("it gives out memory"), is_given and length_of(piece) == 10)
    failures += check(str_to_c_str("and counts it"), context.allocator.general_purpose.allocation_count == 1)
    mu.deallocate(context.allocator, piece)

    memory := make([]Byte, 16)
    previous := context.allocator
    failures += check(str_to_c_str("a procedure sees the allocator that the caller set"), with_arena(memory) == 5)
    failures += check(str_to_c_str("the caller has the allocator back"), context.allocator == previous)

    arena := Arena_Allocator { memory = memory, used = 7 }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    context.allocator = @allocator
    failures += check(str_to_c_str("the allocator is passed down a call"), used_deeper() == 7)
    f := used_by_caller
    failures += check(str_to_c_str("and through a pointer to a procedure"), call_with_context(f) == 7)
    from_arena, is_from_arena := mu.allocate(context.allocator, 4)
    failures += check(str_to_c_str("an arena gives out memory in the same way"), is_from_arena and length_of(from_arena) == 4 and arena.used == 12)
    context.allocator = previous

    destroy(memory)
    return failures
