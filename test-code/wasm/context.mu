// The context: every procedure of the language has a hidden first parameter, the pointer to a
// `Context`, which the keyword `context` is a use of, so a procedure reads `context.allocator`, the
// allocator that its caller is using, which is a general purpose one until the program changes it. A
// call of a procedure passes the context of the caller on to it, also through a pointer to a
// procedure. JavaScript calls the exported procedures with the parameters that the source writes and
// no context: what is exported under the name of a procedure is a function that gives the procedure
// the context of the program, whose allocator is a general purpose one, and then the parameters that it was given.

package context_use

import "mu:allocator"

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
/// gives back what a procedure that it calls saw, and then what is seen after.
with_arena :: proc(used: Int) Int ->
    memory := [4]Byte { 0, 0, 0, 0 }
    arena := Arena_Allocator { memory = memory[:], used = used }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    previous := context.allocator
    context.allocator = @allocator
    seen := used_deeper()
    context.allocator = previous
    return seen * 10 + used_by_caller() * -1

/// The same through a pointer to a procedure, and with a parameter of the source in the middle.
through_pointer :: proc(first: Int, second: Int) Int ->
    memory := [4]Byte { 0, 0, 0, 0 }
    arena := Arena_Allocator { memory = memory[:], used = first + second }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    previous := context.allocator
    context.allocator = @allocator
    f := used_by_caller
    result := call_with_context(f)
    context.allocator = previous
    return result

/// Allocates a piece with the allocator of the context, which is the general purpose one of the
/// program, and gives how many pieces it gave out so far.
allocate_default :: proc(size: Int) Int ->
    piece, is_given := mu.allocate(context.allocator, size)
    if not is_given or not (length_of(piece) == size) ->
        return -1
    mu.deallocate(context.allocator, piece)
    return context.allocator.general_purpose.allocation_count
