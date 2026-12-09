// The foreign procedures of the example. A C_Bool is one byte in the memory of the module, so the
// array that fill_alternating gets is the bytes of a Uint8Array. An `Int` arrives as a BigInt, and a
// boolean that a function returns is the C_Bool that it gives.
const imports = {
    functions: {
        fill_alternating: (address, count) => {
            const flags = new Uint8Array(instance.exports.memory.buffer, address, Number(count));
            for (let i = 0; i < flags.length; i += 1) {
                flags[i] = i % 2 === 0 ? 1 : 0;
            }
        },
        is_even: (number) => number % 2n === 0n,
    },
};
