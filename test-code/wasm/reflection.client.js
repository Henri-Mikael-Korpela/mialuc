// `type_info_of(Color)` gathers information about the type `Color` while the program is compiled.
// For an enum it is an `Enum_Type_Info`, a struct object with the `name` of the enum, and its
// `members`, an array of `Enum_Member_Type_Info` objects, which each have the `name` of a member and
// its `value`, the number that JavaScript sees (a BigInt). The array is in the data of the module, so
// it is a constant of the program, and `length_of` gives its length when the program is compiled.
// A procedure that returns a Str gives an array of the address and the length, that `Str` reads.
console.log("Members of Color, Weekday and of Color in a variable, 3, 5 and 3:",
    get_enum_members_count(), members_of_another_enum(), members_in_a_variable());

// The elements of the members are read with an index, and with a for statement.
console.log("The number of the member at index 2 and the name of the one at 1, 2n and GREEN:",
    member_number(2n), Str(member_name(1n)));
console.log("Numbers of Color and of Weekday added, 0 + 1 + 2 and 0 + 1 + 2 + 3 + 4:",
    sum_of_numbers(), sum_of_weekday_numbers());
console.log("The name of the last Weekday member:", Str(name_of_last_member()));

// The name of the enum, read from the information directly and from a global variable.
console.log("Names of the enums:", Str(enum_name()), Str(enum_name_in_a_global()));

// An index outside of the members traps, like any other array.
try {
    member_number(3n);
} catch (error) {
    console.log("Index 3 of three members:", `${error.name}: ${error.message}`);
}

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
