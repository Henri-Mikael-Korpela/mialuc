// The reflection of structs is done while the program is compiled, so the module has no information
// about the types: a loop over the member IDs is a copy of its block for each field. Each export is
// printed with the result that the language gives.
console.log("The sum of the integers, 6:", sum_of_the_integers());
console.log("A digit for the type of each field, 12345:", kinds_of_the_fields());
console.log("The numbers of fields, 5 and 2:", fields_of_an_item(), fields_of_a_point());
console.log("A copy and a changed copy are equal, 1 and 0:",
    Number(a_copy_is_equal()), Number(a_changed_copy_is_equal()));
console.log("The sum after scaling the id, 15:", sum_after_scaling());
console.log("The sum and the length of the title after a reset, 0:",
    sum_and_title_length_after_a_reset());
console.log("The sum of a pair, 42:", sum_of_a_pair());
console.log("The names of the structs:", Str(item_name()), Str(pair_name()));
