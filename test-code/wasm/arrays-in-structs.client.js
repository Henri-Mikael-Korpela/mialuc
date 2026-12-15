// A field of a struct can be an array with a length, as in cells: [4]Int. Its elements are in the
// struct, so the struct is kept in memory and a copy of it has elements of its own.
console.log("A struct of nothing has zero elements:", default_is_zero());
console.log("Elements of a field are assigned, 5 + 7 + 100:", element_assignment());
console.log("An array literal gives a field its elements, 1 * 1000 + 4 * 100 + 3 * 10 + 9:",
    literal_fields());
console.log("A copy has elements of its own, 11 and 22:", copy_is_independent());
console.log("A struct is passed with its array, 1 + 2 + 3 + 4:", pass_to_procedure());
console.log("A pointer reaches the elements, 2 + 40:", through_pointer());
console.log("Length 4 and 2 of a slice, 1000 * 4 + 100 * 2 + 70 + 7:", length_and_slice());
console.log("A struct in a struct, in an array, 8 * 10 + 9:", nested_and_in_array());
console.log("An index below the length is fine:", index_out_of_range(3n));
try {
    index_out_of_range(4n);
} catch (error) {
    console.log("An index that is not below the length traps:", error instanceof WebAssembly.RuntimeError);
}
