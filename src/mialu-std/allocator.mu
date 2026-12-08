/// Allocators: ways to give out memory in pieces. They work on every target, as they only use the
/// language itself. An allocator does not own its memory: the program gives it a buffer, which it
/// made, such as with `make`, or which is an array of a procedure, and gives the buffer back itself
/// when nothing uses the allocator any more.
package mu

/// `Arena_Allocator` is built in, as the hidden `context` of every procedure can use one, see
/// `Allocator`. It is an arena: memory that is given out from its start to its end, one piece after
/// the other, and that is given back all at once, with `arena_reset`, and never one piece at a
/// time. Giving out a piece is a few instructions, and nothing needs to remember the pieces, so it
/// suits memory that lives as long as one task, such as the answer to one request. It is made with
/// a struct literal of the memory that it gives out, which it does not own, and nothing of it given
/// out: `Arena_Allocator { memory = buffer, used = 0 }`. Its fields are `memory: []Byte`, the memory
/// that the pieces are given out of, and `used: Int`, how many bytes of the memory are given out,
/// from its start, which is where the next piece starts once it is rounded up to the alignment.

/// The alignment of the pieces that an arena gives out, in bytes. A piece starts at a multiple of
/// it from the start of the memory, which `make` gives at an address that is a multiple of it, so
/// that a piece can hold values of any type.
ARENA_ALIGNMENT_BYTES :: 8

/// `Allocator` is built in. It is what `context.allocator` points to, and what every allocator starts
/// with: `allocate: ^proc(^Allocator, Int) ([]Byte, Bool)`, which gives out that many bytes that are
/// zero, and `deallocate: ^proc(^Allocator, []Byte)`, which gives a piece back. A pointer to a struct
/// whose first field is an `Allocator` is accepted as a `^Allocator`, so a program can make allocators
/// of its own, whose procedures get their struct back with `transmute`. A program starts with a
/// general purpose allocator.
///
/// Gives out `size` bytes of `allocator`, which are zero, and whether it could. An allocator that is
/// nil gives no bytes and `false`.
allocate :: proc(allocator: ^Allocator, size: Int) ([]Byte, Bool) ->
    if not (allocator == nil) ->
        procedure := allocator.allocate
        piece, is_given := procedure(allocator, size)
        return piece, is_given
    none: []Byte
    return none, false

/// Gives `offset` rounded up to the next multiple of the alignment of an arena.
arena_aligned :: proc(offset: Int) Int ->
    return (offset + ARENA_ALIGNMENT_BYTES - 1) / ARENA_ALIGNMENT_BYTES * ARENA_ALIGNMENT_BYTES

/// Gives out `size` bytes of `arena`, which are zero, at the next multiple of the alignment, and
/// whether there was room for them. When there is no room, or `size` is below zero, the bytes are
/// none and the arena is as it was. The bytes are good until the arena is reset, or its memory is
/// given back.
arena_allocate :: proc(arena: ^Arena_Allocator, size: Int) ([]Byte, Bool) ->
    start := arena_aligned(arena.used)
    if size < 0 or start > length_of(arena.memory) - size ->
        return arena.memory[0:0], false
    piece := arena.memory[start:start + size]
    // The memory may have been given out before the arena was reset, so it is made zero, which is
    // what `make` gives too.
    for i in 0..<size ->
        piece[i] = 0
    arena.used = start + size
    return piece, true

/// Gives the number of bytes that `arena` can still give out in one piece.
arena_remaining :: proc(arena: ^Arena_Allocator) Int ->
    start := arena_aligned(arena.used)
    if start > length_of(arena.memory) ->
        return 0
    return length_of(arena.memory) - start

/// Gives back everything that `arena` gave out, so that the memory is given out again from its
/// start. What was given out must not be used any more.
arena_reset :: proc(arena: ^Arena_Allocator) ->
    arena.used = 0

/// Gives back `piece`, which `allocate` of the same allocator gave out, as the allocator does it.
deallocate :: proc(allocator: ^Allocator, piece: []Byte) ->
    if not (allocator == nil) ->
        procedure := allocator.deallocate
        procedure(allocator, piece)

/// `General_Purpose_Allocator` is built in. It is an allocator without memory of its own: each piece is
/// memory that the system gives, as `malloc` of C does, so it grows as long as the system has memory,
/// and each piece is given back on its own with `destroy`, as `free` does. It counts the pieces that it
/// gave out. It is made with `General_Purpose_Allocator { allocation_count = 0 }`, and an arena and it are
/// given their `allocator` field by the compiler.
///
/// Gives out `size` bytes, which are zero, and whether it could. The bytes are good until `destroy`
/// gives them back, which the caller does once. A `size` below zero gives no bytes and `false`, and
/// memory that the system does not give stops the program, as `make` does.
general_purpose_allocate :: proc(allocator: ^General_Purpose_Allocator, size: Int) ([]Byte, Bool) ->
    if size < 0 ->
        none: []Byte
        return none, false
    piece := make([]Byte, size)
    allocator.allocation_count += 1
    return piece, true

/// The procedures of the `Allocator` of an arena. It keeps every piece until it is reset.
arena_allocator_allocate :: proc(allocator: ^Allocator, size: Int) ([]Byte, Bool) ->
    piece, is_given := arena_allocate(transmute(^Arena_Allocator)allocator, size)
    return piece, is_given

arena_allocator_deallocate :: proc(allocator: ^Allocator, piece: []Byte) ->
    return

/// The procedures of the `Allocator` of a general purpose allocator.
general_purpose_allocator_allocate :: proc(allocator: ^Allocator, size: Int) ([]Byte, Bool) ->
    piece, is_given := general_purpose_allocate(transmute(^General_Purpose_Allocator)allocator, size)
    return piece, is_given

general_purpose_allocator_deallocate :: proc(allocator: ^Allocator, piece: []Byte) ->
    destroy(piece)

/// A piece of memory that the compiler hands to `allocator_release`, which it can only point to.
Allocator_Piece :: struct ->
    bytes: []Byte

/// What `make` with an allocator and a dynamic array of one call: the address of `size` bytes of
/// `allocator`, or nil for none. The program stops when they cannot be given.
allocator_address :: proc(allocator: ^Allocator, size: Int) ^Byte ->
    if size == 0 ->
        return nil
    procedure := allocator.allocate
    piece, is_given := procedure(allocator, size)
    if not is_given ->
        none: []Byte
        return @none[0]
    return @piece[0]

/// What a dynamic array of an allocator calls to give back the memory of its elements.
allocator_release :: proc(allocator: ^Allocator, piece: ^Allocator_Piece) ->
    // An empty dynamic array has no memory that was given out.
    if length_of(piece.bytes) == 0 ->
        return
    procedure := allocator.deallocate
    procedure(allocator, piece.bytes)
