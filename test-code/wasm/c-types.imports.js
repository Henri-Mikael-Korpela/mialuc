// The foreign procedures of the example. Each gets the address of an array in the memory of the
// module, and the number of its elements. An `Int` arrives as a BigInt.
const imports = {
    functions: {
        squares: (address, count) => {
            const values = new Int32Array(instance.exports.memory.buffer, address, Number(count));
            for (let i = 0; i < values.length; i += 1) {
                values[i] = i * i;
            }
        },
        halves: (address, count) => {
            const values = new Float32Array(instance.exports.memory.buffer, address, Number(count));
            for (let i = 0; i < values.length; i += 1) {
                values[i] = i / 2;
            }
        },
    },
};
