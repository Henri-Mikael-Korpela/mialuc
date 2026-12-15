#ifndef MIALU_H_SPECIALIZE
#define MIALU_H_SPECIALIZE

#include <stdbool.h>
#include <stdint.h>

#include <mialu/array_slice.h>
#include <mialu/ast.h>
#include <mialu/semantic.h>
#include <mialu/str.h>

/**
 * Specialization makes a program without polymorphic definitions of one that has them, so that the
 * targets never meet a type parameter, see `ast_definition_is_polymorphic`. Each call of a
 * polymorphic procedure gets a copy of the procedure, a specialization, in which every type
 * parameter is the type that the call gives it, and each use of a polymorphic struct with type
 * arguments, such as `Pair(Int)`, gets a copy of the struct in which the type parameters are the
 * arguments. Calls and uses that give the same types share one copy. The name of a copy is the name
 * of the definition and the types between parentheses, such as `add(Int)` and `Pair(Int)`, which no
 * name of the program can be, so the copies are definitions of the program like any other, which
 * the analysis and the targets know nothing more about.
 *
 * A call of a procedure group, `proc { first, second }`, is given the name of the one member that
 * takes its arguments best, see `specialize_group_resolve`, before anything else is done with it,
 * and the groups are left out of the tree, like the polymorphic definitions.
 *
 * Specialization also does the reflection that depends on what the types are, so that the targets
 * never meet it either:
 *
 * - `for id in type_info_of(S).member_ids ->` becomes one `if true ->` for each field of the
 *   struct `S`, in the order of the fields, whose block is a copy of the block of the loop in which
 *   `x.{id}` is the field access `x.name` and `type_of(id)` is the type of the field.
 * - `match type_of(x) ->` becomes `if true ->` with the block of the case of the type of `x`.
 * - `type_of(x)` that a call gives a type parameter becomes the type of `x`.
 * - `type_info_of(S).name` becomes a string literal, and `length_of(type_info_of(S).member_ids)`
 *   an integer literal.
 *
 * Maps are made of the same: `map[K]V` is the polymorphic struct `mu.Map(K, V)` of the library
 * `mu:map`, and what a program does with a map is a call of a polymorphic procedure of it, so that
 * the targets never meet a map either.
 *
 * The types that a call gives are deduced from its arguments: the type of each argument, which is
 * worked out as text, is matched with the type of its parameter, in which a type parameter stands
 * for any one type. `sum(values)` with `values: []Int` and `sum :: proc(values: []$T) T` gives `T`
 * the type `Int`. A call can give the type parameters that are given as types, `$T: type_id`, as
 * types instead, when it gives every parameter, as in `zero(Int)`. The type of an argument that is
 * a call of a polymorphic procedure is only known once that call is specialized, and the copies of
 * the procedures have calls of their own, so the work is done in rounds: each round finds what is
 * new, makes a new tree with the copies, and analyzes it, until nothing is new.
 */

// Alphabetical, because nothing depends on the order.
typedef enum {
    /**
     * The call of a polymorphic procedure has neither as many arguments as the procedure has
     * parameters, nor as many as it has parameters that are not types.
     * The subject is the name of the call.
     */
    SPECIALIZE_STATUS_ARGUMENT_COUNT_MISMATCH,
    /**
     * A call with named arguments gives no argument for a parameter that has no default value.
     * The subject is the name of the call and `detail` the name of the parameter.
     */
    SPECIALIZE_STATUS_ARGUMENT_MISSING,
    /**
     * The default value of a parameter is a constant that is not of the type of the parameter,
     * as `alpha: F64 = 1` has an integer for a float.
     * The subject is the name of the parameter and `detail` the name of its type.
     */
    SPECIALIZE_STATUS_ARGUMENT_DEFAULT_MISMATCH,
    /**
     * A named argument has the name of no parameter of the procedure.
     * The subject is the name of the argument and `detail` the name of the procedure.
     */
    SPECIALIZE_STATUS_ARGUMENT_NAME_UNKNOWN,
    /**
     * A named argument is in a call of something whose parameters have no names or have no default
     * values to give: a pointer to a procedure, a built-in procedure, or a procedure that has a type
     * parameter, `$T: type_id`.
     * The subject is the name of the call.
     */
    SPECIALIZE_STATUS_ARGUMENT_NAME_UNSUPPORTED,
    /**
     * A parameter is given an argument twice: by its position and by its name, or by its name
     * twice.
     * The subject is the name of the argument and `detail` the name of the procedure.
     */
    SPECIALIZE_STATUS_ARGUMENT_REPEATED,
    /**
     * An argument whose type is not of the form of the type of its parameter, such as an `Int` for
     * `[]$T`.
     * The subject is the name of the call.
     */
    SPECIALIZE_STATUS_ARGUMENT_TYPE_MISMATCH,
    /**
     * The program needs more copies, or a larger tree, than the compiler makes, which a procedure
     * that calls itself with ever larger types does.
     * The subject is the name of the definition whose copy did not fit, and `number` the limit.
     */
    SPECIALIZE_STATUS_LIMIT,
    /**
     * `delete_key` is not given a pointer to a map and a key.
     * The subject is the name of the call.
     */
    SPECIALIZE_STATUS_DELETE_KEY_INVALID,
    /**
     * The value of a key of a map is changed with `+=` or another compound assignment.
     * The subject is the `[` of the subscript.
     */
    SPECIALIZE_STATUS_MAP_COMPOUND_ASSIGNMENT,
    /**
     * A component of a vector that is picked by an index that is only known when the program runs
     * is changed with `+=` or another compound assignment.
     * The subject is the `[` of the subscript.
     */
    SPECIALIZE_STATUS_VECTOR_COMPOUND_ASSIGNMENT,
    /**
     * A subscript of a vector with an index that is known when the program is compiled and that
     * the vector has no component at.
     * The subject is the `[` of the subscript and `number` the dimension of the vector.
     */
    SPECIALIZE_STATUS_VECTOR_INDEX_OUT_OF_RANGE,
    /**
     * The type of the keys of a map is not one that a map can have.
     * The subject is the type of the map, or the type of the keys of a literal, and `detail` the
     * type of the keys.
     */
    SPECIALIZE_STATUS_MAP_KEY_TYPE_INVALID,
    /**
     * A match of a type, `match type_of(x) ->`, has an attribute.
     * The subject is the attribute.
     */
    SPECIALIZE_STATUS_MATCH_ATTRIBUTE_INVALID,
    /**
     * A member of a struct does not have the attribute that `type_member_get_attr` asks for.
     * The subject is the attribute and `detail` the name of the member.
     */
    SPECIALIZE_STATUS_MEMBER_ATTRIBUTE_MISSING,
    /**
     * A call of `type_member_get_attr` is not given the member ID of a loop and an attribute with
     * values, or its values are not all taken.
     * The subject is the name of the call.
     */
    SPECIALIZE_STATUS_MEMBER_ATTRIBUTE_CALL_INVALID,
    /**
     * The name between the braces of `x.{id}` is not a member ID.
     * The subject is the name.
     */
    SPECIALIZE_STATUS_MEMBER_ID_EXPECTED,
    /**
     * A member ID is used for something else than `x.{id}` and `type_of(id)`.
     * The subject is the use.
     */
    SPECIALIZE_STATUS_MEMBER_ID_MISPLACED,
    /**
     * `type_info_of(S).member_ids` is neither what a for statement goes through nor the argument of
     * `length_of`.
     * The subject is `member_ids`.
     */
    SPECIALIZE_STATUS_MEMBER_IDS_MISPLACED,
    /**
     * A loop over member IDs has a label, is deferred, or is left or continued with `break` or
     * `continue`, which the copies that take its place cannot do.
     * The subject is the name of the iterator, or the word of the jump.
     */
    SPECIALIZE_STATUS_MEMBER_LOOP_INVALID,
    SPECIALIZE_STATUS_OK,
    /**
     * The analysis of the program with its copies found an error, which `semantic` has.
     */
    SPECIALIZE_STATUS_SEMANTIC,
    /**
     * A call of a procedure group fits more than one of its procedures equally well.
     * The subject is the name of the call, `detail` the types of its arguments, and `other` and
     * `target` the names of two procedures that it fits.
     */
    SPECIALIZE_STATUS_PROCEDURE_GROUP_AMBIGUOUS,
    /**
     * No procedure of a procedure group takes the arguments of a call.
     * The subject is the name of the call and `detail` the types of its arguments.
     */
    SPECIALIZE_STATUS_PROCEDURE_GROUP_NO_MATCH,
    /**
     * A procedure group is used as a value, which has no type, because it is many procedures.
     * The subject is its name.
     */
    SPECIALIZE_STATUS_PROCEDURE_GROUP_NOT_CALLED,
    /**
     * A polymorphic procedure is used as a value, which has no type, because it is many procedures.
     * The subject is its name.
     */
    SPECIALIZE_STATUS_PROCEDURE_NOT_CALLED,
    /**
     * A struct that has no type parameters is given type arguments.
     * The subject is the type.
     */
    SPECIALIZE_STATUS_STRUCT_NOT_POLYMORPHIC,
    /**
     * A polymorphic struct is given another number of type arguments than it has type parameters,
     * which can be none.
     * The subject is the type, and `number` the number of type parameters.
     */
    SPECIALIZE_STATUS_STRUCT_TYPE_ARGUMENT_COUNT_MISMATCH,
    /**
     * The information about a type does not have a field, such as the `member_ids` of an enum or
     * of a struct with a union.
     * The subject is the field.
     */
    SPECIALIZE_STATUS_TYPE_INFO_FIELD_UNKNOWN,
    /**
     * `type_of` that is neither the subject of a match statement nor a type that a call gives a
     * type parameter.
     * The subject is the word `type_of`.
     */
    SPECIALIZE_STATUS_TYPE_OF_MISPLACED,
    /**
     * The type of the operand of `type_of` is not known, or it has no name and is given to a type
     * parameter.
     * The subject is the word `type_of`.
     */
    SPECIALIZE_STATUS_TYPE_OF_UNKNOWN,
    /**
     * The type that a type parameter is given is deduced as one type from one argument and as
     * another from another.
     * The subject is the name of the call, `detail` the type parameter, and `other` and `target`
     * the two types.
     */
    SPECIALIZE_STATUS_TYPE_PARAMETER_CONFLICT,
    /**
     * A type parameter is declared twice by one procedure or struct.
     * The subject is the second.
     */
    SPECIALIZE_STATUS_TYPE_PARAMETER_DUPLICATE,
    /**
     * A name with `$` before it outside of the type of a parameter of a procedure, which is where a
     * type parameter is declared.
     * The subject is the name.
     */
    SPECIALIZE_STATUS_TYPE_PARAMETER_MISPLACED,
    /**
     * The type of a type parameter cannot be deduced from the arguments of a call, because no
     * argument says it, or an argument has no type that is known.
     * The subject is the name of the call, and `detail` the type parameter.
     */
    SPECIALIZE_STATUS_TYPE_PARAMETER_UNDEDUCED,
    /**
     * A case of a match of a type names no type.
     * The subject is the name.
     */
    SPECIALIZE_STATUS_TYPE_PATTERN_UNKNOWN,
} Specialize_Status;

/**
 * Where a text that the specialization wrote came from: `text` is in the memory of the texts, and
 * `source` is the text of a source that it is made of, which an error about the text points at,
 * see `specialize_source_of`.
 */
typedef struct {
    Str text;
    Str source;
} Specialize_Text;

/**
 * The texts that the specialization writes: the names of the copies, the names that their calls
 * are given, and the types that are written as text with their type parameters replaced, all in
 * `bytes`, which has room for `size_bytes`, of which `length` are used. `entries` has room for
 * `entry_count_max` of `Specialize_Text`, one for each text, of which `entry_count` are used. The
 * texts must live as long as the tree that has them, so the memory is the caller's.
 */
typedef struct {
    char *bytes;
    Specialize_Text *entries;
    size_t size_bytes;
    size_t length;
    size_t entry_count;
    size_t entry_count_max;
} Specialize_Texts;

enum {
    /**
     * The most copies of polymorphic definitions, which is as many procedures as a target builds,
     * see `X64_CONSTANT_COUNT_MAX`.
     */
    SPECIALIZE_REQUEST_MAX = 16 * 1024,
};

/**
 * A copy of a polymorphic definition that the program needs: the origin of the definition, see
 * `Specialize_Result`, the types that its type parameters are, as one text of canonical types
 * separated by `, `, in the order that the type parameters are declared, and the name of the copy,
 * which is the name of the definition and the types between parentheses. Both texts are in the
 * texts of the specialization. A copy is made once, in the round that first needs it.
 */
typedef struct {
    Str arguments;
    Str name;
    Ast_Node_Index generic;
    bool is_emitted;
} Specialize_Request;

/**
 * The memory that the specialization works in, which the caller allocates once. Each holds as many
 * elements as the node buffer that the program was parsed into: `nodes` and `spare_nodes` are
 * `Ast_Node` elements, which the trees of the rounds alternate between, `origins` and
 * `spare_origins` are `Ast_Node_Index` elements, one for each node of the tree in the buffer of the
 * same name, `bindings` and `constants` are the `Semantic_Binding` and `Constant_Value` elements of
 * the analysis of each round, `text` holds the text of the strings that `++` makes in it,
 * `positions`, `ends` and `marks` are `Ast_Node_Index`, `Ast_Node_Index` and `uint32_t` elements,
 * one more than the nodes, for the copying of a tree, `rewrites` holds `Str` elements, one for
 * each node, `requests` holds `SPECIALIZE_REQUEST_MAX` `Specialize_Request` elements, one for
 * each copy that the program needs, and `names` is the name buffer of the analysis of each round.
 */
typedef struct {
    Array_Slice nodes;
    Array_Slice spare_nodes;
    Array_Slice origins;
    Array_Slice spare_origins;
    Array_Slice bindings;
    Array_Slice constants;
    Array_Slice text;
    Array_Slice positions;
    Array_Slice ends;
    Array_Slice marks;
    Array_Slice rewrites;
    Array_Slice requests;
    Array_Slice names;
} Specialize_Buffers;

enum {
    /**
     * Bounds the text that says what a call gives and what the procedure takes, in bytes.
     */
    SPECIALIZE_CALL_NOTE_SIZE_BYTES = 512,
    /**
     * Bounds the example of a struct literal that an error shows, in bytes.
     */
    SPECIALIZE_FIELDS_HELP_SIZE_BYTES = 1536,
};

/**
 * What an error about the number of arguments of a call tells besides the call: `procedure` is the
 * name of the definition of the procedure that is called, a view of a source or of the texts of the
 * specialization, whose `bytes` is NULL when the call is not of a procedure that is defined, such
 * as a built-in one, and `note` holds `note_length` bytes of text with the number of arguments that
 * the procedure takes and the types of the ones that the call gives.
 */
typedef struct {
    Str procedure;
    size_t note_length;
    char note[SPECIALIZE_CALL_NOTE_SIZE_BYTES];
} Specialize_Call;

/**
 * What the specialization made. On `SPECIALIZE_STATUS_OK`, `nodes` is the tree without polymorphic
 * definitions, whose module is `root` and whose first node of the program is `imported_end`, and
 * `semantic` is its analysis, which the targets build from. `origins` holds an `Ast_Node_Index` for
 * each node of it: the node of the tree that was given that it is a copy of, or
 * `AST_NODE_INDEX_NONE` for a node of a specialization, which is a node of a polymorphic
 * definition. A program without polymorphic definitions is the tree that was given, with its own
 * analysis, and its nodes are their own origins. Otherwise the result says what is wrong, see
 * `Specialize_Status`: `semantic` has the error of the analysis of a round, and the others have
 * `subject`, a view of a source or of `texts`, see `specialize_source_of`, and the other texts and
 * `number` that the status says.
 */
typedef struct {
    Array_Slice nodes;
    Array_Slice origins;
    Semantic_Result semantic;
    Str subject;
    Str detail;
    Str other;
    Str target;
    // Only given on `SPECIALIZE_STATUS_ARGUMENT_COUNT_MISMATCH`.
    Specialize_Call call;
    int64_t number;
    Ast_Node_Index root;
    size_t imported_end;
    Specialize_Status status;
} Specialize_Result;

/**
 * Makes the specializations of the program whose tree is `nodes`, with its module at `root` and its
 * first node of the program at `imported_end`, which `analyzed` is the successful analysis of. The
 * tree that is given is not changed, so that it can still be shown as it is written, see
 * `mialuc dump-types`. The memory is `buffers`, and the texts that are written go to `texts`.
 */
Specialize_Result specialize(Array_Slice nodes, Ast_Node_Index root, size_t imported_end,
                             Semantic_Result analyzed, Specialize_Buffers buffers,
                             Specialize_Texts *texts);

/**
 * Describes in `call` the call whose name is `name`, a view that a call of the tree `nodes` has,
 * which `semantic` is the analysis of, for an error about the number of its arguments.
 */
void specialize_call_describe(Array_Slice nodes, Semantic_Result semantic, Str name,
                              Specialize_Call *call);

/**
 * Describes in `call` the definition of variables or the assignment whose number of names is not
 * the number of values that it is given, for an error about it. `subject` is a view that the tree
 * `nodes` has: the name of the call that gives the values, or the first name of a definition whose
 * value is not a call. The note has the types of the values and the names that take them.
 * `written` is the tree before the specialization, which has the polymorphic definitions, so that
 * the procedure of a copy is shown where it is written.
 */
void specialize_results_describe(Array_Slice nodes, Semantic_Result semantic, Array_Slice written,
                                 Str subject, Specialize_Call *call);

/**
 * What an error about the fields that a struct literal does not give tells besides the literal:
 * `name` is the name of the definition of the struct, `last_field` the name of its last field, so
 * that all of the struct can be shown, and `note` holds `note_length` bytes of text that names the
 * missing fields and their types. `help` holds `help_length` bytes of text with an example of the
 * literal that gives the missing fields their default values, one on each line.
 */
typedef struct {
    Str name;
    Str last_field;
    size_t note_length;
    char note[SPECIALIZE_CALL_NOTE_SIZE_BYTES];
    size_t help_length;
    char help[SPECIALIZE_FIELDS_HELP_SIZE_BYTES];
} Specialize_Fields;

/**
 * Describes in `fields` the missing fields `missing` of a struct of the tree `nodes`. `written` is
 * the tree before the specialization, see `specialize_results_describe`.
 */
void specialize_fields_describe(Array_Slice nodes, Array_Slice written, Ast_Missing_Fields missing,
                                Specialize_Fields *fields);

/**
 * Returns the text of a source that `subject` stands for: `subject` itself when it is not one of
 * the texts that the specialization wrote, and otherwise the source that the text is made of, such
 * as the name of the call in the source for the name that the call of a copy is given, so that an
 * error about it points at the source. `texts` can be NULL.
 */
Str specialize_source_of(Specialize_Texts const *texts, Str subject);

#endif // MIALU_H_SPECIALIZE
