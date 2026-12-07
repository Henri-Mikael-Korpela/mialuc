// The context: every procedure of the language has a hidden first parameter, the pointer to a
// `Context`, which the keyword `context` is a use of, so a procedure reads `context.allocator`, the
// allocator that its caller is using, which is an `Arena_Allocator` that the program can change. A
// call of a procedure passes the context of the caller on to it, also through a pointer to a
// procedure, and a call of a foreign procedure passes nothing, as C has no context. The output is
// plain ASCII, and the exit code of the program is the number of checks that failed, so 0 means
// that all of them passed.

package context_use

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

/// Prints `label` and gives 0 when `holds`, and 1 when it does not, with a line that says so.
check :: proc(label: C_Str, holds: Bool) Int ->
    puts(label)
    if holds ->
        return 0
    puts(str_to_c_str("    FAILED"))
    return 1

/// How many bytes of the allocator that the caller is using are given out, or -1 when it has none.
used_by_caller :: proc() Int ->
    if context.allocator == nil ->
        return -1
    return context.allocator.used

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
    previous := context.allocator
    context.allocator = @arena
    seen := used_deeper()
    context.allocator = previous
    return seen

main :: proc() Int ->
    failures := 0

    failures += check(str_to_c_str("the program starts with no allocator"), context.allocator == nil)
    failures += check(str_to_c_str("a procedure sees it too"), used_by_caller() == -1)

    memory := make([]Byte, 16)
    failures += check(str_to_c_str("a procedure sees the allocator that the caller set"), with_arena(memory) == 5)
    failures += check(str_to_c_str("the caller has the allocator back"), context.allocator == nil)

    arena := Arena_Allocator { memory = memory[0:0], used = 7 }
    context.allocator = @arena
    failures += check(str_to_c_str("the allocator is passed down a call"), used_deeper() == 7)
    f := used_by_caller
    failures += check(str_to_c_str("and through a pointer to a procedure"), call_with_context(f) == 7)
    context.allocator = nil

    destroy(memory)
    return failures
