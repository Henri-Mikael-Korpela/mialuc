// A parameter can have a default value, as in step: Int = 10, and a call can give an argument by
// the name of its parameter, as in weigh(1, bonus = 5). A parameter that no argument is for takes
// its default value.
console.log("Only the first argument, 1 + 20 + 300:", only_first());
console.log("A name for the last, 1 + 20 + 15:", by_name());
console.log("Names in another order, 1 + 4 + 15:", other_order());
console.log("Calls as arguments, 321 + 20 + 960:", nested());
console.log("Evaluated in the order of the parameters, 1 + 2 + 6:", in_order_of_parameters());
console.log("Float, string and byte defaults, 50 + 500 + 70000:", kinds_of_default());
console.log("A bool and an enum member by name, 70550 + 3000000:", kinds_by_name());
console.log("A string by name, 50 + 100 + 70000:", string_by_name());
console.log("A group, a name picks the square, 3 * 3 * 2:", group_square());
console.log("A group, a name picks the rectangle, 3 * 4:", group_rectangle());
console.log("A group, a default is taken, 3 * 3:", group_default());
console.log("A polymorphic procedure, 6 + 11 * 100:", polymorphic());
console.log("A pointer to a procedure, 1 + 4 + 9:", through_pointer());
