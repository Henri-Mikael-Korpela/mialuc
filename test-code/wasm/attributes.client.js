// The structs of this program have attributes, which are metadata about their fields that the
// compiler checks. They are not in the module, so JavaScript sees only the values of the fields.
console.log("The sum of the numbers of a node, 1 + 3 + 4 + 5:", node_sum());
console.log("The text of the field that has two attributes:", JSON.stringify(Str(second_text())));
console.log("A field with an attribute in a polymorphic struct:", boxed(6n));
