#ifndef MIALU_H_SEMANTIC
#define MIALU_H_SEMANTIC

#include <stdbool.h>
#include <stdint.h>

#include <mialu/array_slice.h>
#include <mialu/ast.h>
#include <mialu/name_table.h>
#include <mialu/str.h>

// Alphabetical, because nothing depends on the order. `SEMANTIC_BINDING_KIND_NONE` is what every
// node has that is not a use of a name.
typedef enum {
    SEMANTIC_BINDING_KIND_CONSTANT,
    /**
     * A global variable, which is defined at file scope and can be assigned to.
     */
    SEMANTIC_BINDING_KIND_GLOBAL,
    /**
     * A `break` or a `continue`:
     * the target is the loop or scope statement that it leaves or goes on with.
     */
    SEMANTIC_BINDING_KIND_JUMP_TARGET,
    SEMANTIC_BINDING_KIND_NONE,
    SEMANTIC_BINDING_KIND_PARAMETER,
    SEMANTIC_BINDING_KIND_VARIABLE,
} Semantic_Binding_Kind;

/**
 * What a use of a name stands for. `target` is the node that declares the name: an
 * `AST_NODE_TYPE_CONSTANT_DEFINITION` for a constant, an `AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION`
 * for a global variable, an `AST_NODE_TYPE_PARAMETER` for a parameter, or an
 * `AST_NODE_TYPE_VARIABLE_DEFINITION` for a variable, or an `AST_NODE_TYPE_FOR_STATEMENT` for
 * its iterator, which is a variable too. `position` is the place of the target among its kind of
 * siblings, counted from zero: the index of the constant among the constant definitions of the
 * module, of the global variable among the global variables of the module, of
 * the parameter among the parameters of its procedure, or of the variable among the variables of
 * its procedure, which are counted in the order of the source, where the iterator of a for
 * statement counts as one, also the ones in blocks, because each variable has a place of its own. A
 * target and its position are both kept, because a target alone would have to be searched for again
 * by whoever needs the position. For `kind` `SEMANTIC_BINDING_KIND_NONE` the `target` is
 * `AST_NODE_INDEX_NONE` and the `position` is zero.
 *
 * `is_address_taken` is not about a use of a name but about a definition: it is set on the binding
 * of an `AST_NODE_TYPE_VARIABLE_DEFINITION` or an `AST_NODE_TYPE_FOR_STATEMENT` whose variable has
 * its address taken somewhere, as in `@x`, `@x.field` or `@x.a.b`. It is false for every other
 * node. A target that keeps variables in places that have no address, such as WebAssembly locals,
 * needs to know which variables are not among them, and the analysis already meets every use.
 */
typedef struct {
    Ast_Node_Index target;
    uint32_t position;
    Semantic_Binding_Kind kind;
    bool is_address_taken;
} Semantic_Binding;

// Alphabetical, because nothing depends on the order.
typedef enum {
    /**
     * The name that an assignment assigns to is not a variable, but a parameter or a constant.
     */
    SEMANTIC_STATUS_ASSIGNMENT_TARGET_NOT_VARIABLE,
    /**
     * An attribute that is attached to a field has more or fewer arguments than parameters.
     * The subject is the name of the attribute, as in the three below.
     */
    SEMANTIC_STATUS_ATTRIBUTE_ARGUMENT_COUNT_MISMATCH,
    /**
     * An argument of an attribute is not known when the program is compiled.
     */
    SEMANTIC_STATUS_ATTRIBUTE_ARGUMENT_NOT_CONSTANT,
    /**
     * An argument of an attribute is not of the type of its parameter.
     */
    SEMANTIC_STATUS_ATTRIBUTE_ARGUMENT_TYPE_MISMATCH,
    /**
     * A name in the attribute list of a field is not the name of an attribute.
     */
    SEMANTIC_STATUS_ATTRIBUTE_NOT_DEFINED,
    /**
     * A parameter of an attribute has a type that no constant can have.
     * The subject is the name of the parameter.
     */
    SEMANTIC_STATUS_ATTRIBUTE_PARAMETER_TYPE_INVALID,
    /**
     * An attribute list names the same attribute twice.
     * The subject is the second one.
     */
    SEMANTIC_STATUS_ATTRIBUTE_DUPLICATE,
    /**
     * An attribute that the language does not have.
     */
    SEMANTIC_STATUS_ATTRIBUTE_UNKNOWN,
    /**
     * The name that an assignment assigns to is the iterator of a for statement, which is
     * read-only.
     */
    SEMANTIC_STATUS_ASSIGNMENT_TARGET_ITERATOR,
    /**
     * The name that is called is not a procedure:
     * a variable, a parameter or a constant string.
     */
    SEMANTIC_STATUS_CALL_TARGET_NOT_PROCEDURE,
    /**
     * A procedure group names a procedure twice.
     * The subject is the second name.
     */
    SEMANTIC_STATUS_GROUP_MEMBER_DUPLICATE,
    /**
     * A member of a procedure group is not a procedure that is defined as a constant.
     * The subject is the name of the member.
     */
    SEMANTIC_STATUS_GROUP_MEMBER_NOT_PROCEDURE,
    /**
     * A member of a procedure group has a type parameter that a call gives as a type, `$T: type_id`.
     * The subject is the name of the member.
     */
    SEMANTIC_STATUS_GROUP_MEMBER_TAKES_TYPE,
    /**
     * An operand of `++` that is not known when the program is compiled, such as a variable or a
     * call, because the text of the result is made then.
     * The subject is the first name or string of the expression.
     */
    SEMANTIC_STATUS_CONCATENATION_NOT_CONSTANT,
    /**
     * The argument of `int_to_str` that is not known when the program is compiled, such as a
     * variable, because the text of the number is made then.
     * The subject is the first name or number of the expression.
     */
    SEMANTIC_STATUS_INT_TO_STR_NOT_CONSTANT,
    /**
     * The length of an array type, `[SIZE]Int`, is not known when the program is compiled, such as
     * the name of a variable.
     * The subject is the first name in it.
     */
    SEMANTIC_STATUS_ARRAY_LENGTH_NOT_CONSTANT,
    /**
     * The length of an array type is a constant that is not an integer, or is below zero, such as
     * `[1.5]Int` and `[0 - 1]Int`.
     * The subject is the first name in it.
     */
    SEMANTIC_STATUS_ARRAY_LENGTH_INVALID,
    /**
     * A constant that is defined in terms of itself.
     * The subject is the name where the circle closes.
     */
    SEMANTIC_STATUS_CONSTANT_CYCLE,
    /**
     * A constant expression that divides by zero.
     * The subject is its first name, or the definition that it is in.
     */
    SEMANTIC_STATUS_CONSTANT_DIVISION_BY_ZERO,
    /**
     * The value of a constant is not known when the program is compiled, such as a call or a
     * variable.
     * The subject is the name of the constant.
     */
    SEMANTIC_STATUS_CONSTANT_NOT_CONSTANT,
    /**
     * An operator of a constant expression is given operands that it does not take, such as
     * `true + 1`.
     * The subject is the first name of the expression, or the definition that it is in.
     */
    SEMANTIC_STATUS_CONSTANT_OPERAND_TYPE_INVALID,
    /**
     * A constant expression whose value does not fit in an `Int`.
     * The subject is its first name, or the definition that it is in.
     */
    SEMANTIC_STATUS_CONSTANT_OVERFLOW,
    /**
     * The strings that `++` joins in the constants of the program have more bytes together than the
     * text buffer has room for.
     * The subject is its first name or string, or the definition that it is in.
     */
    /**
     * A shift by a count that is a constant below zero, also when the number that is shifted is
     * not a constant.
     */
    SEMANTIC_STATUS_CONSTANT_SHIFT_COUNT_NEGATIVE,
    SEMANTIC_STATUS_CONSTANT_TEXT_TOO_LONG,
    /**
     * A constant expression that is nested deeper than `CONSTANT_EXPRESSION_DEPTH_MAX`, with the
     * constants that it goes through.
     * The subject is the name or the definition where it was.
     */
    SEMANTIC_STATUS_CONSTANT_TOO_DEEP,
    /**
     * A typed constant whose type is not `Int`, `Byte`, `Bool` or `Str`.
     * The subject is its name.
     */
    SEMANTIC_STATUS_CONSTANT_TYPE_INVALID,
    /**
     * The value of a typed constant is of another type, such as a string for an `Int`.
     * The subject is its name.
     */
    SEMANTIC_STATUS_CONSTANT_TYPE_MISMATCH,
    /**
     * An untyped integer that does not fit in the `Byte` that it must be, such as 300.
     * The subject is the name of the constant, or the first name of the comparison.
     */
    SEMANTIC_STATUS_CONSTANT_VALUE_NOT_REPRESENTABLE,
    /**
     * A `defer` inside the statement of another `defer`.
     * The subject is the inner `defer`.
     */
    SEMANTIC_STATUS_DEFER_NESTED,
    /**
     * A `defer` of a statement that cannot be deferred:
     * a variable definition, which would be gone as soon as it is made, or a `return`, a `break` or
     * a `continue`, which would leave the block while it is being left.
     * The subject is the `defer`.
     */
    SEMANTIC_STATUS_DEFER_STATEMENT_INVALID,
    SEMANTIC_STATUS_DEFINITION_NAME_DUPLICATE,
    /**
     * A contextless procedure that uses `context`, or that calls a procedure that takes it.
     * The subject is the name that it uses.
     */
    SEMANTIC_STATUS_CONTEXT_MISSING,
    /**
     * Two members of one enum with the same name.
     * The subject is the second one.
     */
    SEMANTIC_STATUS_ENUM_MEMBER_DUPLICATE,
    /**
     * Two fields of one struct with the same name.
     * The subject is the second one.
     */
    SEMANTIC_STATUS_FIELD_NAME_DUPLICATE,
    /**
     * A second `import foreign` of one target, `js` or `libc`.
     * The subject is the name of its object for `js`, and the word `libc` for `libc`.
     */
    SEMANTIC_STATUS_FOREIGN_IMPORT_DUPLICATE,
    /**
     * A foreign procedure without an `import foreign` of its target before it.
     * The subject is its name.
     */
    SEMANTIC_STATUS_FOREIGN_IMPORT_MISSING,
    /**
     * A global variable without the `static` attribute.
     * The subject is its name.
     */
    SEMANTIC_STATUS_GLOBAL_NOT_STATIC,
    /**
     * The initial value of a global variable is not known when the program is compiled.
     * The subject is the name of the global variable.
     */
    SEMANTIC_STATUS_GLOBAL_VALUE_NOT_CONSTANT,
    SEMANTIC_STATUS_IDENTIFIER_UNKNOWN,
    /**
     * A `break` that is not in a loop or a scope.
     */
    SEMANTIC_STATUS_BREAK_OUTSIDE_SCOPE,
    /**
     * A `break` or a `continue` inside a deferred statement that leaves it, or goes on with a loop
     * around it.
     * The subject is the word of the jump.
     */
    SEMANTIC_STATUS_JUMP_OUT_OF_DEFER,
    /**
     * A `continue` that is not in the block of a loop.
     */
    SEMANTIC_STATUS_JUMP_OUTSIDE_LOOP,
    /**
     * A statement with the label of a statement around it.
     */
    SEMANTIC_STATUS_LABEL_DUPLICATE,
    /**
     * A `continue` with the label of a statement that is not a loop.
     */
    SEMANTIC_STATUS_LABEL_NOT_LOOP,
    /**
     * A `break` or a `continue` with a label that no statement around it has.
     */
    SEMANTIC_STATUS_LABEL_UNKNOWN,
    /**
     * An attribute of a match statement that the language does not have, which has `partial` only.
     * The subject is the attribute.
     */
    SEMANTIC_STATUS_MATCH_ATTRIBUTE_UNKNOWN,
    SEMANTIC_STATUS_OK,
    SEMANTIC_STATUS_PARAMETER_NAME_DUPLICATE,
    SEMANTIC_STATUS_PARAMETER_NAME_SHADOWS,
    /**
     * A `return` inside a deferred statement, which runs while the block is being left, maybe by
     * another `return`.
     * The subject is the word `return`.
     */
    SEMANTIC_STATUS_RETURN_IN_DEFER,
    /**
     * An argument that is not a type where a call gives a type to a type parameter, `$T: type_id`.
     * The subject is the name of the call.
     */
    SEMANTIC_STATUS_TYPE_ARGUMENT_INVALID,
    /**
     * A type is an argument of a call where a value is wanted.
     * The subject is the name of the call.
     */
    SEMANTIC_STATUS_TYPE_ARGUMENT_MISPLACED,
    SEMANTIC_STATUS_VARIABLE_NAME_DUPLICATE,
    SEMANTIC_STATUS_VARIABLE_NAME_SHADOWS,
    SEMANTIC_STATUS_DYNAMIC_ARRAY_UNINITIALIZED,
} Semantic_Status;

/**
 * On `SEMANTIC_STATUS_OK`, `bindings` is the filled start of the binding buffer, as
 * `Semantic_Binding` elements, with one element per syntax tree node: the element at the index of a
 * node is what that node stands for, if it is an `AST_NODE_TYPE_IDENTIFIER`, or what it calls, if
 * it is an `AST_NODE_TYPE_CALL`, which is a binding of the kind `SEMANTIC_BINDING_KIND_CONSTANT`
 * whose target is the definition of the procedure, or the variable, parameter or global variable
 * that holds the pointer to a procedure that is called. Any other node has the kind
 * `SEMANTIC_BINDING_KIND_NONE`. `constants` is the filled start of the constant buffer, as
 * `Constant_Value` elements, with one element per node: what is known about the node when the
 * program is compiled, see `constant_evaluate`. Every expression that can be a constant, and the
 * definition of every constant that is a value, has `CONSTANT_STATUS_OK` or
 * `CONSTANT_STATUS_NOT_CONSTANT`, and any other node has `CONSTANT_STATUS_UNKNOWN`, which is not a
 * constant either. Otherwise the lengths of both are zero
 * and `subject` is the name that the error is about, as a view into the source that the syntax tree
 * was parsed from, so the caller can work out the position.
 */
typedef struct {
    Array_Slice bindings;
    Array_Slice constants;
    // The definitions of the module by their names, the constants and the global variables, with
    // the node of each as the value. It is in the buffer of the names, and has no names when the
    // status is not `SEMANTIC_STATUS_OK`.
    Name_Table definitions;
    Str subject;
    Semantic_Status status;
} Semantic_Result;

/**
 * Resolves the names of the syntax tree below `root`, which must be the `AST_NODE_TYPE_MODULE`
 * node of a successful `parse`, and works out the values that are known when the program is
 * compiled. `nodes` holds `Ast_Node` elements. The bindings are written to `binding_buffer`, which
 * holds `Semantic_Binding` elements, and the values to `constant_buffer`, which holds
 * `Constant_Value` elements, and both must have room for one per node. `text_buffer` holds bytes:
 * the text of the strings that `++` makes is written there, and the string literal after each `++`
 * views it, see `AST_NODE_TYPE_CONCATENATION`, so it must live as long as the syntax tree is used.
 *
 * There are two scopes. The module scope has the name of every constant definition and of every
 * global variable, and a definition can be used anywhere in the module, also above where it is
 * defined. A global variable can be assigned to, like a variable, and keeps its value between the
 * calls of the procedures. The attributes of a global variable must be known and must not repeat,
 * and one of them must be `static`, because a global variable has static storage duration. The
 * scope of a procedure is inside the module scope and has the names of its parameters and of its
 * variables. A variable can be used only below its definition, and not in its own initial value.
 * The blocks of
 * an if statement are scopes inside the scope of the procedure: a variable that is defined in a
 * block can be used only in the rest of that block, including the blocks inside it, and not after
 * the block ends. The iterator of a for statement is a variable that is in scope in the block of
 * the statement only, not in its range, and it cannot be assigned to. A name is looked up in the
 * innermost scope that uses it first, and then in the scopes around it, up to the module scope.
 * The blocks of the cases of a match statement are scopes in the same way, and the names in its
 * subject and its patterns are looked up where the statement is. Its only attribute is `partial`,
 * and what the attribute and the patterns mean depends on the type of the subject, which is for
 * the target to check.
 *
 * A constant can be an enum, such as `Color :: enum Int -> ...`, which is a type like a struct: it
 * has its name in the module scope, and is not counted among the constants either. The members of
 * an enum are not names in a scope, and must only differ from each other in the enum. A constant
 * can also be the member of an enum, such as `DEFAULT :: Color.RED`, which is a constant like the
 * others, and the name of its enum is bound as the name in any use, to the constant of the enum.
 * Whether that is an enum, and whether it has the member, is for the target to check.
 *
 * A constant can be a value that is known when the program is compiled, such as `LIMIT :: 100`,
 * `GREETING :: "Hello"` or `DOUBLE :: LIMIT * 2`, which can be given a type, as in
 * `LIMIT : Byte : 100`. Its names are in the module scope, and it must be a constant expression,
 * see `constant_evaluate`, and so must the initial value of a global variable, except the
 * information about a type. Every expression of the program that can be a constant is evaluated, so
 * that an error in a constant part of it, such as a division by zero or an operand of the wrong
 * kind, is found here and not when the program runs.
 *
 * A constant can be a struct, such as `Person :: struct -> ...`. It has its name in the module
 * scope like any other constant, but it is a type and not a value, so it is not counted among the
 * constants that the `position` of a binding is the place of. The names of the fields of a struct
 * are not names in a scope, and must only differ from each other in the struct. The names of types
 * and of the fields of a literal or an access are not looked up here, because whether they stand
 * for something is for the target to check.
 *
 * Foreign procedures, which a `foreign js ->` or `foreign libc ->` block declares, are constants
 * like the others and are called the same way. They need an `import foreign js "name"` or `import
 * foreign libc`, the one of their own target, that says where they come from, once for each target
 * and above all of its procedures, because the object that `js` names is where the target looks for
 * every one of them.
 *
 * The name in a call, such as `f(1)`, must stand for a constant that is a procedure, or for a
 * variable, a parameter or a global variable, which holds a pointer to a procedure. A name is
 * looked up like any other use of a name. Whether the variable does hold a pointer to a procedure
 * is for the target to check, because it depends on the type. The name of a procedure that is not
 * called but used as a value, such as `p := f`, is an `AST_NODE_TYPE_IDENTIFIER` that is bound to
 * the constant, and what that is worth is for the target to tell as well.
 *
 * A scope statement is a block of its own, and a `break` leaves the innermost loop or scope that it
 * is in, also when it is in the block of an if statement inside it, which is not one to leave. A
 * `break` with a label leaves the scope, loop or if statement with that label, which must be around
 * it. Labels are separate from the other names, but a statement cannot have the label of a
 * statement around it. A `continue` must be in the block of a for statement or a loop, and goes on
 * with the innermost one, also when scopes are in between, or with the loop that has its label. The
 * jump is bound to the statement that it leaves or goes on with, see
 * `SEMANTIC_BINDING_KIND_JUMP_TARGET`.
 *
 * A `defer` takes an assignment, a call, or an if, for, loop or scope statement, with or without a
 * label, and not a variable definition, a `return`, a `break` or a `continue`. The deferred
 * statement runs while its block is being left, so it cannot leave anything itself: a `return` in
 * it, a `break` or a `continue` in it whose target is around the `defer`, and a `defer` in it are
 * errors. Its names are looked up where the `defer` is, like the names of any other statement.
 *
 * An assignment, such as `x += 1`, uses the name that it assigns to like any other use of a name,
 * and the name must stand for a variable or a global variable: a parameter or a constant cannot be
 * assigned to. The same goes for the name that a field is assigned to through, as in `p.age = 1`.
 * Assigning through a pointer, as in `p^ = 1` or `p.age = 1`, changes what `p` points to and not
 * `p`, so `p` can be a parameter. For that reason only a name that is assigned to as a whole is
 * checked here, and not the name that a field is assigned through: whether `p.age = 1` assigns to
 * `p` or to what it points to is for the target to tell, from the type. An operand of `@` that is
 * a variable, or a field of one, marks the variable as having its address taken, see
 * `Semantic_Binding`.
 *
 * A name cannot be declared again where it is already visible, so a name has one meaning
 * everywhere it can be used, and there is no shadowing. Two definitions cannot have one name, two
 * parameters of a procedure cannot, and a parameter cannot have the name of a constant or of a
 * global variable. A variable cannot have the name of a constant, of a global variable, of a
 * parameter or of a variable that is in scope where it is
 * defined. Two blocks that are not inside each other can have a variable of one name each, because
 * neither is in scope in the other. A name that no scope has is an error as well.
 *
 * A call gives a type as an argument only to a type parameter of the type `type_id` of a
 * polymorphic procedure, when it gives every parameter, and to `make`. A name there is the name of
 * a type, and it becomes the `AST_NODE_TYPE_TYPE_NAME` that it is, before it is looked up as a name
 * of a value. Any other type that is an argument is an error, and so is a value where a type is
 * wanted. Which types a polymorphic definition is given is worked out later, see `specialize`.
 *
 * Apart from the values of constants, the analysis is about names only. It does not know what a
 * type is, so whether the value that a name stands for is of the right type is for the target to
 * check, and so is whether a constant fits in the type that its place wants.
 */
Semantic_Result semantic_analyze(Array_Slice nodes, Ast_Node_Index root, size_t imported_end,
                                 Array_Slice binding_buffer, Array_Slice constant_buffer,
                                 Array_Slice text_buffer, Array_Slice name_buffer);

/**
 * Returns whether `name` is the name of a built-in procedure, which is called like any procedure
 * but is not defined in the program, such as `length_of`, `str_to_c_str`, and `make` and
 * `destroy`, which allocate the elements of an array slice and give them back. The analysis does
 * not bind the call of a built-in procedure to a definition, so
 * its binding keeps the kind `SEMANTIC_BINDING_KIND_NONE`, and the target knows what the call means
 * from the name. A definition of the program with the same name is called instead, because a name
 * has one meaning and the program's own is looked up first.
 */
bool semantic_is_built_in_procedure(Str name);

#endif // MIALU_H_SEMANTIC
