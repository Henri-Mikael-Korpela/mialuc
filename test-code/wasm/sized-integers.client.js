console.log("127 + 1 as I8 is -128:", wrap_add(127, 1));
console.log("200 * 2 as U8 is 144:", wrap_multiply(200, 2));
console.log("-100 / 7 as I16 is -14:", wrap_divide(-100, 7));
console.log("An argument of 300 for an I8 is 44:", wrap_add(300, 0));
console.log("255 * 1000000 - 1 * 1000 - 128 is 254998872:", compound());
console.log("The fields that are wrong after JavaScript wrote them:", read_header());
console.log("The fields of three colors of 3 bytes:", colors());
console.log("The sum of four I16 values is -2:", sum_of_shorts());
console.log("Two arrays of I16 are equal, 1:", equal_arrays());
console.log("1 + 65535 + 7 - 3 + 9 + 4 + 0 is 65553:", through_pointers());
console.log("The 300 that JavaScript returns as a U8 is 44:", from_javascript(300));
console.log("int_to_i8(-128) is:", converted(-128));
try {
    converted(128);
} catch (error) {
    console.log("int_to_i8(128) stops the program.");
}
