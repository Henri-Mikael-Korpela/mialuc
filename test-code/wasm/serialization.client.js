// A Str is returned as the address of its bytes and their count, which Str() reads.
const encoded = Str(encode_person());
console.log("Output:", encoded);

// What was encoded is JSON that JavaScript can read.
console.log("Name and age:", JSON.parse(encoded).firstName, JSON.parse(encoded).age);
