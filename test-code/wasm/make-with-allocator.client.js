console.log("Elements of an arena, 56n:", from_arena());
console.log("Elements of the heap, 13n:", from_general_purpose());
try {
    too_large();
    console.log("An arena without room traps: no");
} catch (error) {
    console.log("An arena without room traps: yes");
}
console.log("An allocator of the program's own, 3 + 20 + 19, 42n:", own_allocator());
