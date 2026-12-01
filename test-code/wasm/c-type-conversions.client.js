console.log("2147483647 is a C_Int:", int_of(2147483647n, -1));
console.log("-2147483648 is a C_Int:", int_of(-2147483648n, -1));
console.log("2147483648 and -2147483649 are not:", int_of(2147483648n, -1),
    int_of(-2147483649n, -1));
console.log("4294967296, whose low 32 bits are 0, is not:", int_of(4294967296n, -1));
console.log("4294967295 is a C_UInt:", unsigned_of(4294967295n, 7) >>> 0);
console.log("4294967296 and the largest U64 are not:", unsigned_of(4294967296n, 7),
    unsigned_of(18446744073709551615n, 7));
console.log("0.1 is rounded to a C_Float:", float_of(0.1, -1));
console.log("4e38 is not a C_Float:", float_of(4e38, -1));
console.log("Infinity and NaN are:", float_of(-Infinity, -1), float_of(NaN, -1));
console.log("The values that are rejected are 0:", rejected_values());
console.log("The 5 checks at the limits of C_Float hold:", limits_of_floats());
console.log("The 5 conversions that always fit are right:", always_fit());
