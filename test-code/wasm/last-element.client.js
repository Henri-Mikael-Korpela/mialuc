// Each procedure returns a number, which is printed with the number that the language gives.
console.log("of_array, 9:", of_array());
console.log("of_slice, 345:", of_slice());
console.log("of_dynamic_array, 46:", of_dynamic_array());
console.log("of_made_elements, 42:", of_made_elements());
console.log("of_numbers_of_other_sizes, 29932:", of_numbers_of_other_sizes());
console.log("of_other_elements, 811:", of_other_elements());
console.log("of_strings_and_structs, 5539:", of_strings_and_structs());
console.log("argument_evaluated_once, 31:", argument_evaluated_once());
console.log("as_argument, 42:", as_argument());
console.log("of_nothing with two elements, 2:", of_nothing(2n));
try {
    of_nothing(0n);
    console.log("of_nothing did not trap");
} catch (error) {
    console.log("No elements traps:", error.message);
}
