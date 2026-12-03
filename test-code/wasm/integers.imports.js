const imports = {
    functions: {
        // An I32 arrives as a plain number and is returned as one, where an Int is a BigInt.
        average: (a, b) => (a + b) / 2 | 0,
        // An I64 arrives as a BigInt and is returned as one, like an Int.
        double: (n) => n * 2n,
        // A U32 arrives as a number, which is negative above 2147483647, and is returned as one, where
        // WebAssembly takes any number and keeps its 32 bits.
        halve: (n) => (n >>> 0) / 2,
    },
};
