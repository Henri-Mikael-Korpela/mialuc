// The properties of `functions` have the names that `link_name` gives, not the names that the
// procedures have in the program. A Str arrives as the address of its bytes in the memory of the
// program and their count, and an Int as a BigInt.
const imports = {
    functions: {
        log: (address, length) => {
            console.log(Str(address, length));
        },
        logNumber: (number) => {
            console.log("number:", number.toString());
        },
    },
};
