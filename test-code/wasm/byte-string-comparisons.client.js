// Bytes are compared with a string whose characters are ASCII, with == and not=.
console.log("The two bytes at 0 are if, and those at 2 are not:", Boolean(is_if_at(0)),
    Boolean(is_if_at(2)));
console.log("The two bytes at 2 are not the keyword, and those at 0 are:",
    Boolean(is_not_keyword_at(2)), Boolean(is_not_keyword_at(0)));
console.log("Only a slice of two bytes is if:", Boolean(is_if_between(0, 2)),
    Boolean(is_if_between(0, 1)), Boolean(is_if_between(0, 3)));
console.log("Only a slice without bytes is empty:", Boolean(is_empty_between(2, 2)),
    Boolean(is_empty_between(2, 3)));
console.log("The last two bytes are the end of a line:", Boolean(ends_with_line_end()));
console.log("An array is if, and then of:", Boolean(is_array_changed()));
console.log("A dynamic array matches 3 times:", count_dynamic_matches());
