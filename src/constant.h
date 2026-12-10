#ifndef MIALU_H_CONSTANT
#define MIALU_H_CONSTANT

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <mialu/ast.h>
#include <mialu/semantic.h>

enum {
    /**
     * The deepest that the evaluation goes:
     * operators inside each other, and the constants that a name leads to, which take two places
     * each, the name and the definition.
     * The evaluation keeps this path in a fixed array instead of calling itself.
     * It is the bound of the WebAssembly target for an expression as well, so that a constant is
     * never too deep for a target that could write the same expression.
     */
    CONSTANT_EXPRESSION_DEPTH_MAX = 1024,
};

/**
 * The memory that the text of the strings that are made when the program is compiled is written to,
 * which is the result of every `++`. `bytes` has `size_bytes` bytes, and `length` is how many of
 * them are used, which the caller sets to zero before the first evaluation. The text of a result
 * stays there as long as the syntax tree is used, because the string literal that holds it views
 * it.
 */
typedef struct {
    char *bytes;
    size_t size_bytes;
    size_t length;
} Constant_Text;

/**
 * The type of a value that is known when the program is compiled. A literal has an untyped type: it
 * has a kind, a number, a truth value or a string, but no size, so it becomes the type that the
 * place it is used in wants, when its value fits in that type. A constant that is defined with a
 * type, such as `LIMIT : Byte : 200`, has that type, as any other value does, and does not change.
 * Alphabetical, because nothing depends on the order.
 */
typedef enum {
    CONSTANT_TYPE_BOOL,
    CONSTANT_TYPE_BYTE,
    /**
     * A constant that has one of the types of C: `C_Bool`, `C_Double`, `C_Float`, `C_Int` or
     * `C_UInt`, whose values are those of `Bool`, `F64`, `F32`, `I32` and `U32`, see
     * `constant_type_base`, and which are types of their own.
     */
    CONSTANT_TYPE_C_BOOL,
    CONSTANT_TYPE_C_DOUBLE,
    CONSTANT_TYPE_C_FLOAT,
    CONSTANT_TYPE_C_INT,
    CONSTANT_TYPE_C_UINT,
    /**
     * A constant that is defined with the type `F32`, or arithmetic of one with an untyped float.
     * Its value is a number that an `F32` can hold.
     */
    CONSTANT_TYPE_F32,
    /**
     * A constant that is defined with the type `F64`, or arithmetic of one with an untyped float.
     */
    CONSTANT_TYPE_F64,
    /**
     * A constant that is defined with the type `I8` or `I16`, or arithmetic of one with an untyped
     * integer. Its value is a number that the type holds.
     */
    CONSTANT_TYPE_I16,
    CONSTANT_TYPE_I8,
    /**
     * A constant that is defined with the type `I32`, or arithmetic of one with an untyped integer.
     * Its value is a number from -2147483648 to 2147483647.
     */
    CONSTANT_TYPE_I32,
    /**
     * A constant that is defined with the type `I64`, or arithmetic of one with an untyped integer.
     * Its value is any number that an `Int` holds.
     */
    CONSTANT_TYPE_I64,
    CONSTANT_TYPE_INT,
    /**
     * A constant that is defined with the type `Rune`, whose code point is in `integer`.
     * A rune has no arithmetic, and no untyped integer is one.
     */
    CONSTANT_TYPE_RUNE,
    CONSTANT_TYPE_STR,
    /**
     * A constant that is defined with the type `U8` or `U16`, or arithmetic of one with an untyped
     * integer. Its value is a number that the type holds.
     */
    CONSTANT_TYPE_U16,
    CONSTANT_TYPE_U8,
    /**
     * A constant that is defined with the type `U32`, or arithmetic of one with an untyped integer.
     * Its value is a number from 0 to 4294967295.
     */
    CONSTANT_TYPE_U32,
    /**
     * A constant that is defined with the type `U64`, or arithmetic of one with an untyped integer.
     * Its value is a number from 0 to 9223372036854775807, which is as far as the 64 bits of
     * `integer` go, so a constant is not larger than an `Int` is.
     */
    CONSTANT_TYPE_U64,
    /**
     * `true`, `false`, a comparison of constants, and `and`, `or` and `not` of untyped truth
     * values.
     */
    CONSTANT_TYPE_UNTYPED_BOOL,
    /**
     * A float literal, and arithmetic of untyped floats.
     * Its value is a `double`.
     */
    CONSTANT_TYPE_UNTYPED_FLOAT,
    /**
     * An integer literal, and arithmetic of untyped integers.
     */
    CONSTANT_TYPE_UNTYPED_INTEGER,
    /**
     * A rune literal, such as `'A'`, whose code point is in `integer`.
     * It is a `Rune`, or a `Byte` where one is wanted and it is in the ASCII range, see
     * `constant_is_byte`.
     */
    CONSTANT_TYPE_UNTYPED_RUNE,
    /**
     * A string literal.
     */
    CONSTANT_TYPE_UNTYPED_STRING,
} Constant_Type;

// Alphabetical, because nothing depends on the order.
typedef enum {
    /**
     * A constant that is defined in terms of itself, through any number of others.
     * `error` is the name where the circle closes.
     */
    CONSTANT_STATUS_CYCLE,
    /**
     * The expression, with the constants that it goes through, is deeper than
     * `CONSTANT_EXPRESSION_DEPTH_MAX`.
     * `error` is the node where the limit was reached.
     */
    CONSTANT_STATUS_DEPTH_EXCEEDED,
    /**
     * A division by zero, which has no value, also of floats, which have an infinity for it in a
     * running program but not in a constant.
     * `error` is the division.
     */
    CONSTANT_STATUS_DIVISION_BY_ZERO,
    /**
     * The definition of a constant whose value is being worked out.
     * Meeting it again means that its value depends on itself.
     * No entry has it once the evaluation that set it is done.
     */
    CONSTANT_STATUS_EVALUATING,
    /**
     * Not every part of the expression is known when the program is compiled, such as a variable or
     * a call, so it is not a constant.
     * That is not an error in a procedure, where the value is computed when the program runs, but
     * it is one for the value of a constant.
     */
    CONSTANT_STATUS_NOT_CONSTANT,
    CONSTANT_STATUS_OK,
    /**
     * An operator is given operands that it does not take, such as `true + 1`, a typed `Byte` in
     * arithmetic, an `Int` and a `Byte` together, two strings in a comparison, or a number for
     * `++`.
     * `error` is the operator.
     */
    CONSTANT_STATUS_OPERAND_TYPE_INVALID,
    /**
     * A result that does not fit in a 64-bit `Int`, or a float result that is infinite.
     * Constant arithmetic does not wrap around as the arithmetic of a running program does, because
     * the number is wrong as soon as it would.
     * `error` is the operator.
     */
    CONSTANT_STATUS_OVERFLOW,
    /**
     * A shift by a count that is below zero, which has no value.
     * `error` is the count.
     */
    CONSTANT_STATUS_SHIFT_COUNT_NEGATIVE,
    /**
     * The text of the strings that `++` joins does not fit in the `Constant_Text` any more.
     * `error` is the operator.
     */
    CONSTANT_STATUS_TEXT_TOO_LONG,
    /**
     * A typed constant whose type is not `Int`, `I32`, `I64`, `U32`, `U64`, `Byte`, `Rune`, `F32`,
     * `F64`, `Bool` or `Str`, which are the types that a constant can have.
     * `error` is the definition.
     */
    CONSTANT_STATUS_TYPE_INVALID,
    /**
     * A value that is not of the type that it is given, such as a string for a constant of type
     * `Int`, or a typed `Int` for one of type `Byte`.
     * `error` is the definition.
     */
    CONSTANT_STATUS_TYPE_MISMATCH,
    /**
     * A node that was not evaluated.
     * Every entry of the table starts with it.
     */
    CONSTANT_STATUS_UNKNOWN,
    /**
     * An untyped integer that does not fit in the `Byte` that it becomes, such as 300, in the value
     * of a constant of type `Byte` or compared with a typed `Byte` constant, and an untyped float
     * that is above the largest `F32` in a constant of type `F32` or compared with a typed `F32`
     * constant.
     * `error` is the definition or the comparison.
     */
    CONSTANT_STATUS_VALUE_NOT_REPRESENTABLE,
} Constant_Status;

/**
 * What the evaluation found out about one node. On `CONSTANT_STATUS_OK`, `type` is the type of the
 * value, `integer` is the number of an integer and 1 or 0 for `true` or `false`, and `string` is
 * the string literal of a string, whose bytes the targets already have, or `AST_NODE_INDEX_NONE`
 * when the value is not a string. The string literal of the result of a `++` is the one that comes
 * right after it, see `AST_NODE_TYPE_CONCATENATION`. On an error `error` is the node that the error is about, see
 * `Constant_Status`, and is `AST_NODE_INDEX_NONE` otherwise. `floating` is the number of a float,
 * which is the value that an `F32` holds when the type is `CONSTANT_TYPE_F32`, and is zero for
 * the types that are not floats.
 */
typedef struct {
    double floating;
    int64_t integer;
    Ast_Node_Index string;
    Ast_Node_Index error;
    Constant_Type type;
    Constant_Status status;
} Constant_Value;

/**
 * Works out whether `expression`, a node of the syntax tree in `nodes`, is a constant, and its
 * value, and writes that to `values`, which has one `Constant_Value` for each node, together with
 * what it found out about every node below it and every constant that it uses. `bindings` resolves
 * the names, one element per node, as `semantic_analyze` gives them. `text` is where the strings
 * that `++` makes are written, and the string literal after each `++` is given its text, which is
 * why `nodes` is not constant. Every entry of `values` must
 * start as `CONSTANT_STATUS_UNKNOWN`, and an entry that is filled is not worked out again, so that
 * each node is evaluated once however many times it is used: the value of `B :: A + A` does not
 * work out `A` twice. Returns the entry of `expression`.
 *
 * An expression is a constant when it is a literal, the name of a constant whose value is one, or
 * an operator whose operands are constants: arithmetic of integers or of floats, a comparison, and
 * `and`, `or` and `not` of truth values, and `++` of strings and runes, and the cast of a rune
 * to an integer type, `cast(Int)' '`, which has the type that it names, and for a `Byte` is an
 * error when the character is above 255. Anything else, such as a variable, a call or `nil`, is
 * `CONSTANT_STATUS_NOT_CONSTANT`. The definition of a constant, an
 * `AST_NODE_TYPE_CONSTANT_DEFINITION`, can be evaluated too, and its entry is the value that a use
 * of its name has, which is its value converted to its type when it has one.
 *
 * Arithmetic is exact, so a step whose result does not fit in 64 bits, or that divides by zero, is
 * an error rather than a number that wrapped around or a trap. Arithmetic of floats is done with
 * `double` and then rounded to the type, which for `+`, `-`, `*` and `/` of `F32` values is the
 * correctly rounded result that the running program has, and for `F64` values is the result that
 * the program has. An untyped operand takes the type
 * of a typed one, if it fits in it, so `LIMIT + 1` is an `Int` when `LIMIT : Int : 5`, and two
 * untyped operands give an untyped result. A comparison gives an untyped truth value, so that it
 * can be used wherever a `Bool` is.
 *
 * `++` joins strings: a string with a string, or with a rune, which is written as its UTF-8 bytes,
 * on either side. The result is an untyped string unless an operand is a `Str`, and then it is a
 * `Str`. A rune with a rune is not joined, and neither is a number. The result is one string, so it
 * can be an operand of `++` again.
 *
 * The operands are worked out from left to right, and an operator is not a constant as soon as an
 * operand is not, so an error in an operand of an expression that is not a constant, such as the
 * `1 / 0` of `x + 1 / 0`, is in the entry of that operand only. The analysis evaluates every
 * operator of a program for that reason, so that a target that builds a program which passed it
 * finds only `CONSTANT_STATUS_OK` or `CONSTANT_STATUS_NOT_CONSTANT` in the entries that it reads.
 */
Constant_Value constant_evaluate(Ast_Node *nodes, size_t node_count,
                                 Semantic_Binding const *bindings, Constant_Value *values,
                                 Constant_Text *text, Ast_Node_Index expression);

/**
 * Returns whether the value of `definition`, an `AST_NODE_TYPE_CONSTANT_DEFINITION`, is an
 * expression, which must then be a constant: anything but a procedure, a struct, an enum, or the
 * member of an enum such as `Color.RED`, which is written as a field of the name of the enum.
 */
bool constant_definition_is_value(Ast_Node const *nodes, Ast_Node_Index definition);

/**
 * Returns `value`, which is `CONSTANT_STATUS_OK`, as a value of the type that the node `type` names,
 * as a typed constant takes its value: an untyped value is converted when it fits, and a typed one
 * must have the type already. A failure is about the node `place`: `CONSTANT_STATUS_TYPE_INVALID`
 * when no constant can have the type, whatever the value is, or that the value is not of it.
 */
Constant_Value constant_convert_to(Ast_Node const *nodes, Ast_Node_Index type,
                                   Ast_Node_Index place, Constant_Value value);

/**
 * Returns whether `value`, which must be `CONSTANT_STATUS_OK`, becomes a `Byte` where one is
 * wanted: an untyped integer from 0 to 255, or an untyped rune in the ASCII range, from 0 to 127,
 * which is the one byte that it is in UTF-8.
 */
bool constant_is_byte(Constant_Value value);

/**
 * Returns whether `value`, whose status is OK, is a string, typed or untyped, whose characters are
 * all in the ASCII range, from 0 to 127, so that it has one byte for each character. `nodes` are
 * the nodes that the literal of the string is one of.
 */
bool constant_is_ascii_string(Ast_Node const *nodes, Constant_Value value);
bool constant_is_i32(Constant_Value value);

/**
 * Returns whether `value`, which must be `CONSTANT_STATUS_OK`, is an untyped integer that fits in a
 * `U32`, which is a number from 0 to 4294967295, or in a `U64`, of which a constant holds the
 * numbers from 0 to 9223372036854775807, the ones that an `Int` holds too.
 */
bool constant_is_u32(Constant_Value value);

/**
 * Sets `*lowest` and `*highest` to the first and the last number of the integer type `type`, or of
 * the type that it works like, and returns true: a `Byte`, and a type that says its size. The
 * highest of a `U64` is the one that a constant can have. Returns false for every other type.
 */
bool constant_type_range(Constant_Type type, int64_t *lowest, int64_t *highest);

/**
 * Returns whether `name` is a built-in procedure that makes an integer of a smaller size of an
 * `Int`, such as `int_to_i32`, and sets `*target` to the type that it gives.
 */
bool constant_int_conversion_find(Str name, Constant_Type *target);
bool constant_is_u64(Constant_Value value);

/**
 * Returns whether `value`, which must be `CONSTANT_STATUS_OK`, is an untyped float that an `F32`
 * can hold, which is every number up to the largest `F32`, about 3.4e38, so that it becomes one
 * where an `F32` is wanted. Numbers with more digits than an `F32` has are rounded, so they hold.
 */
bool constant_is_f32(Constant_Value value);

/**
 * Returns the type whose values a type of C has: `F64` for `C_Double`, `F32` for `C_Float`, `I32`
 * for `C_Int` and `U32` for `C_UInt`, and any other type as it is. The arithmetic and the range of
 * a type of C are those of its base, and it is not the same type.
 */
Constant_Type constant_type_base(Constant_Type type);

/**
 * Returns whether `type` is a type of C.
 */
bool constant_type_is_c(Constant_Type type);

/**
 * Returns whether `value`, which must be `CONSTANT_STATUS_OK`, is an untyped number that becomes
 * the type of C `target`: an untyped integer that is in its range, which every integer is for the
 * floats, or an untyped float that is in its range, which for `C_Int` and `C_UInt` has no
 * fraction either, such as `2.0`. A number with more digits than a float has is rounded.
 */
bool constant_fits_c(Constant_Type target, Constant_Value value);

/**
 * Returns `value`, for which `constant_fits_c` is true or which has the type already, as a value of
 * the type of C `target`: an integer type has the number in `integer`, and a float type in
 * `floating`, rounded to an `F32` for a `C_Float`.
 */
Constant_Value constant_to_c(Constant_Type target, Constant_Value value);

/**
 * Returns the type that a value of `type` has where nothing says which type it should be, such as
 * the value of `x := 42`: `Int` for an untyped integer, `F64` for an untyped float, `Bool` for an
 * untyped truth value and `Str` for an untyped string. A typed value keeps its type.
 */
Constant_Type constant_type_default(Constant_Type type);

/**
 * A built-in procedure that makes a value of a type of C of a number, such as `try_i64_to_c_int`.
 * It gives two values: the value of `result` that has the number, which is 0 when there is none,
 * and a `Bool` that says whether there is one.
 */
typedef struct {
    char const *name;
    /**
     * The signature as it is shown to the one who writes the program, such as
     * `proc(number: I64) (C_Int, Bool)`.
     */
    char const *signature;
    /**
     * The name of `result`, such as `C_Int`.
     */
    char const *result_name;
    Constant_Type parameter;
    Constant_Type result;
} Constant_C_Conversion;

/**
 * Returns the built-in procedure that makes a type of C that `name` is the name of, or NULL when
 * there is none.
 */
Constant_C_Conversion const *constant_c_conversion_find(Str name);

#endif // MIALU_H_CONSTANT
