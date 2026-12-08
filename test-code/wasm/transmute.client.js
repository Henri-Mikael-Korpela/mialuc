// A `Str` and an array slice of bytes are both an address and a number of bytes, so the transmute of
// a string to `[]Byte` is no work at all, and the numbers that JavaScript gets are those of the bytes
// of the UTF-8 of the text.
console.log("Bytes of Hello, world!, 13n:", ascii_length());
console.log("Bytes and characters of an e with an accent, h and ! around it, 4 bytes and 3 characters, 43n:", accented_length());
console.log("Sum of the bytes of abc, 97 + 98 + 99, 294n:", byte_sum());
console.log("The bytes are the text, 1:", bytes_are_text());
console.log("Bytes of an empty text, 0n:", empty_length());
console.log("A pointer transmuted to another pointer, 3n:", transmuted_count());
