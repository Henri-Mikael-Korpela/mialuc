#ifndef MIALU_H_AST
#define MIALU_H_AST

#include <stdbool.h>
#include <stdint.h>

#include <mialu/array_slice.h>
#include <mialu/static_assert.h>
#include <mialu/str.h>

// Alphabetical, because nothing depends on the order.
typedef enum {
    AST_NODE_TYPE_ADDITION,
    AST_NODE_TYPE_ADDITION_ASSIGNMENT,
    AST_NODE_TYPE_ADDRESS_OF,
    AST_NODE_TYPE_AND,
    AST_NODE_TYPE_ARRAY_LITERAL,
    AST_NODE_TYPE_ARRAY_TYPE,
    AST_NODE_TYPE_ASSIGNMENT,
    AST_NODE_TYPE_ATTRIBUTE,
    AST_NODE_TYPE_ATTRIBUTE_TYPE,
    AST_NODE_TYPE_ATTRIBUTE_USE,
    AST_NODE_TYPE_BITWISE_AND,
    AST_NODE_TYPE_BITWISE_AND_NOT,
    AST_NODE_TYPE_BITWISE_OR,
    AST_NODE_TYPE_BITWISE_XOR,
    AST_NODE_TYPE_BLOCK,
    AST_NODE_TYPE_BOOL_LITERAL,
    AST_NODE_TYPE_BREAK_STATEMENT,
    AST_NODE_TYPE_CALL,
    AST_NODE_TYPE_CALL_STATEMENT,
    AST_NODE_TYPE_CAST,
    AST_NODE_TYPE_COMPARISON,
    AST_NODE_TYPE_CONCATENATION,
    AST_NODE_TYPE_CONSTANT_DEFINITION,
    AST_NODE_TYPE_CONTINUE_STATEMENT,
    AST_NODE_TYPE_DEFER_STATEMENT,
    AST_NODE_TYPE_DEREFERENCE,
    AST_NODE_TYPE_DIVISION,
    AST_NODE_TYPE_DIVISION_ASSIGNMENT,
    AST_NODE_TYPE_ENUM_LITERAL,
    AST_NODE_TYPE_ENUM_MEMBER,
    AST_NODE_TYPE_ENUM_TYPE,
    AST_NODE_TYPE_FIELD,
    AST_NODE_TYPE_FIELD_ACCESS,
    AST_NODE_TYPE_FIELD_INITIALIZER,
    AST_NODE_TYPE_FLOAT_LITERAL,
    AST_NODE_TYPE_FOR_STATEMENT,
    AST_NODE_TYPE_FOREIGN_BODY,
    AST_NODE_TYPE_FOREIGN_IMPORT,
    AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION,
    AST_NODE_TYPE_IDENTIFIER,
    AST_NODE_TYPE_IF_STATEMENT,
    AST_NODE_TYPE_IMPORT,
    AST_NODE_TYPE_INTEGER_LITERAL,
    AST_NODE_TYPE_LABEL,
    AST_NODE_TYPE_LABELED_STATEMENT,
    AST_NODE_TYPE_LINK_NAME,
    AST_NODE_TYPE_LOOP_STATEMENT,
    AST_NODE_TYPE_MATCH_CASE,
    AST_NODE_TYPE_MATCH_STATEMENT,
    AST_NODE_TYPE_MEMBER_ACCESS,
    AST_NODE_TYPE_MODULE,
    AST_NODE_TYPE_MODULO,
    AST_NODE_TYPE_MULTIPLICATION,
    AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT,
    AST_NODE_TYPE_NAMED_ARGUMENT,
    AST_NODE_TYPE_NIL_LITERAL,
    AST_NODE_TYPE_NOT,
    AST_NODE_TYPE_OR,
    AST_NODE_TYPE_PARAMETER,
    AST_NODE_TYPE_POINTER_TYPE,
    AST_NODE_TYPE_PROCEDURE,
    AST_NODE_TYPE_PROCEDURE_GROUP,
    AST_NODE_TYPE_PROCEDURE_TYPE,
    AST_NODE_TYPE_RANGE,
    AST_NODE_TYPE_REMAINDER,
    AST_NODE_TYPE_RETURN_STATEMENT,
    AST_NODE_TYPE_RUNE_LITERAL,
    AST_NODE_TYPE_SCOPE_STATEMENT,
    AST_NODE_TYPE_SHIFT_LEFT,
    AST_NODE_TYPE_SHIFT_RIGHT,
    AST_NODE_TYPE_SLICE,
    AST_NODE_TYPE_STRING_LITERAL,
    AST_NODE_TYPE_STRUCT_LITERAL,
    AST_NODE_TYPE_STRUCT_TYPE,
    AST_NODE_TYPE_SUBSCRIPT,
    AST_NODE_TYPE_SUBTRACTION,
    AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT,
    AST_NODE_TYPE_TRANSMUTE,
    AST_NODE_TYPE_TYPE_INFO_OF,
    AST_NODE_TYPE_TYPE_NAME,
    AST_NODE_TYPE_TYPE_OF,
    AST_NODE_TYPE_UNION_CASE,
    AST_NODE_TYPE_UNION_MATCH,
    AST_NODE_TYPE_VARIABLE_DEFINITION,
} Ast_Node_Type;

/**
 * The `result_count` of the `AST_NODE_TYPE_IDENTIFIER` that the parser gives every call inside a
 * procedure as its first argument, the use of `context`, which tells it from a use that the source
 * wrote, as a call of a procedure that has no context has it taken out.
 */
enum {
    AST_CONTEXT_ARGUMENT_MARK = 1,
};

/**
 * The `result_count` of the `AST_NODE_TYPE_STRING_LITERAL` that the specialization gives a call of
 * `type_member_get_attr` as its first argument, the name of a field that does not have the
 * attribute that the call asks for. The second argument is then the name of the attribute. It is an
 * error when the call is still code once the blocks that are left out are gone.
 */
enum {
    AST_ATTRIBUTE_MISSING_MARK = 1,
};

// Alphabetical, because nothing depends on the order.
typedef enum {
    AST_COMPARISON_OPERATOR_EQUAL,
    AST_COMPARISON_OPERATOR_GREATER,
    AST_COMPARISON_OPERATOR_GREATER_EQUAL,
    AST_COMPARISON_OPERATOR_LESS,
    AST_COMPARISON_OPERATOR_LESS_EQUAL,
    AST_COMPARISON_OPERATOR_NOT_EQUAL,
} Ast_Comparison_Operator;

// The language that the code of a foreign procedure is in, and so who provides it. Alphabetical,
// because nothing depends on the order.
typedef enum {
    /**
     * JavaScript, for the WebAssembly target:
     * `foreign js ->`.
     */
    AST_FOREIGN_TARGET_JS,
    /**
     * The C library of the platform, for the native targets:
     * `foreign libc ->`.
     */
    AST_FOREIGN_TARGET_LIBC,
    /**
     * A library of the system, which a program names itself, for the native targets:
     * `import foreign kernel32 "system:Kernel32.lib"` and `foreign kernel32 ->`.
     */
    AST_FOREIGN_TARGET_SYSTEM,
} Ast_Foreign_Target;

// How the length of an array type is given. Alphabetical, because nothing depends on the order.
typedef enum {
    /**
     * A constant expression between the brackets that is not just an integer literal, such as a
     * name, as in `[SIZE]Int` and `[SIZE * 2]Int`.
     * The expression is the second child of the array type, after the type of the elements.
     * The analysis works the length out, and gives the type the kind `AST_ARRAY_LENGTH_FIXED` with
     * the length in the payload, so a target only meets this kind in a program that the analysis
     * did not accept.
     */
    AST_ARRAY_LENGTH_CONSTANT,
    /**
     * The keyword `dynamic` between the brackets, as in `[dynamic]Int`:
     * an array that grows when elements are appended to it, whose length is known only when the
     * program runs.
     * As a literal, `[dynamic]Int` is an empty one, and has no elements and no braces.
     */
    AST_ARRAY_LENGTH_DYNAMIC,
    /**
     * An integer literal between the brackets, as in `[5]Int`.
     * It is in the payload.
     */
    AST_ARRAY_LENGTH_FIXED,
    /**
     * The keyword `const` between the brackets, as in `[const]Int`:
     * the length is the number of elements of the array literal that the type is the start of.
     */
    AST_ARRAY_LENGTH_INFERRED,
    /**
     * Nothing between the brackets, as in `[]Int`.
     * That is not an array but an array slice, which views the elements of an array and knows its
     * length only when the program runs.
     */
    AST_ARRAY_LENGTH_OMITTED,
} Ast_Array_Length_Kind;

enum {
    /**
     * The most blocks that can be inside each other in a procedure, not counting the body of the
     * procedure.
     * The parser and the analysis keep the blocks that are open in a fixed array instead of
     * recursing, and a deeper nesting is rejected by the parser.
     */
    AST_BLOCK_DEPTH_MAX = 32,
    /**
     * The most type parameters that a struct has, `struct($K: type_id, $V: type_id)`.
     * The parser keeps them aside while it makes the struct, which comes after them, see
     * `AST_NODE_TYPE_CONSTANT_DEFINITION`.
     */
    AST_STRUCT_TYPE_PARAMETER_COUNT_MAX = 8,
};

/**
 * The position of a node in the node buffer. Nodes refer to each other by index instead of by
 * pointer, so the buffer can be allocated once and the indexes stay valid. An index is 32 bits,
 * which is far more nodes than a source file can have.
 */
typedef uint32_t Ast_Node_Index;

// Means "no node". It is not zero, because zero is the index of the first node.
static Ast_Node_Index const AST_NODE_INDEX_NONE = UINT32_MAX;

/**
 * One node of the syntax tree. The children of a node form a linked list: `first_child` is the
 * head, `next_sibling` of each child points at the following one, and `last_child` makes appending
 * a child a constant-time operation. Which children a node has depends on `node_type`:
 *
 * - `AST_NODE_TYPE_ADDITION`: two children, the left and the right operand, in that order.
 * - `AST_NODE_TYPE_ADDITION_ASSIGNMENT`: two children, the `AST_NODE_TYPE_IDENTIFIER` of the
 *   variable that gets the sum, or the `AST_NODE_TYPE_SUBSCRIPT` of the element that gets it, and
 *   the value that is added to it, in that order. It is a statement of a procedure body. The other
 *   assignments that are made with an operator, such as `-=`, have the same two children.
 * - `AST_NODE_TYPE_ADDRESS_OF`: one child, the operand whose address is taken, such as `x` in
 *   `@x`. It is an expression, whose value is a pointer to the operand. Like a subscript it is made
 *   after its child. Which operands have an address is for the target to tell: a variable, a field,
 *   an element of an array and what a pointer points to do.
 * - `AST_NODE_TYPE_AND`: two children, the left and the right operand, in that order. It is an
 *   expression of type `Bool` and the target requires both operands to be `Bool`. The right
 *   operand is only evaluated when the left one is `true`. It binds tighter than
 *   `AST_NODE_TYPE_OR` and looser than `AST_NODE_TYPE_NOT`.
 * - `AST_NODE_TYPE_ARRAY_LITERAL`: first the `AST_NODE_TYPE_ARRAY_TYPE` that starts the literal,
 *   whose length is not omitted, and then one child per element, in the order of the source, each
 *   one an expression. `[const]Int { 1, 2, 3 }` and `[3]Int { 1, 2, 3 }` are array literals. In
 *   `[3]Int { .. = 0 }`, whose `payload.array_literal.is_fill` is set, the only element is the value
 *   of every one of the elements that its length says, which is a number. The
 *   nodes of the elements come after the node of the type, so the nodes are in the order of the
 *   source. It is an expression, and it can be followed by subscripts.
 * - `AST_NODE_TYPE_ARRAY_TYPE`: one child, the type of the elements, which is an
 *   `AST_NODE_TYPE_TYPE_NAME` or an `AST_NODE_TYPE_POINTER_TYPE`. It is a type like
 *   `AST_NODE_TYPE_TYPE_NAME`, and is found wherever a type is: it is
 *   the type of a parameter or of a variable, or it starts an array literal. How the length is
 *   given, and the length when it is a fixed one, is in the payload.
 * - `AST_NODE_TYPE_ASSIGNMENT`: two children, the target and the value, in that order. It is a
 *   plain `=`. The target is an `AST_NODE_TYPE_IDENTIFIER`, an `AST_NODE_TYPE_FIELD_ACCESS`, an
 *   `AST_NODE_TYPE_SUBSCRIPT`, an `AST_NODE_TYPE_DEREFERENCE` or, for a range of elements, an
 *   `AST_NODE_TYPE_SLICE`. It is a statement of a procedure body.
 * - `AST_NODE_TYPE_ATTRIBUTE`: no children. One attribute of a definition, such as `static` in
 *   `#(static)`, with the name between the parentheses in the payload. Which names are attributes
 *   that the language has is for the analysis to tell, not the parser.
 * - `AST_NODE_TYPE_ATTRIBUTE_TYPE`: one `AST_NODE_TYPE_PARAMETER` for each parameter, which can be
 *   none. It is the `attr(name: Str)` of an attribute that the program defines, the value of an
 *   `AST_NODE_TYPE_CONSTANT_DEFINITION`. It is no value and no code: an attribute is information
 *   about what it is attached to.
 * - `AST_NODE_TYPE_ATTRIBUTE_USE`: one child for each argument, an expression, which the analysis
 *   checks is a constant of the type of its parameter. It attaches the attribute of the name in
 *   `payload.attribute.name`, as in `#(mu.json_attr_name("firstName"))`, to the field that it is a
 *   child of. The analysis binds it to the definition of the attribute.
 * - `AST_NODE_TYPE_BITWISE_AND`: two children, the left and the right operand of `&`, in that
 *   order. Like `AST_NODE_TYPE_BITWISE_OR`, with the bits that are set in both operands.
 * - `AST_NODE_TYPE_BITWISE_AND_NOT`: two children, the left and the right operand of `&~`, in
 *   that order. Like `AST_NODE_TYPE_BITWISE_OR`, with the bits that are set in the left operand
 *   and not in the right one.
 * - `AST_NODE_TYPE_BITWISE_OR`: two children, the left and the right operand of `|`, in that
 *   order. It is an expression, whose value has the bits that are set in either operand, of the
 *   type of the operands, which is an integer or an enum, see `ast_node_type_is_bitwise`.
 * - `AST_NODE_TYPE_BITWISE_XOR`: two children, the left and the right operand of `~`, in that
 *   order. Like `AST_NODE_TYPE_BITWISE_OR`, with the bits that are set in exactly one operand.
 * - `AST_NODE_TYPE_BLOCK`: one child per statement. It is the body of a branch of an
 *   `AST_NODE_TYPE_IF_STATEMENT`, of an `AST_NODE_TYPE_MATCH_CASE`, of a loop or of a scope
 *   statement, and it has its own scope: a variable defined in it cannot be used below it. Its
 *   payload has the end of the block, see below.
 * - `AST_NODE_TYPE_BOOL_LITERAL`: no children. It is `true` or `false`, which is in the payload.
 * - `AST_NODE_TYPE_BREAK_STATEMENT`: no children, or one `AST_NODE_TYPE_LABEL` when the statement
 *   names the statement to leave. Without a label it leaves the innermost loop or scope that it
 *   is in, which is an `AST_NODE_TYPE_FOR_STATEMENT`, an `AST_NODE_TYPE_LOOP_STATEMENT` or an
 *   `AST_NODE_TYPE_SCOPE_STATEMENT`, and the blocks of if statements are not among them. With a
 *   label it leaves the labeled statement with that label, which is a scope, a loop or an if
 *   statement. The word is in the payload. It is a statement of a procedure body.
 * - `AST_NODE_TYPE_CALL`: one child per argument, in the order of the source, each one an
 *   expression. It is a call of the procedure that the name in the payload stands for, which is a
 *   procedure, or a variable, a parameter or a global variable that holds a pointer to one, and an
 *   expression like the others. The node is made before its arguments. Whether it has a value
 *   depends on the procedure, which is for the target to tell. A call of the built-in `int_to_str`
 *   is the exception: the node that comes right after it in the node buffer, before its argument,
 *   is an `AST_NODE_TYPE_STRING_LITERAL` that is not the child of any node, where the analysis
 *   writes the text of the number, as it does for `AST_NODE_TYPE_CONCATENATION`, because the
 *   argument must be a constant and the call is a constant string. A call of the built-in `make`
 *   is the other exception: its first child is the type of what it makes, such as the
 *   `AST_NODE_TYPE_ARRAY_TYPE` of `[]Byte` in `make([]Byte, 16)`, which is not an expression, and
 *   the arguments follow it. A call of a polymorphic procedure that gives every parameter has a type
 *   as the argument of each type parameter of the type `type_id`, which is an
 *   `AST_NODE_TYPE_TYPE_NAME`, an `AST_NODE_TYPE_POINTER_TYPE` or an `AST_NODE_TYPE_ARRAY_TYPE`,
 *   see `ast_parameter_is_type`: a type that is a name is parsed as an `AST_NODE_TYPE_IDENTIFIER`,
 *   which the analysis makes the type name that it is.
 *   An argument can be an `AST_NODE_TYPE_NAMED_ARGUMENT`, which the specialization takes out
 *   again: it puts the arguments in the order of the parameters and gives the parameters that
 *   no argument is for the default values of the procedure, see `AST_NODE_TYPE_PARAMETER`, so the
 *   targets never meet one, nor a call with fewer arguments than the procedure has parameters.
 * - `AST_NODE_TYPE_CALL_STATEMENT`: one child, an `AST_NODE_TYPE_CALL` whose value, if it has
 *   one, is dropped. It is a statement of a procedure body.
 * - `AST_NODE_TYPE_CAST`: one child, the operand, as `b` in `cast(Int)b`. The name of the type that
 *   the value is converted to, `Int` there, is in the payload, which can also be the type of an
 *   array of bytes, as in `cast([4]Byte)r`, see `ast_cast_type_is_byte_array`, and which types a value can be
 *   converted between is for the target to tell. It is an expression. It binds like `@`, tighter
 *   than every operator, so `cast(Int)a + b` is `(cast(Int)a) + b`.
 * - `AST_NODE_TYPE_TRANSMUTE`: one child, the operand, as `s` in `transmute([]Byte)s`. It keeps the
 *   memory of the operand and gives it another type, so it is not a copy: the type is the text of
 *   a name or of an array slice, `[]Byte`, in the payload of a cast, and which types a value can
 *   be reinterpreted as is for the target to tell. It is an expression, and it binds like a cast.
 * - `AST_NODE_TYPE_COMPARISON`: two children, the left and the right operand, in that order. It is
 *   an expression of type `Bool` with the lowest precedence of the operators, so its operands are
 *   not comparisons. The operator is in the payload.
 * - `AST_NODE_TYPE_CONCATENATION`: two children, the left and the right operand, in that order, of
 *   `++`, which joins two texts into one string. One operand is a string and the other is a string
 *   or a rune, and both must be constants, so it is an expression whose value is known when the
 *   program is compiled. The node that comes right after it in the node buffer is an
 *   `AST_NODE_TYPE_STRING_LITERAL` that is not the child of any node: it is where the text of the
 *   result is, which the analysis writes there, so that the result is a string literal to the
 *   targets, as any other string that is a constant is. It is empty until then.
 * - `AST_NODE_TYPE_CONSTANT_DEFINITION`: the value that is bound to the name is the first child.
 *   It is an `AST_NODE_TYPE_PROCEDURE`, an `AST_NODE_TYPE_STRUCT_TYPE`, an
 *   `AST_NODE_TYPE_ENUM_TYPE`, an `AST_NODE_TYPE_ATTRIBUTE_TYPE`, the member of an enum, which is an `AST_NODE_TYPE_FIELD_ACCESS` of
 *   an `AST_NODE_TYPE_IDENTIFIER`, as in `DEFAULT :: Color.RED`, or any other expression, which the
 *   analysis checks is a constant, see `constant_evaluate`, such as `LIMIT :: 100` or
 *   `GREETING :: "Hello"`. A typed constant, `LIMIT : Byte : 100`, has a second child, its type,
 *   which comes after the value, so that the value is the first child of every definition. A
 *   polymorphic struct has its type parameters after the struct, each an
 *   `AST_NODE_TYPE_PARAMETER` of the type `type_id`, whose nodes come before the struct, see
 *   `ast_definition_is_polymorphic`.
 * - `AST_NODE_TYPE_CONTINUE_STATEMENT`: no children, or one `AST_NODE_TYPE_LABEL` when the
 *   statement names the loop to go on with. It ends the current pass of the innermost loop that it
 *   is in, or of the labeled loop, and goes on with the next one. The word is in the payload. It is
 *   a statement of a procedure body.
 * - `AST_NODE_TYPE_DEFER_STATEMENT`: one child, the statement that is deferred: an assignment, an
 *   `AST_NODE_TYPE_CALL_STATEMENT`, an if statement, a for statement, a loop statement, a scope
 *   statement or an `AST_NODE_TYPE_LABELED_STATEMENT`, which the parser takes as any statement and
 *   the analysis narrows down. The child does not run where the `defer` is, but each time the
 *   block that the `defer` is in is left after the `defer` was reached: at the end of the block,
 *   and at every `break`, `continue` and `return` below it that leaves the block. The deferred
 *   statements of a block run in the reverse order of their `defer`s. The node is made before its
 *   child, which comes right after it. The word `defer` is in the payload. It is a statement of a
 *   procedure body.
 * - `AST_NODE_TYPE_DEREFERENCE`: one child, the expression whose value is a pointer, such as `p`
 *   in `p^`. It is an expression, whose value is what the pointer points to, and it can be the
 *   target of an assignment. Like a subscript it is made after its child.
 * - `AST_NODE_TYPE_DIVISION`: two children, the dividend and the divisor, in that order.
 * - `AST_NODE_TYPE_DIVISION_ASSIGNMENT`: two children, the `AST_NODE_TYPE_IDENTIFIER` of the
 *   variable that is divided and gets the quotient, and the divisor, in that order. It is a
 *   statement of a procedure body.
 * - `AST_NODE_TYPE_ENUM_LITERAL`: no children. A member of an enum whose enum is not written, as
 *   in `.RED`, with the name of the member without the dot in the payload. The enum is the one
 *   that the place the literal is given to has, which is for the target to tell. It is an
 *   expression.
 * - `AST_NODE_TYPE_ENUM_MEMBER`: no children. One member of an enum, with its name in the payload.
 *   It is a child of an `AST_NODE_TYPE_ENUM_TYPE`.
 * - `AST_NODE_TYPE_ENUM_TYPE`: one `AST_NODE_TYPE_ENUM_MEMBER` for each member, in the order of the
 *   source, which is the order of their numbers, from zero. The name of the type of the numbers,
 *   such as `Int` in `enum Int ->`, is in the payload. It is always written, and which types an
 *   enum can have is for the target to tell. It is the value of an
 *   `AST_NODE_TYPE_CONSTANT_DEFINITION` that defines an enum.
 * - `AST_NODE_TYPE_FIELD`: the type of the field, which is an `AST_NODE_TYPE_TYPE_NAME`,
 *   an `AST_NODE_TYPE_POINTER_TYPE` or, for a field that is a struct of its own, an
 *   `AST_NODE_TYPE_STRUCT_TYPE`, and for a field of a case of a union match an
 *   `AST_NODE_TYPE_UNION_MATCH` after it. Last come the `AST_NODE_TYPE_ATTRIBUTE_USE` nodes of
 *   the attributes of the field, in the order of the source, whose nodes are made before the one of
 *   the type, as they are written before it. The name of the
 *   field is in the payload. It is a child of an `AST_NODE_TYPE_STRUCT_TYPE`, also when it is
 *   written inside a union match: the fields of the cases are children of the struct that the
 *   union match is in, in the order of the source, so every walk over the fields of a struct sees
 *   them without knowing about unions.
 * - `AST_NODE_TYPE_FIELD_ACCESS`: one child, the expression whose field is read, such as `p` in
 *   `p.age`, or `p^` in `p^.age`. The name of the field is in the payload. It is an expression,
 *   and it can be the target of an assignment. Like a subscript it is made after its child.
 * - `AST_NODE_TYPE_FIELD_INITIALIZER`: one child, the value of the field, which is an expression
 *   or, for a field that is a struct, an `AST_NODE_TYPE_STRUCT_LITERAL` without a name. The name of
 *   the field is in the payload. It is a child of an `AST_NODE_TYPE_STRUCT_LITERAL`.
 * - `AST_NODE_TYPE_FLOAT_LITERAL`: no children. A number with a fractional part, such as `3.14`,
 *   whose value is in the payload as a `double`, and which is negative for a signed literal such as
 *   `-0.5`, see `AST_NODE_TYPE_INTEGER_LITERAL`. Like an integer literal it is untyped, and
 *   becomes the floating point type that the place it is given to wants. It is an expression.
 * - `AST_NODE_TYPE_FOR_STATEMENT`: two children, an `AST_NODE_TYPE_RANGE` and the
 *   `AST_NODE_TYPE_BLOCK` that runs once for each number of the range, in that order. Instead of
 *   the range the first child can be an expression, the array or array slice that the block runs
 *   once for each element of. The name of the iterator is in the payload. The iterator is a
 *   variable of type `Int` that exists only in the block, and it cannot be assigned to. The nodes
 *   of the range come before the block, so the iterator is not in scope in the range. It is a
 *   statement of a procedure body.
 * - `AST_NODE_TYPE_LINK_NAME`: no children. The `#(link_name("printf"))` of a foreign procedure,
 *   the name that it has outside of the program, see `ast_procedure_symbol`. It is the only child of
 *   the `AST_NODE_TYPE_FOREIGN_BODY` of the procedure.
 * - `AST_NODE_TYPE_FOREIGN_BODY`: at most one child, an `AST_NODE_TYPE_LINK_NAME`. The `...` that takes the place of the statements of
 *   a procedure that is declared in a `foreign js ->`, `foreign libc ->` or `foreign name ->`
 *   block: its code is not in the program but is provided from outside. The target of the block is
 *   in the payload, and for a library of the system its text, such as `system:Kernel32.lib`, see
 *   `ast_procedure_foreign_library`. It is
 *   the only child after the parameters of such an `AST_NODE_TYPE_PROCEDURE`, see
 *   `ast_procedure_is_foreign`.
 * - `AST_NODE_TYPE_FOREIGN_IMPORT`: no children. `import foreign js "functions"`: the program
 *   gets the foreign procedures that its `foreign js ->` blocks declare from the JavaScript object
 *   that has the name between the quotes. `import foreign libc` is the same for the `foreign libc
 *   ->` blocks, which get theirs from the C library of the platform, so it names no object. The
 *   target and the name are in the payload, see `ast_foreign_import_name`.
 *   `import foreign kernel32 "system:Kernel32.lib"` gives a name to a library of the system, which
 *   the `foreign kernel32 ->` blocks declare their procedures from: the name is only known to the
 *   parser, which gives the text between the quotes to the node and to the procedures of the
 *   blocks, and it is the name that `ast_foreign_import_name` gives. It is a child of the
 *   `AST_NODE_TYPE_MODULE`, and not a definition: it has no name.
 * - `AST_NODE_TYPE_IMPORT`: no children. `import "mu:filesystem"`: the source file of another
 *   package, from the library of a vendor, whose definitions the program has too. The text between
 *   the quotes is in the payload, see `ast_import_path`. It is a child of the
 *   `AST_NODE_TYPE_MODULE` until the files are put together, which takes it out, so no later stage
 *   sees it, and it is not a definition: it has no name.
 * - `AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION`: a global variable, which is defined at file scope.
 *   Its children are one `AST_NODE_TYPE_ATTRIBUTE` for each attribute of its attribute list, in the
 *   order of the source, then the type, an `AST_NODE_TYPE_TYPE_NAME` or an
 *   `AST_NODE_TYPE_ARRAY_TYPE`, when the definition gives one, and last the initial value, which is
 *   an expression. The parser takes any expression there, and the analysis checks that it is known
 *   when the program is compiled: a constant, such as a literal or `LIMIT * 2`, or the information
 *   about a type, an `AST_NODE_TYPE_FIELD_ACCESS` of an `AST_NODE_TYPE_TYPE_INFO_OF`. The name is
 *   in the payload. It is a child of the `AST_NODE_TYPE_MODULE`, between the constant
 *   definitions.
 * - `AST_NODE_TYPE_IDENTIFIER`: no children. It is a use of a name, such as a parameter.
 * - `AST_NODE_TYPE_IF_STATEMENT`: a chain of `if`, any number of `else if` and an optional `else`,
 *   as the children in the order of the source: a condition, which is any expression (the target
 *   requires it to be a `Bool`), and the `AST_NODE_TYPE_BLOCK` that runs when it holds, for the
 *   `if` and for every `else if`, and then, when `has_else` is set in the payload, the last child
 *   is the `AST_NODE_TYPE_BLOCK` of the `else`.
 * - `AST_NODE_TYPE_INTEGER_LITERAL`: no children.
 * - `AST_NODE_TYPE_LABEL`: no children. The name of a label, without the `:` that it is written
 *   with, in the payload. It is the first child of an `AST_NODE_TYPE_SCOPE_STATEMENT` that has a
 *   label, which declares it, and the only child of an `AST_NODE_TYPE_BREAK_STATEMENT` that names
 *   one, which uses it. Labels are not names of variables, so the analysis does not bind them.
 * - `AST_NODE_TYPE_LABELED_STATEMENT`: one child, the `AST_NODE_TYPE_IF_STATEMENT`,
 *   `AST_NODE_TYPE_FOR_STATEMENT` or `AST_NODE_TYPE_LOOP_STATEMENT` that the label in the payload
 *   is given to, written `:name if ...` or `:name for ...`. It takes the place of that statement in
 *   its block, and the node of the statement comes right after it. A label of a scope statement is
 *   its child instead. It is a statement of a procedure body.
 * - `AST_NODE_TYPE_LOOP_STATEMENT`: an infinite loop, written `for ->`, or a loop with a condition,
 *   written `for condition ->`. The last child is the `AST_NODE_TYPE_BLOCK` that runs again and
 *   again until a `break` or a `return` leaves it. A loop with a condition has it as its first
 *   child, an expression that is tested before each pass, and the loop ends when it is false, so
 *   the block may not run at all. A `continue` goes back to the test. It is a statement of a
 *   procedure body.
 * - `AST_NODE_TYPE_MEMBER_ACCESS`: two children, the expression whose field is read, such as `p` in
 *   `p.{id}`, and the `AST_NODE_TYPE_IDENTIFIER` of the member ID between the braces. It is the
 *   field of the member ID, and an expression and a target of an assignment like
 *   `AST_NODE_TYPE_FIELD_ACCESS`, which the specialization makes it, see `specialize`, so a target
 *   never meets one. Like a subscript it is made after its children.
 * - `AST_NODE_TYPE_MATCH_CASE`: one case of an `AST_NODE_TYPE_MATCH_STATEMENT`, written
 *   `case pattern ->`. Its first child is the pattern, which is an expression or an
 *   `AST_NODE_TYPE_RANGE`, and the default case, `case ->`, has none. Then comes the
 *   `AST_NODE_TYPE_BLOCK` that runs when the pattern matches, which a case can leave out: a case
 *   without a block runs the block of the next case that has one, so that several patterns share
 *   one block. The parser makes sure that the last case of a match has a block and that no case
 *   comes after the default case. Whether a pattern is a constant of the type of the subject is
 *   for the target to tell. The word `case` is in the payload, so that an error can point at it.
 * - `AST_NODE_TYPE_MATCH_STATEMENT`: one `AST_NODE_TYPE_ATTRIBUTE` for each attribute of its
 *   attribute list, such as `partial` in `match #(partial) color ->`, then the subject, which is
 *   an expression, and then one `AST_NODE_TYPE_MATCH_CASE` for each case, at least one, in the
 *   order of the source. The subject is computed once, and the first case whose pattern it
 *   matches runs, or the default case when none does. The word `match` is in the payload. It is a
 *   statement of a procedure body.
 * - `AST_NODE_TYPE_MODULE`: the name of its package is in the payload, which is the name of the
 *   package definition that the source starts with and which has no node of its own. One child
 *   per top-level definition, which is an
 *   `AST_NODE_TYPE_CONSTANT_DEFINITION` or an `AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION`, and one
 *   per `import foreign`, which is an `AST_NODE_TYPE_FOREIGN_IMPORT`. A procedure that a
 *   `foreign js ->` block declares is a constant definition of the module like any other, so the
 *   block itself has no node. It is the root of the tree.
 * - `AST_NODE_TYPE_MODULO`: two children, the dividend and the divisor of `%`, in that order.
 *   It is an expression, whose value is what is left of the division that truncates, and its
 *   type is that of the operands, which are integers.
 * - `AST_NODE_TYPE_MULTIPLICATION`: two children, the left and the right operand, in that order.
 * - `AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT`: two children, the `AST_NODE_TYPE_IDENTIFIER` of the
 *   variable that gets the product, and the factor that it is multiplied by, in that order. It
 *   is a statement of a procedure body.
 * - `AST_NODE_TYPE_NIL_LITERAL`: no children. `nil`, the null pointer, which is a pointer of
 *   whatever pointer type the place that it is given to has.
 * - `AST_NODE_TYPE_NAMED_ARGUMENT`: one child, the value, as in `color = red`. The name of the
 *   parameter that it is for is in the payload. It is only a child of an `AST_NODE_TYPE_CALL`, and
 *   after the arguments that have no name.
 * - `AST_NODE_TYPE_NOT`: one child, the operand. It is an expression of type `Bool` and the target
 *   requires the operand to be `Bool`. It binds looser than a comparison, so `not a == b` is
 *   `not (a == b)`.
 * - `AST_NODE_TYPE_OR`: two children, the left and the right operand, in that order. It is an
 *   expression of type `Bool` with the lowest precedence of the operators, and the target
 *   requires both operands to be `Bool`. The right operand is only evaluated when the left one
 *   is `false`.
 * - `AST_NODE_TYPE_PARAMETER`: one child, its type, which is a `AST_NODE_TYPE_TYPE_NAME`, an
 *   `AST_NODE_TYPE_POINTER_TYPE` or an `AST_NODE_TYPE_ARRAY_TYPE`, and after it, when the
 *   parameter has a default value, as in `alpha: F64 = 1.0`, that value, which is a literal: an
 *   integer, a float, a rune, a string, a bool, `nil` or an enum member. The targets get a tree
 *   without the default values, because the specialization has given them to the calls. A type parameter, written
 *   `$T: type_id`, has the name without the `$` and the type name `type_id`, the word, as its type,
 *   see `ast_parameter_is_type`.
 * - `AST_NODE_TYPE_POINTER_TYPE`: one child, the type that is pointed to, which is an
 *   `AST_NODE_TYPE_TYPE_NAME` or another `AST_NODE_TYPE_POINTER_TYPE`, so `^^Int` is a pointer type
 *   in a pointer type. It is a type like `AST_NODE_TYPE_TYPE_NAME`, found wherever a type is, and
 *   the type of the elements of an `AST_NODE_TYPE_ARRAY_TYPE` can be one.
 * - `AST_NODE_TYPE_PROCEDURE`: first one child per parameter, then one child per statement of the
 *   body, which are variable definitions, assignments, if statements, loops, jumps and return
 *   statements. A foreign procedure has one `AST_NODE_TYPE_FOREIGN_BODY` instead of statements. The
 *   return type is in the payload, which is the text of the types that it returns: one, or two or
 *   more in parentheses separated by commas, as in `(Int, Str)`, see `ast_procedure_return_count`.
 * - `AST_NODE_TYPE_PROCEDURE_GROUP`: `proc { first, second }`, the value of a constant definition:
 *   one `AST_NODE_TYPE_IDENTIFIER` child for each member, which names a procedure. A call of the
 *   name of the group is given the name of the member that takes its arguments by the
 *   specialization, so the targets never meet a group.
 * - `AST_NODE_TYPE_PROCEDURE_TYPE`: one child per parameter, in the order of the source, each one a
 *   type: an `AST_NODE_TYPE_TYPE_NAME` or an `AST_NODE_TYPE_POINTER_TYPE`, and never a procedure
 *   type, an array or an array slice. It is the `proc(Int, Int) Int` of `^proc(Int, Int) Int`, the
 *   type of a pointer to a procedure, and so it is always the end of the carets of an
 *   `AST_NODE_TYPE_POINTER_TYPE`: the first caret is the pointer, and each one more is a pointer to
 *   that. The parameters have no names, so they are types and not `AST_NODE_TYPE_PARAMETER`
 *   nodes. The return type is in the payload, like that of an `AST_NODE_TYPE_PROCEDURE`, except
 *   that a procedure type that returns nothing has the keyword `proc` there instead, because the
 *   node has no name that an error about it could point at and a return type is never a keyword:
 *   read the return type with `ast_procedure_return_type`. It is a type like
 *   `AST_NODE_TYPE_TYPE_NAME`, found wherever a type is, and the type of the elements of an
 *   `AST_NODE_TYPE_ARRAY_TYPE` can be one.
 * - `AST_NODE_TYPE_RANGE`: two children, the first number and the end of the range, in that order,
 *   each one an expression (the target requires them to be `Int`, or in a pattern of the type of
 *   the subject). Whether the end is part of the range is in the payload. It is the child of an
 *   `AST_NODE_TYPE_FOR_STATEMENT` or the pattern of an `AST_NODE_TYPE_MATCH_CASE`, and not an
 *   expression itself.
 * - `AST_NODE_TYPE_REMAINDER`: two children, the dividend and the divisor of `%%`, in that
 *   order. Like `AST_NODE_TYPE_MODULO`, but of the division that rounds down.
 * - `AST_NODE_TYPE_RETURN_STATEMENT`: one child for each returned value, in the order of the
 *   source, each one an expression: one value, or as many as the procedure has return types,
 *   separated by commas in the source, as in `return a / b, a - b`. A `return` of a procedure that
 *   returns nothing has none. The word `return` is in the payload, like the word of a `break`.
 * - `AST_NODE_TYPE_RUNE_LITERAL`: no children. One character between single quotes, such as `'A'`,
 *   whose Unicode code point is in the payload. It is an expression, whose type is `Rune`.
 * - `AST_NODE_TYPE_SCOPE_STATEMENT`: an optional `AST_NODE_TYPE_LABEL`, and then the
 *   `AST_NODE_TYPE_BLOCK` that runs once, in a scope of its own. A `break` inside it leaves it.
 *   It is a statement of a procedure body.
 * - `AST_NODE_TYPE_SHIFT_LEFT`: two children, the number whose bits are shifted and the count of
 *   places, in that order. It is an expression, whose value has the type of the number, which is
 *   an integer, and the count is an integer of any type, see `ast_node_type_is_shift`.
 * - `AST_NODE_TYPE_SHIFT_RIGHT`: two children, like `AST_NODE_TYPE_SHIFT_LEFT`, whose bits move
 *   toward the lowest one.
 * - `AST_NODE_TYPE_SLICE`: three children, the array or array slice that is sliced, the first index
 *   and the end index, in that order, each one an expression. `a[1:4]` has the elements of `a` from
 *   the one at index 1 up to the one at index 3. Either index can be left out: `a[:4]` starts at
 *   the first element, which the parser writes as an `AST_NODE_TYPE_INTEGER_LITERAL` of 0 for the
 *   first index, and `a[1:]` goes to the end of `a`, which has no node and so is a slice of two
 *   children, whose end is the length of what is sliced, and `a[:]` is both. The payload says
 *   which was left out. It is an expression, and it can be the target of an
 *   `AST_NODE_TYPE_ASSIGNMENT`.
 * - `AST_NODE_TYPE_STRING_LITERAL`: no children.
 * - `AST_NODE_TYPE_STRUCT_LITERAL`: one `AST_NODE_TYPE_FIELD_INITIALIZER` for each field that is
 *   given a value, in the order of the source, which is not necessarily the order of the fields of
 *   the struct. `Person { age = 30, name = "Bob" }` is a struct literal. The name of the struct is
 *   in the payload, with `bytes` NULL for the literal `{ ... }` of a field that is a struct, which
 *   gets its type from the field, and with the type arguments for a polymorphic struct, as in
 *   `Pair(Int) { ... }`, like the text of an `AST_NODE_TYPE_TYPE_NAME`. It is an expression.
 * - `AST_NODE_TYPE_STRUCT_TYPE`: one `AST_NODE_TYPE_FIELD` for each field, in the order of the
 *   source. It is the value of an `AST_NODE_TYPE_CONSTANT_DEFINITION` that defines a struct, or the
 *   type of a field.
 * - `AST_NODE_TYPE_SUBSCRIPT`: two children, the array or array slice and the index of the element,
 *   in that order, each one an expression. `a[2]` is the element at index 2 of `a`. It is an
 *   expression, and it can be the target of an assignment.
 * - `AST_NODE_TYPE_SUBTRACTION`: two children, the minuend and the subtrahend, in that order.
 * - `AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT`: two children, the `AST_NODE_TYPE_IDENTIFIER` of the
 *   variable that gets the difference, and the value that is subtracted from it, in that order.
 *   It is a statement of a procedure body.
 * - `AST_NODE_TYPE_TYPE_INFO_OF`: one child, the `AST_NODE_TYPE_TYPE_NAME` of the type whose
 *   information is gathered, as in `type_info_of(Color)`. It is an expression, whose value is the
 *   struct object of information about the type, which the target gives a type that depends on the
 *   type that is asked about. It can be followed by subscripts, such as the `.members` of
 *   `type_info_of(Color).members`, and it is the value of an
 *   `AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION` when a subscript follows it.
 * - `AST_NODE_TYPE_TYPE_NAME`: the name of a type, which is in the payload. It has no children,
 *   except the name of a polymorphic struct with its type arguments, as in `Pair(Int)`, whose text
 *   is the name and the arguments, from the name to the `)`, and whose children are the types of
 *   the arguments. The text of a type parameter that is declared there, as in `values: []$T`, has
 *   the `$` before the name.
 * - `AST_NODE_TYPE_TYPE_OF`: one child, the expression whose type it is, as in `type_of(id)`. The
 *   specialization replaces the expression by the nodes of a type once it knows it, and a
 *   `AST_NODE_TYPE_TYPE_NAME` with an empty name stands for a type that has no name. It is the
 *   subject of a match statement, whose patterns are then types, or a type that a call is given,
 *   and the specialization leaves neither in the tree that a target builds. The node is made
 *   before its child. The word `type_of` is in the payload.
 * - `AST_NODE_TYPE_UNION_CASE`: no children. The member of the enum that the field is for, such as
 *   `IDENTIFIER` in `case .IDENTIFIER ->`, in the payload without the dot. It is the only child of
 *   an `AST_NODE_TYPE_UNION_MATCH`.
 * - `AST_NODE_TYPE_UNION_MATCH`: one child, the `AST_NODE_TYPE_UNION_CASE`. It is written
 *   `union match kind ->` and its cases below it, and it is the last child of every
 *   `AST_NODE_TYPE_FIELD` that is in a case, which says that the field exists only while the field
 *   called `kind` of the same struct, the name of which is in the payload, is the member of the
 *   case. The struct has no node for the union match as a whole. It is anonymous: its fields are
 *   fields of the struct. The field `kind` and the case are checked by the target, because
 *   they need to know the types.
 * - `AST_NODE_TYPE_VARIABLE_DEFINITION`: the initial value, preceded by the type, an
 *   `AST_NODE_TYPE_TYPE_NAME`, an `AST_NODE_TYPE_POINTER_TYPE` or an `AST_NODE_TYPE_ARRAY_TYPE`,
 *   when the definition gives one. A
 *   definition that gives a type can leave the value out, and then the type is its only child and
 *   the variable gets the default value of the type.
 *   Without it the type is deduced from the value, so the value is the only child. The name is in
 *   the payload. The values of a call that returns several are defined together, as in
 *   `quotient, remainder := divide(7, 2)`, by one definition for each name, one after the other as
 *   statements, with nothing between them. The first, the leader, has the call as its value and
 *   the number of names as `result_count`, and gets the first value. Each of the others has no
 *   children, `result_index` is its position among the names, and the leader is the closest
 *   definition before it that has a `result_count`, see `ast_variable_leader`: it gets the value
 *   of the call that is at its position. The name `_` takes
 *   the place of a value that is not wanted, and is not a variable that can be used. The type of a
 *   definition of several names is always deduced.
 */
typedef struct {
    Ast_Node_Type node_type;
    Ast_Node_Index first_child;
    Ast_Node_Index last_child;
    Ast_Node_Index next_sibling;
    // The byte offset in the source of the token that was current when the node was made, which is
    // the first token of most nodes: the name of a definition, of a parameter or of a variable, the
    // keyword of a statement, or the first token of an expression. A target that writes debug
    // information tells from it on which line a statement is. Sources are far below 4 GiB, see
    // `SOURCE_SIZE_BYTES_MAX` in main.c.
    uint32_t source_offset;
    // Only for an `AST_NODE_TYPE_VARIABLE_DEFINITION` of several names, see there, which has at
    // most 8. Both are 0 for every other node, but for the `result_count` of the hidden argument
    // of a call, which is `AST_CONTEXT_ARGUMENT_MARK`.
    uint8_t result_count;
    uint8_t result_index;
    // The file that the node is of: 0 for the file that is compiled, and otherwise one that
    // `packages_file` gives. The three fit in the padding that the 8-byte alignment of the
    // payload leaves.
    uint16_t file;
    // This union is named, because unnamed unions are C11 and the project uses C99.
    // Only the member that matches `node_type` is meaningful.
    union {
        struct {
            // Whether the literal is `[3]Int { .. = 0 }`, which has one child after its type, the
            // value of every element, and as many elements as the length of its type.
            bool is_fill;
        } array_literal;
        struct {
            // Only the member of the kind `AST_ARRAY_LENGTH_FIXED` is a length.
            int64_t length;
            Ast_Array_Length_Kind length_kind;
        } array_type;
        struct {
            // Views the source text, so it is valid only as long as the source is.
            Str name;
        } constant_definition;
        struct {
            // The name of the parameter that the argument is for, as a view of the source text.
            Str name;
        } named_argument;
        struct {
            // The name between the parentheses, as a view of the source text, like the other names.
            Str name;
        } attribute;
        struct {
            // Views the source text, like the other names.
            Str name;
        } global_variable_definition;
        struct {
            // Views the source text, like the other names.
            Str name;
        } variable_definition;
        struct {
            // The index after the last node that is in the block. The nodes of a block are the
            // ones from its own index up to this, because the parser makes the nodes in the order
            // of the source.
            Ast_Node_Index end;
        } block;
        struct {
            bool value;
        } bool_literal;
        struct {
            // Views the source text, like the other names.
            Str name;
        } call;
        struct {
            // The name of the type that the operand is converted to, as a view of the source text.
            Str type_name;
        } cast;
        struct {
            Ast_Comparison_Operator operator;
        } comparison;
        struct {
            // The name of the type of the numbers of the members, as a view of the source text.
            Str value_type;
        } enum_type;
        struct {
            // Views the source text, like the other names. Without the dot.
            Str name;
        } enum_literal;
        struct {
            // Views the source text, like the other names.
            Str name;
        } enum_member;
        struct {
            // Views the source text, like the other names.
            Str name;
        } field;
        struct {
            // Views the source text, like the other names.
            Str name;
        } field_access;
        struct {
            // The text between the quotes of the attribute, as a view of the source text.
            Str name;
        } link_name;
        struct {
            // Views the source text, like the other names.
            Str name;
        } field_initializer;
        struct {
            // Views the source text, like the other names.
            Str name;
        } for_statement;
        struct {
            // Only for the target `AST_FOREIGN_TARGET_SYSTEM`: the text that the import of the
            // library has between the quotes, as a view of the source text, taken apart so that the
            // target fits next to it. Use `ast_procedure_foreign_library` to get it as a `Str`.
            char const *library_bytes;
            uint32_t library_length;
            Ast_Foreign_Target target;
        } foreign_body;
        struct {
            // What the node names, as a view of the source text, taken apart so that the target
            // fits next to it: use `ast_foreign_import_name` to get it back as a `Str`. For `js`
            // it is the bytes between the quotes, the name of the object that the foreign
            // procedures are properties of, valid UTF-8. For `libc` there is no object, so it is
            // the word `libc`, which is what an error about the import can point at.
            char const *name_bytes;
            // The source is far smaller than 4 GiB, see `SOURCE_SIZE_BYTES_MAX` in main.c.
            uint32_t name_length;
            Ast_Foreign_Target target;
        } foreign_import;
        struct {
            // Whether the first index was left out, `a[:4]`, in which case the first index is a
            // literal of 0 that the parser made, and whether the end index was left out, `a[1:]`,
            // in which case there is no node for it, and the end is the length of what is sliced.
            bool is_first_omitted;
            bool is_end_omitted;
        } slice;
        struct {
            // The `[` of the subscript in the source, which an error about a map points at, or an
            // empty text outside the procedures.
            Str bracket;
        } subscript;
        struct {
            // The text between the quotes, as a view of the source text: the vendor, a colon and
            // the path. See `ast_import_path`.
            char const *path_bytes;
            uint32_t path_length;
        } import_statement;
        struct {
            // The name of the package that the source file defines with `package name`, as a
            // view of the source text.
            Str package_name;
        } module;
        struct {
            // Views the source text. `bytes` is NULL for a literal that has no name.
            Str name;
        } struct_literal;
        struct {
            // The word `break`, `continue`, `defer` or `return` of the statement, as a view of the
            // source text, so that an error can point at it.
            Str keyword;
        } jump;
        struct {
            bool has_else;
        } if_statement;
        struct {
            // The word `match` of an `AST_NODE_TYPE_MATCH_STATEMENT`, or `case` of an
            // `AST_NODE_TYPE_MATCH_CASE`, as a view of the source text, so that an error about
            // the statement or the case can point at it.
            Str keyword;
        } match;
        struct {
            // Whether the end is a number of the range: `..<=` is inclusive, `..<` is not.
            bool is_inclusive;
        } range;
        struct {
            // The return type, as a view of the source text from its first token to its last: a
            // name, or a name with the carets of a pointer type before it, such as `^Int`. Empty,
            // with `bytes` NULL, when the procedure does not declare one. A return type is never
            // an array or an array slice, so it is a name with carets before it; when types get
            // more structure, this should become a child node.
            Str return_type;
        } procedure;
        struct {
            // Views the source text, like the other names.
            Str name;
        } identifier;
        struct {
            // The value that the digits are nearest to. It is never infinite.
            double value;
        } float_literal;
        struct {
            int64_t value;
        } integer_literal;
        struct {
            // The Unicode code point, from 0 to 0x10FFFF, which is never a surrogate.
            uint32_t value;
        } rune_literal;
        struct {
            // Views the source text, like the other names. Without the `:`.
            Str name;
        } label;
        struct {
            Str name;
        } parameter;
        struct {
            // The bytes between the quotes, as a view of the source text, valid UTF-8, and never
            // with `bytes` NULL.
            Str text;
        } string_literal;
        struct {
            Str name;
        } type_name;
        struct {
            // The member of the enum, as a view of the source text, like the other names. Without
            // the dot.
            Str member;
        } union_case;
        struct {
            // The name of the field that the cases are matched against, as a view of the source
            // text, like the other names.
            Str discriminant;
        } union_match;
    } payload;
} Ast_Node;

// Five 4-byte fields and 4 bytes of smaller ones, which are as wide as the padding that the 8-byte
// fields of the payload would leave, followed by the 16-byte payload.
STATIC_ASSERT(sizeof(Ast_Node) == 40, ast_node_size_is_40_bytes);

/**
 * Returns the leader of `definition`, an `AST_NODE_TYPE_VARIABLE_DEFINITION` that is one of
 * several names of the values of a call, which has a `result_index` of at least 1: the first of the
 * names, which has the call.
 */
Ast_Node_Index ast_variable_leader(Ast_Node const *nodes, Ast_Node_Index definition);

/**
 * Returns whether nodes of `node_type` are assignments: statements that change the value of a
 * variable, such as `x += 1`. They all have the same shape, the variable and then the value, see
 * the children of each type above.
 */
bool ast_node_type_is_assignment(Ast_Node_Type node_type);

/**
 * Returns whether `node_type` is a bitwise operator of two operands, which are integers of one
 * type or members of one enum, and whose result has their type.
 */
bool ast_node_type_is_bitwise(Ast_Node_Type node_type);

/**
 * Returns whether `node_type` is a shift, whose result has the type of its left operand, an
 * integer, and whose right operand is the count of places, an integer of any type.
 */
bool ast_node_type_is_shift(Ast_Node_Type node_type);

/**
 * Returns whether `node_type` is `%` or `%%`, the operators of what is left of a division of
 * two integers.
 */
bool ast_node_type_is_remainder(Ast_Node_Type node_type);

/**
 * Returns the subject of `match`, an `AST_NODE_TYPE_MATCH_STATEMENT`, which is its first child
 * after the attributes.
 */
Ast_Node_Index ast_match_subject(Ast_Node const *nodes, Ast_Node_Index match);

/**
 * Returns the pattern of `match_case`, an `AST_NODE_TYPE_MATCH_CASE`, or `AST_NODE_INDEX_NONE` for
 * the default case, which has none.
 */
Ast_Node_Index ast_match_case_pattern(Ast_Node const *nodes, Ast_Node_Index match_case);

/**
 * Returns the block of `match_case`, an `AST_NODE_TYPE_MATCH_CASE`, or `AST_NODE_INDEX_NONE` for a
 * case that has none and runs the block of the next case.
 */
Ast_Node_Index ast_match_case_block(Ast_Node const *nodes, Ast_Node_Index match_case);

/**
 * Returns the return type of `procedure`, which must be an `AST_NODE_TYPE_PROCEDURE` or an
 * `AST_NODE_TYPE_PROCEDURE_TYPE`, as the text of the source, or a `Str` whose `bytes` is NULL when
 * it returns nothing. For a procedure type that is not what the payload holds, see above.
 */
Str ast_procedure_return_type(Ast_Node const *procedure);

/**
 * Returns how many values `procedure`, an `AST_NODE_TYPE_PROCEDURE` or an
 * `AST_NODE_TYPE_PROCEDURE_TYPE`, returns: 0 when it returns nothing, 1 for a return type that is
 * a name, and the number of the types that are between the parentheses of a return type such as
 * `(Int, Str)`.
 */
size_t ast_procedure_return_count(Ast_Node const *procedure);

/**
 * Returns the type that `procedure` returns at position `index`, which is less than the number
 * that `ast_procedure_return_count` gives, as the text of the source, without the spaces around it.
 * For a procedure that returns one value, it is the whole return type.
 */
Str ast_procedure_return_type_at(Ast_Node const *procedure, size_t index);

/**
 * Returns whether the text `name` of a return type is an array slice, `[]T`, or a dynamic array,
 * `[dynamic]T`. Then `*element` is the text of the type of the elements, and `*is_dynamic` says
 * which of the two it is.
 */
bool ast_type_text_is_sequence(Str name, Str *element, bool *is_dynamic);

/**
 * Returns whether what the call `call` gives is kept: it is the value of a new variable or of a
 * field of a struct literal, or it is returned. These are the places that a dynamic array that a
 * call gives can go to, since whoever has it destroys it.
 */
bool ast_call_result_is_kept(Ast_Node const *nodes, size_t node_count, Ast_Node_Index call);

/**
 * Returns whether `procedure`, an `AST_NODE_TYPE_PROCEDURE`, is declared in a `foreign` block: it
 * has no statements but the `...` that stands for its body, which is the last child.
 */
bool ast_procedure_is_foreign(Ast_Node const *nodes, Ast_Node_Index procedure);

/**
 * Returns whether `parameter`, an `AST_NODE_TYPE_PARAMETER`, is a type parameter that is given as a
 * type, `$T: type_id`, whose type is the `AST_NODE_TYPE_TYPE_NAME` of the word `type_id`, see
 * `ast_definition_is_polymorphic`.
 */
bool ast_parameter_is_type(Ast_Node const *nodes, Ast_Node_Index parameter);

/**
 * Returns whether `parameter`, an `AST_NODE_TYPE_PARAMETER`, declares a type parameter: it is
 * `$T: type_id`, or its type has a name with `$` before it, as `$T` in `values: []$T`.
 */
bool ast_parameter_declares_type(Ast_Node const *nodes, Ast_Node_Index parameter);

/**
 * Returns whether `definition`, a child of the module, is polymorphic: a procedure that has a
 * parameter that declares a type parameter, see `ast_parameter_declares_type`, or a struct that has
 * type parameters, which are the children of its definition after the struct. A polymorphic
 * definition is no code of its own: each call of a procedure, or each use of a struct with type
 * arguments, gets a copy of it in which the type parameters are the types that the use gives, see
 * `specialize`.
 */
bool ast_definition_is_polymorphic(Ast_Node const *nodes, Ast_Node_Index definition);

/**
 * Returns the target of the foreign block that declares `procedure`, an `AST_NODE_TYPE_PROCEDURE`
 * for which `ast_procedure_is_foreign` holds.
 */
Ast_Foreign_Target ast_procedure_foreign_target(Ast_Node const *nodes, Ast_Node_Index procedure);

/**
 * Returns the text of the library that the foreign procedure `procedure` is in, such as
 * `system:Kernel32.lib`, for a procedure whose target is `AST_FOREIGN_TARGET_SYSTEM`. It is empty
 * for the other targets.
 */
Str ast_procedure_foreign_library(Ast_Node const *nodes, Ast_Node_Index procedure);

/**
 * Returns the text that the `AST_NODE_TYPE_FOREIGN_IMPORT` node `import` names, see the payload.
 */
Str ast_foreign_import_name(Ast_Node const *import);

/**
 * Returns the name that a foreign procedure has outside of the program, which is the one that the
 * library or JavaScript knows it by: the name of its definition without the name of the package
 * before it. The definitions of an imported file have it, `mialu.CloseHandle`, so that two files
 * can define the same name.
 */
Str ast_foreign_symbol(Str definition_name);

/**
 * Returns the name that the foreign procedure of `definition`, an
 * `AST_NODE_TYPE_CONSTANT_DEFINITION` of a procedure for which `ast_procedure_is_foreign` holds,
 * has outside of the program: the one that its attribute `link_name` gives, or else
 * `ast_foreign_symbol` of its name.
 */
Str ast_procedure_symbol(Ast_Node const *nodes, Ast_Node_Index definition);

/**
 * Returns the text that the `AST_NODE_TYPE_IMPORT` node `import` names, such as `mu:filesystem`.
 */
Str ast_import_path(Ast_Node const *import);

/**
 * Returns the name of the struct of the members that `type_info_of` gives information about, which
 * the parser adds to a file that uses it, `Enum_Member_Type_Info`.
 */
Str ast_reflection_type_name(void);

/**
 * Returns the name of the hidden context, `context`, which the keyword of that name is a use of and
 * which the first parameter of every procedure that is not foreign has, as `context: ^Context`. A
 * parameter of the source cannot have the name of a keyword, so the name alone tells the hidden one.
 */
Str ast_context_name(void);

enum {
    /**
     * The most missing fields of a struct literal that an error names.
     */
    AST_MISSING_FIELD_COUNT_MAX = 16,
};

/**
 * The fields that a struct literal has to give values to and does not: `struct_type` is the
 * `AST_NODE_TYPE_STRUCT_TYPE` of the literal, and `fields` holds `count` of its
 * `AST_NODE_TYPE_FIELD` nodes, in the order of the struct.
 */
typedef struct {
    Ast_Node_Index struct_type;
    uint32_t count;
    Ast_Node_Index fields[AST_MISSING_FIELD_COUNT_MAX];
} Ast_Missing_Fields;

/**
 * Returns the name of the field of a built-in allocator that holds its procedures, which is what
 * the parser gives a literal of one that does not say them.
 */
Str ast_allocator_field_name(void);

/**
 * Returns whether the struct literal `literal` gives no field a value, so that the others have
 * their default values: it has no initializer, or only the one that the parser gave it, see
 * `ast_allocator_field_name`.
 */
bool ast_literal_is_empty(Ast_Node const *nodes, Ast_Node_Index literal);

/**
 * Returns the names of the types that the parser adds to every file, `Context`,
 * `Arena_Allocator`, `General_Purpose_Allocator` and `Allocator`, see `ast_definition_is_context_type`.
 */
Str ast_context_type_name(void);
Str ast_arena_allocator_type_name(void);
Str ast_general_purpose_allocator_type_name(void);
Str ast_allocator_type_name(void);

/**
 * The built-in vector types are `Vec2`, `Vec3` and `Vec4`, whose dimensions are from
 * `AST_VECTOR_DIMENSION_MIN` to `AST_VECTOR_DIMENSION_MAX`. They are structs of `F64` components
 * that the parser adds to every file, like the types of the hidden context.
 */
enum {
    AST_VECTOR_DIMENSION_MIN = 2,
    AST_VECTOR_DIMENSION_MAX = 4
};

/** Returns the name of the vector type of `dimension` components. */
Str ast_vector_type_name(size_t dimension);

/** Returns the dimension of the vector type that is named `name`, or 0 when it names none. */
size_t ast_vector_dimension(Str name);

/** Returns the name of the field of a vector that holds the component `index`, from 0. */
Str ast_vector_field_name(size_t index);

/**
 * Returns whether `definition`, an `AST_NODE_TYPE_CONSTANT_DEFINITION`, is one of the types of the
 * hidden context that the parser adds to every file, which are the same in every package, and which
 * the program has once.
 */
bool ast_definition_is_context_type(Ast_Node const *definition);

/**
 * Returns whether `parameter`, an `AST_NODE_TYPE_PARAMETER`, is the hidden context of a procedure.
 */
bool ast_parameter_is_context(Ast_Node const *parameter);

/**
 * Returns whether `signature`, an `AST_NODE_TYPE_PROCEDURE` or an `AST_NODE_TYPE_PROCEDURE_TYPE`,
 * has the hidden context as its first parameter. A foreign procedure and one that is marked
 * `#(contextless)` do not.
 */
bool ast_signature_takes_context(Ast_Node const *nodes, Ast_Node_Index signature);

/**
 * Returns whether `argument`, a child of an `AST_NODE_TYPE_CALL`, is the hidden context that the
 * parser gave the call.
 */
bool ast_argument_is_context(Ast_Node const *argument);

/**
 * Returns whether `expression` is a name, or a field of one such as `a.b.c`, which reads a value
 * that is kept somewhere and computes nothing.
 */
bool ast_expression_is_name(Ast_Node const *nodes, Ast_Node_Index expression);

/**
 * Returns whether `first` and `second`, for which `ast_expression_is_name` is true, are written
 * with the same names.
 */
bool ast_names_are_equal(Ast_Node const *nodes, Ast_Node_Index first, Ast_Node_Index second);

/**
 * Returns the number of the members of the enum `enum_node`, which are numbered from 0 in order.
 */
size_t ast_enum_member_count(Ast_Node const *nodes, Ast_Node_Index enum_node);

/**
 * Takes the hidden first argument, the context, out of `call`, an `AST_NODE_TYPE_CALL`, when it has
 * one: what is called takes none. The node stays in the buffer, as nodes do, but is no one's child,
 * and it is made a label, which no stage that goes through all the nodes looks at.
 */
void ast_call_context_take_out(Ast_Node *nodes, Ast_Node_Index call);

/**
 * Returns whether `definition`, an `AST_NODE_TYPE_CONSTANT_DEFINITION`, is a type that the parser
 * added to a file for `type_info_of`, whose name is not in any source.
 */
bool ast_definition_is_reflection_type(Ast_Node const *definition);

/**
 * Returns the name of `definition`, which must be an `AST_NODE_TYPE_CONSTANT_DEFINITION` or an
 * `AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION`: the children of the module, which share one scope.
 */
Str ast_definition_name(Ast_Node const *definition);

/**
 * Returns whether a constant definition whose value is a node of `node_type` defines a type or an
 * attribute: a struct, an enum or an attribute, which have no code and no value.
 */
bool ast_node_type_is_declaration(Ast_Node_Type node_type);

/**
 * Returns the index after the last node of the procedure at index `procedure`, which is the index
 * of the next definition of the module, or `node_count` for the last one. The nodes of a procedure,
 * including the ones of its nested blocks, are the ones after its own, because the parser makes
 * the nodes in the order of the source.
 */
Ast_Node_Index ast_procedure_end(Ast_Node const *nodes, size_t node_count,
                                 Ast_Node_Index procedure);

/**
 * Prints the tree below `root`, one node per line, indented by depth. `nodes` holds `Ast_Node`
 * elements.
 */
void ast_print(Array_Slice nodes, Ast_Node_Index root);

/**
 * Returns whether `type_name`, the text of the type of a cast, is the type of an array of 4 bytes,
 * `[4]Byte`, which is what a `Rune` is cast to. Spaces and tabs between its parts are ignored, so
 * `[ 4 ]Byte` is one too.
 */
bool ast_cast_type_is_byte_array(Str type_name);

#endif // MIALU_H_AST
