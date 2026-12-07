// What JavaScript calls has no context to give: the exported functions give the procedures the
// context of the program, so the parameters are the ones that the source writes, and the program
// starts with a general purpose allocator.
console.log("The caller uses no arena, -1n:", used_by_caller());
console.log("A procedure that is called by another sees the same, -1n:", used_deeper());
console.log("The allocator that a procedure sets is seen by the procedures that it calls, 3 * 10 + 1, 31n:", with_arena(3));
console.log("Through a pointer to a procedure, 4 + 5, 9n:", through_pointer(4, 5));
console.log("The program starts with a general purpose allocator, 1n:", allocate_default(10n));
console.log("It is the same one in the next call, 2n:", allocate_default(10n));
