// Arithmetic on Int, which come back as BigInt.
console.log("Addition:", add_foo());
console.log("Addition assignment:", add_assign_foo());
console.log("Subtraction:", subtract_foo());
console.log("Subtraction assignment:", subtract_assign_foo());
console.log("Multiplication:", multiply_foo());
console.log("Multiplication assignment:", multiply_assign_foo());
console.log("Division:", divide_foo());
console.log("Division assignment:", divide_assign_foo());
// Multiplication binds tighter than addition, so this is 2 + (3 * 4).
console.log("Precedence:", precedence_foo());
// Division binds tighter than subtraction, so this is 20 - (12 / 4).
console.log("Precedence of division:", precedence_division_foo());
// Parentheses group in another order than the precedence: (2 + 3) * 4, 10 - (4 - 1) and
// 100 / (20 / 4).
console.log("Grouping:", grouping_foo());
console.log("Grouping from the right:", grouping_right_foo());
console.log("Grouping of division:", grouping_division_foo());
// ((7 + 3) * (7 - 3) - 3) * 2
console.log("Nested grouping, for 7 and 3:", grouping_nested_foo(7n, 3n));
console.log("Grouping that changes nothing:", grouping_redundant_foo());
console.log("Grouping in a constant:", grouping_constant_foo());
