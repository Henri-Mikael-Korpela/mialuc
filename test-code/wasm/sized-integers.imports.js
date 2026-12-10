// The foreign procedures of the example. `fill_header` writes the fields of a `Header` where C
// would have them, with the lowest byte of each number first, as WebAssembly has them.
const imports = {
    functions: {
        fill_header: (address) => {
            const view = new DataView(instance.exports.memory.buffer, address, 12);
            view.setUint8(0, 1);
            view.setUint16(2, 515, true);
            view.setUint32(4, 4000000000, true);
            view.setInt16(8, -2, true);
            view.setInt8(10, -9);
        },
        as_u8: (number) => Number(number),
    },
};
