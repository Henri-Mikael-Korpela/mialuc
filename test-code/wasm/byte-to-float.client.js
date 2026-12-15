// A Byte is made an F64 or an F32 with one cast, cast(F64)b, whose result is the number of the byte,
// from 0 to 255, exactly. Floats come back as plain numbers.
console.log("A Byte of 255 as an F64, and of 200 as an F32:", of_variable(), of_variable_f32());
console.log("200 * 3 / 4 with a cast of each byte, 150:", in_arithmetic());
console.log("An element of a slice, 20 * 0.5 = 10:", through_slice());
console.log("A field, 7 + 2 * 256 = 519:", of_field());
console.log("What a pointer points to, 33:", through_pointer());
