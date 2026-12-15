#include <assert.h>
#include <iso646.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <mialu/build-target-wasm.h>
#include <mialu/node-table.h>
#include <mialu/common_types.h>
#include <mialu/constant.h>
#include <mialu/semantic.h>

// The constants of the binary format are in wasm.h, because wasm-text.c reads what this writes.

enum {
    /**
     * The deepest expression that can be written.
     * The writer keeps the path from the root of the expression in a fixed array instead of
     * recursing.
     * Left associative operators nest to the left, so `a + b + c + ...` is as deep as it has
     * operators.
     * A longer chain is rejected.
     */
    WASM_EXPRESSION_DEPTH_MAX = 1024,
    /**
     * The most statement lists that can be open at once while the statements of a procedure are
     * written:
     * the body, and for each nested if statement the statement itself and its current block, which
     * is two for each of the blocks that the parser accepts inside each other, see
     * `AST_BLOCK_DEPTH_MAX`.
     * A deferred statement is written again where its block is left, at the depth of the jump that
     * leaves it, so on top of those come the frame of the jump and of the deferred statement, the
     * lists of the deferred statement, which is in at least one block already, and the frame of a
     * jump inside it, which does not write deferred statements, because a `defer` cannot be in
     * another.
     */
    WASM_STATEMENT_DEPTH_MAX = 4 * AST_BLOCK_DEPTH_MAX + 4,
    /**
     * The size of the stack in memory that the arrays of the running procedures are on.
     * Arrays are not in locals, because an array slice refers to elements by address.
     * A recursion that needs more traps, see `wasm_frame_enter`.
     */
    WASM_STACK_SIZE_BYTES = 1024 * 1024,
    /**
     * An element is an `Int`, which is 8 bytes.
     * The shift multiplies an index by that size, and is also the alignment of a load or a store of
     * an element, as a power of two.
     */
    WASM_ELEMENT_SIZE_BYTES = 8,
    /**
     * The values of a dynamic array where it is kept: the address of its elements, how many there
     * are, how many there is room for, and where `make` got them.
     */
    WASM_DYNAMIC_SLOT_COUNT = 4,
    WASM_ELEMENT_SIZE_SHIFT = 3,
    /**
     * The bytes of a `C_Float`, a `C_Int` and a `C_UInt` in memory.
     */
    WASM_C_WORD_SIZE_BYTES = 4,
    /**
     * The largest code point, which is what a `Rune` holds.
     */
    WASM_RUNE_MAX = 0x10FFFF,
    /**
     * The largest number a `Byte` holds.
     */
    WASM_BYTE_MAX = 255,
    /**
     * An element of the members of an enum is an `Enum_Member_Type_Info`, which has the name of the
     * member, a `Str` of two slots, and its number, an `Int` of one.
     * Every slot takes 8 bytes in memory, see `wasm_type_stride_bytes`.
     */
    WASM_ENUM_MEMBER_INFO_SLOT_COUNT = 3,
    /**
     * The most structs that are open at once while the fields of a struct are walked, which is how
     * far structs can be inside each other, as a field of a struct that is a struct.
     * A struct that has itself as a field is infinitely large, and is found by going deeper than
     * this.
     */
    WASM_STRUCT_DEPTH_MAX = 64,
    /**
     * The most fields that a walk over a struct visits.
     * Structs whose fields are structs with several fields of a struct each have more slots than
     * any module can use, and the walk must end.
     */
    WASM_STRUCT_STEP_MAX = 1 << 20,
    // The most definitions of the standard library that are left out for needing the C library,
    // see `wasm_omitted_collect`.
    WASM_OMITTED_COUNT_MAX = 64,
    /**
     * The heap that `make` and `destroy` use, see `wasm_build_heap_functions`.
     * Each block of it has a header of two 32-bit values before the elements:
     * the size of the block in bytes, and the address of the next block that is free, which only a
     * free block uses.
     * The size is a multiple of 8, so that the elements of every block are aligned like the
     * elements of the stack.
     */
    WASM_HEAP_FUNCTION_COUNT = 2,
    WASM_HEAP_GLOBAL_COUNT = 2,
    // The size of the context of the program in the memory: the 4 bytes of its pointer, and the
    // rest so that what comes after is aligned.
    WASM_CONTEXT_SIZE_BYTES = 48,
    WASM_CONTEXT_PIECE_OFFSET_BYTES = 32,
    WASM_HEAP_HEADER_SIZE_BYTES = 8,
    WASM_HEAP_HEADER_NEXT_OFFSET_BYTES = 4,
    WASM_HEAP_ALIGNMENT_BYTES = 8,
    /**
     * A page is 2 to the power of this, so a number of bytes is made a number of pages by a shift.
     */
    WASM_MEMORY_PAGE_SHIFT = 16,
};

// The globals of the heap, in the order of their indexes, see `wasm_heap_global_index`.
typedef enum {
    /**
     * The address after the last block, where the next block that is not reused starts.
     */
    WASM_HEAP_GLOBAL_END,
    /**
     * The address of the header of the first block that is free, or 0 when none is.
     */
    WASM_HEAP_GLOBAL_FREE,
} Wasm_Heap_Global;

// The functions of the heap, in the order of their indexes, see `wasm_heap_function_index`.
typedef enum {
    /**
     * Takes a size in bytes and gives the address of that many bytes that are zero.
     */
    WASM_HEAP_FUNCTION_ALLOCATE,
    /**
     * Takes an address that the first gave, or 0, and makes its block free.
     */
    WASM_HEAP_FUNCTION_FREE,
} Wasm_Heap_Function;

STATIC_ASSERT(WASM_MEMORY_PAGE_SIZE_BYTES == 1 << WASM_MEMORY_PAGE_SHIFT,
              wasm_memory_page_shift_is_size);

// What the walk over the slots of a struct answers when it has to stop, because the struct is
// inside itself or is too large.
static size_t const WASM_SLOT_COUNT_INVALID = SIZE_MAX;
// The bits of two `F64` numbers: infinity, and the number that follows the largest `F32`, which is
// 0x47EFFFFFE0000000. A number between them, without its sign, is finite and has no `F32`.
static int64_t const WASM_F64_INFINITY_BITS = 0x7FF0000000000000;
static int64_t const WASM_F64_ABOVE_F32_BITS = 0x47EFFFFFE0000001;

byte const WASM_MODULE_HEADER[8] = {0x00, 'a', 's', 'm', 0x01, 0x00, 0x00, 0x00};

/**
 * Where the module is written. A write that does not fit sets `is_overflowed` and the rest of the
 * writes are ignored, so the code that writes does not check after every byte. The flag is
 * checked once, when the module is finished.
 */
typedef struct {
    byte *bytes;
    size_t capacity;
    size_t length;
    bool is_overflowed;
} Wasm_Writer;

// Alphabetical, because nothing depends on the order. `WASM_VALUE_TYPE_NONE` is the result of a
// name that is not a type that the target has. An array is one 32-bit local that holds the address
// of its first element, and its length is known from the program, see `wasm_array_length`. An
// array slice is two 32-bit values, the address of its first element and its length, like `Str`. A
// struct is the values of its fields one after the other, see `wasm_struct_slots`. A pointer is one
// 32-bit value, the address of what it points to in the memory of the module. A pointer to a
// procedure, which is the kind `WASM_VALUE_TYPE_PROCEDURE`, is one 32-bit value as well, but it is
// not an address in memory: it is the index of the procedure in the table of the module, see
// `wasm_procedure_table_index`. `nil` has the kind `WASM_VALUE_TYPE_NIL`, which is a pointer to
// nothing in particular: it is accepted where any pointer is wanted, see `wasm_type_equals`, and no
// variable has it as its type. An enum is one value of the type that the definition writes, which
// is an `Int`, the number of the member, counted from zero in the order of the definition, and its
// `definition` is the `AST_NODE_TYPE_ENUM_TYPE`. The
// member of an enum that is written without the enum, such as `.RED`, has the kind
// `WASM_VALUE_TYPE_ENUM_LITERAL`, which like `nil` is accepted where any enum is wanted and is
// given a number when the enum is known, see `wasm_enum_literal_expected`. A byte is one 32-bit
// value from 0 to 255 in a local, a global or a field, and one byte in an array, an array slice or
// what a pointer points to, see `wasm_type_stride_bytes`. An untyped integer from 0 to 255 is a
// byte where one is wanted, see `wasm_value_is_accepted`. An `F32` is one 32-bit float, which takes
// 8 bytes in memory like any other value, of which the first 4 are the float, and an `F64` is one
// 64-bit float, which takes the 8 bytes. An untyped float is an `F32` or an `F64` where one is
// wanted, and an `F64` where nothing says. A `Rune` is one 32-bit value, the code point of a
// character, from 0 to 0x10FFFF, which takes 8 bytes in memory like the others, of which the first
// 4 are the rune.
typedef enum {
    WASM_VALUE_TYPE_ARRAY,
    WASM_VALUE_TYPE_BOOL,
    WASM_VALUE_TYPE_BYTE,
    WASM_VALUE_TYPE_C_STR,
    /**
     * A dynamic array, `[dynamic]Int`:
     * as a value the address of its first element and its number of elements, like an array slice,
     * and the variable that holds it has a third value, the number of elements that there is room
     * for, which it has in the frame.
     */
    WASM_VALUE_TYPE_DYNAMIC,
    WASM_VALUE_TYPE_ENUM,
    WASM_VALUE_TYPE_ENUM_LITERAL,
    WASM_VALUE_TYPE_F32,
    WASM_VALUE_TYPE_F64,
    WASM_VALUE_TYPE_I32,
    WASM_VALUE_TYPE_I64,
    WASM_VALUE_TYPE_INT,
    WASM_VALUE_TYPE_NIL,
    WASM_VALUE_TYPE_NONE,
    WASM_VALUE_TYPE_POINTER,
    WASM_VALUE_TYPE_PROCEDURE,
    WASM_VALUE_TYPE_RUNE,
    WASM_VALUE_TYPE_SLICE,
    WASM_VALUE_TYPE_STR,
    WASM_VALUE_TYPE_STRUCT,
    WASM_VALUE_TYPE_U32,
    WASM_VALUE_TYPE_U64,
} Wasm_Value_Type;

/**
 * A type, with what the kind alone does not say. `definition` is the `AST_NODE_TYPE_STRUCT_TYPE`
 * node of a struct, which is what makes two structs the same type: the type of a struct is its
 * definition, and not the shape of it. For an array and for an array slice, `element_kind` and
 * `element_definition` say the same about their elements, which are an `Int`, a `Bool`, a `Str`,
 * a struct or a pointer. What does not apply is `WASM_VALUE_TYPE_NONE` and `AST_NODE_INDEX_NONE`.
 *
 * A pointer type is written `^^Int`, which is a pointer to a pointer to an `Int`. It has `depth`,
 * the number of carets, which is at least 1, and the type at the end of them, which is never a
 * pointer, an array or an array slice: `pointee_kind` is its kind, and `definition` is the struct
 * when that is one. So a pointer is described without a type inside a type. The elements of an
 * array that are pointers are described the same way by `element_depth`, `element_pointee_kind`
 * and `element_definition`. `depth` and `element_depth` are zero when there is no pointer.
 *
 * A pointer to a procedure, written `^proc(Int) Int`, has the kind `WASM_VALUE_TYPE_PROCEDURE`,
 * and its `definition` is the signature, an `AST_NODE_TYPE_PROCEDURE` or an
 * `AST_NODE_TYPE_PROCEDURE_TYPE`. Signatures with the same parameter types and return type are one
 * type, so `definition` is the first node that has the signature, see `wasm_signature_canonical`,
 * and two types are compared by comparing nodes. A pointer to a pointer to a procedure is a pointer
 * as above whose `pointee_kind` is `WASM_VALUE_TYPE_PROCEDURE`, and it has the signature as its
 * `definition`.
 */
typedef struct {
    Wasm_Value_Type kind;
    Wasm_Value_Type element_kind;
    Wasm_Value_Type pointee_kind;
    Wasm_Value_Type element_pointee_kind;
    Ast_Node_Index definition;
    Ast_Node_Index element_definition;
    uint32_t depth;
    uint32_t element_depth;
    // Whether the type, or the one that a pointer points to, is a type of C, `C_Double`,
    // `C_Float`, `C_Int` or `C_UInt`, which has the kind of `F64`, `F32`, `I32` or `U32`,
    // whose values it has. It is a type of its own, and takes the bytes of the type of C in
    // memory, see `wasm_type_stride_bytes`. `element_is_c` says the same of the elements.
    bool is_c;
    bool element_is_c;
    // 1 and 2 for an integer of 8 and 16 bits, which has the kind of the one of 32 bits that it
    // works like and a range of its own, and 0 for every other type. `element_narrow_bytes` says
    // the same of the elements.
    uint8_t narrow_bytes;
    uint8_t element_narrow_bytes;
    // The number of elements of an array whose type says it, as the type of a field does, and -1
    // for every other type. The type of an array that a variable holds does not say it, and
    // `wasm_array_length` finds it out from the literal. It is not part of what makes two types the
    // same, as in the other target.
    int64_t length;
} Wasm_Type;


// The locals that a procedure with arrays has after its parameters and variables, for the code that
// is written for subscripts, slices and the like to hold values in. The order is the order of the
// locals: the first three are 64-bit, then seven are 32-bit, and the last two are a 32-bit float and
// a 64-bit float. A scratch local is only used between
// two instructions that follow each other, never while an expression is evaluated in between, so
// that one is enough for any nesting of expressions. The exception is the address of the element
// that is assigned to, which is kept while the value is evaluated, and which nothing that
// evaluates a value uses.
typedef enum {
    WASM_SCRATCH_LOW,
    WASM_SCRATCH_HIGH,
    WASM_SCRATCH_TEMPORARY_64,
    WASM_SCRATCH_FIRST,
    WASM_SCRATCH_SECOND,
    /**
     * The address of the element that a statement assigns to.
     */
    WASM_SCRATCH_ADDRESS,
    WASM_SCRATCH_TEMPORARY_32,
    /**
     * The address of the array literals of the procedure, see `wasm_frame_enter`.
     */
    WASM_SCRATCH_FRAME,
    /**
     * Whether two strings are the same so far, which is kept with `WASM_SCRATCH_FIRST`,
     * `WASM_SCRATCH_SECOND` and `WASM_SCRATCH_TEMPORARY_32`, see
     * `wasm_build_code_section_body_string_comparison`.
     */
    WASM_SCRATCH_STRING,
    /**
     * The address of the field that `append` adds to.
     */
    WASM_SCRATCH_APPEND,
    /**
     * The only scratch locals that are not integers:
     * they hold an `F32` and an `F64` between instructions.
     */
    WASM_SCRATCH_TEMPORARY_F32,
    WASM_SCRATCH_TEMPORARY_F64,
} Wasm_Scratch;

/**
 * Where a field is, found from the expression `a.b.c`: `root` is the node of the name or the
 * element that the fields are accessed through, `slot_offset` is the number of slots from the
 * start of the value of the root to the field, and `type` is the type of the field. When `status`
 * is not `WASM_BUILD_STATUS_OK` the access is wrong, `subject` is the name that the error is about
 * and `type` has the kind `WASM_VALUE_TYPE_NONE`.
 */
typedef struct {
    Str subject;
    Wasm_Type type;
    size_t slot_offset;
    // The same place in bytes, from the start of the root in memory.
    size_t offset_bytes;
    Ast_Node_Index root;
    Wasm_Build_Status status;
    bool is_through_pointer;
} Wasm_Field_Path;

/**
 * What the pattern of a case of a match statement matches, see `wasm_match_pattern`. For a subject
 * that is an `Int`, a `Byte` or an enum, whose member is its number, it is the numbers from `low`
 * to `high`, both included, which are one number for a pattern that is not a range. For a `Str` it
 * is the string literal `string`, which is `AST_NODE_INDEX_NONE` for the others. When `status` is
 * not `WASM_BUILD_STATUS_OK` the pattern is wrong, and the rest means nothing.
 */
typedef struct {
    int64_t low;
    int64_t high;
    Ast_Node_Index string;
    // The `Str` variable or field that a `Str` is compared with, or `AST_NODE_INDEX_NONE`.
    Ast_Node_Index variable;
    Wasm_Build_Status status;
} Wasm_Match_Pattern;

/**
 * The state shared by the building functions. A building function returns false after it recorded
 * an error here, and its caller then returns false too without recording anything more. So only
 * the first error is kept. `bindings` says what each name in the tree stands for, so the builder
 * never searches for a name itself.
 *
 * The bytes of all string literals are written to one data segment at address zero, in the order
 * of the literal nodes. So the address of a literal is the length of the literals before it, which
 * is found when its code is written, whatever the order of the code is: the fields of a struct
 * literal are written in the order of the struct, not the order of the source.
 */
typedef struct {
    Wasm_Writer writer;
    // Not const, as the context is taken out of calls, see `ast_call_context_take_out`.
    Ast_Node *nodes;
    // The definitions of the module by their names, which the analysis made.
    Name_Table definitions;
    // The parents, the signatures and the numbers of the nodes: the place of a string in the data,
    // the index of a function, the first slot of a global variable and the place of a procedure
    // type among the types of pointers to procedures.
    Node_Table *table;
    // How many slots the global variables of the program take, which is set once their types are
    // checked.
    size_t global_slot_count;
    Semantic_Binding const *bindings;
    // What is known about each node when the program is compiled, see `constant_evaluate`. A node
    // whose entry is `CONSTANT_STATUS_OK` is written as the instruction that pushes its value.
    Constant_Value const *constants;
    Str subject;
    // The second text of an error, see `Wasm_Build_Result`.
    Str detail;
    // The types of a mismatch, see `Wasm_Build_Result`.
    Str type_expected;
    Str type_found;
    uint32_t value_offset;
    int64_t length_first;
    int64_t length_second;
    Ast_Missing_Fields missing;
    size_t node_count;
    Ast_Node_Index module;
    // The number of foreign procedures. They are imported functions, which come before the
    // functions of the module in the function index space, see `wasm_function_index`.
    size_t foreign_count;
    // The definitions of the standard library that need the C library, which the module does not
    // have, see `wasm_omitted_collect`.
    Ast_Node_Index omitted[WASM_OMITTED_COUNT_MAX];
    size_t omitted_count;
    // The number of functions that the module defines, which are not foreign, see
    // `wasm_function_count`.
    size_t definition_count;
    size_t data_size_bytes;
    // Where the stack of the arrays ends at the low side, which is after the data, and where it
    // starts. The stack grows down from the top, which is the end of the memory.
    size_t stack_limit_bytes;
    size_t stack_top_bytes;
    // Where the context that the exported functions give the procedures is in the memory, which is
    // 8 bytes of zeros before the stack, and how many exported functions are wrappers that give it,
    // see `wasm_wrapper_is_needed`.
    size_t context_address;
    size_t wrapper_count;
    Wasm_Build_Status status;
    // Whether the module has a memory, which it has when there is a string literal to put in it, or
    // an array type, because arrays and array slices are in memory.
    bool has_memory;
    // Whether there is a data section, which there is when there is a string literal.
    bool has_data;
    // Whether the module has a stack in its memory, and a global that points to it, which it has
    // when there is an array literal.
    bool has_stack;
    // Whether the module has a table with its functions, which it has when a pointer to a
    // procedure can be made or called, see `wasm_data_measure`.
    bool has_table;
    // Whether the module has a heap, which it has when the program calls `make` or `destroy`: the
    // memory after the stack, which grows when it is full, the two globals that keep where it ends
    // and the first block that is free, and the two functions that allocate and free a block, see
    // `wasm_build_heap_functions`.
    bool has_heap;
} Wasm_Builder;

/**
 * A node whose children are being written, and the child that is next. It is the procedure for the
 * body, a block for the statements of the block, and an if statement for its conditions and blocks.
 * `if_count` is how many `if` instructions of an if statement are open, which is one for the `if`
 * and one for each `else if`, and which the end of the statement closes. A block that is the body
 * of a for statement, a loop statement or a scope statement has the statement in `statement`.
 *
 * Deferred statements add two kinds of frame. A defer statement is the node of a frame that writes
 * its one child, the deferred statement, where a block is left. A `return`, a `break` or a
 * `continue` is the node of a frame that writes the deferred statements of the blocks that it
 * leaves, one at a time, before it writes itself, see `wasm_build_code_section_body_exit`.
 */
typedef struct {
    Ast_Node_Index node;
    Ast_Node_Index next;
    size_t if_count;
    // The for statement, loop statement or scope statement whose block this is, or
    // `AST_NODE_INDEX_NONE`. The end of the block of a loop writes what the loop does after each
    // pass, and closes the loop, and the end of the block of a scope closes its `block`.
    Ast_Node_Index statement;
    // The deferred statements of a list that are still to be written when it is left are its
    // defer statements before this index, the last one first. It is `AST_NODE_INDEX_NONE`, which
    // is above every index, until the first one is written. For a jump it is about the list in
    // `exit_level`, and starts at the jump, which comes after every defer statement that it has
    // passed.
    Ast_Node_Index defer_bound;
    // For a jump, the index in the frames of the list whose deferred statements are written, which
    // goes down from the list that the jump is in to the one that it leaves.
    size_t exit_level;
} Wasm_Statement_Frame;

static size_t          wasm_block_begin                       (Wasm_Writer *writer);
static void            wasm_block_end                         (Wasm_Writer *writer,
                                                               size_t block_start);
static bool            wasm_build_code_section                (Wasm_Builder *builder,
                                                               Ast_Node_Index module,
                                                               size_t definition_count);
static bool            wasm_build_code_section_body           (Wasm_Builder *builder,
                                                               Ast_Node_Index definition);
static void            wasm_frame_push                        (Wasm_Builder const *builder,
                                                               Wasm_Statement_Frame *frames,
                                                               size_t *frame_count,
                                                               Ast_Node_Index node,
                                                               Ast_Node_Index statement);
static void            wasm_structured_begin                  (Wasm_Builder *builder, byte opcode);
static bool            wasm_build_code_section_body_call      (Wasm_Builder *builder,
                                                               Ast_Node_Index call,
                                                               bool is_result_unused);
static void            wasm_build_code_section_body_jump       (Wasm_Builder *builder,
                                                               Wasm_Statement_Frame const *frames,
                                                               size_t frame_count,
                                                               Ast_Node_Index jump);
static bool            wasm_build_code_section_body_for        (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index statement);
static void            wasm_build_code_section_body_for_end    (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index statement);
static bool            wasm_build_code_section_body_match     (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index match);
static bool            wasm_build_code_section_body_match_case(Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Wasm_Statement_Frame *frames,
                                                               size_t *frame_count,
                                                               Ast_Node_Index first,
                                                               Ast_Node_Index definition);
static bool            wasm_build_code_section_body_match_condition(Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index match,
                                                               Ast_Node_Index match_case,
                                                               Ast_Node_Index definition);
static void            wasm_build_code_section_body_match_variable(Wasm_Builder *builder,
                                                                   size_t local);
static void            wasm_build_code_section_body_match_string(Wasm_Builder *builder,
                                                               size_t local,
                                                               Ast_Node_Index literal);
static bool            wasm_match_check                       (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index match);
static bool            wasm_match_constant_is_accepted        (Wasm_Builder const *builder,
                                                               Wasm_Type subject,
                                                               Ast_Node_Index pattern);
static int64_t wasm_pattern_number(Wasm_Builder const *builder,
                                    Wasm_Type subject, Ast_Node_Index pattern);
static Wasm_Match_Pattern wasm_match_pattern                  (Wasm_Builder const *builder,
                                                               Wasm_Type subject,
                                                               Ast_Node_Index pattern);
static bool            wasm_match_patterns_overlap            (Wasm_Builder const *builder,
                                                               Wasm_Type subject,
                                                               Ast_Node_Index first,
                                                               Ast_Node_Index second);
static Wasm_Type       wasm_match_subject_type                (Wasm_Builder const *builder,
                                                               Ast_Node_Index match);
static bool            wasm_node_has_locals                   (Ast_Node_Type node_type);
static size_t          wasm_variable_slot_count                (Wasm_Builder const *builder,
                                                               Ast_Node_Index variable);
static bool            wasm_build_code_section_body_call_statement(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index statement);
static bool            wasm_build_code_section_body_assignment(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index assignment);
static bool            wasm_cast_is_valid                     (Wasm_Type target, Wasm_Type source);
static bool            wasm_build_code_section_body_operands  (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index operation);
static bool            wasm_build_code_section_body_expression(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index expression,
                                                               bool is_result_unused);
static void            wasm_build_code_section_body_identifier(Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Semantic_Binding binding);
static bool            wasm_build_code_section_body_procedure (Wasm_Builder *builder,
                                                               Ast_Node_Index definition);
static void            wasm_build_code_section_body_exit      (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Wasm_Statement_Frame *frames,
                                                               size_t *frame_count);
static void            wasm_build_code_section_body_return_end(Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static size_t          wasm_defer_count                       (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure);
static Ast_Node_Index  wasm_defer_last_before                 (Wasm_Builder const *builder,
                                                               Ast_Node_Index list,
                                                               Ast_Node_Index bound);
static void            wasm_frame_push_exit                   (Wasm_Builder const *builder,
                                                               Wasm_Statement_Frame *frames,
                                                               size_t *frame_count,
                                                               Ast_Node_Index jump);
static bool            wasm_list_ends_with_exit               (Wasm_Builder const *builder,
                                                               Ast_Node_Index list);
static bool            wasm_node_type_is_exit                 (Ast_Node_Type node_type);
static bool            wasm_build_code_section_body_return    (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index statement);
static bool            wasm_build_code_section_body_variable  (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index variable);
static bool            wasm_expression_is_accepted            (Wasm_Builder const *builder,
                                                               Wasm_Type target,
                                                               Ast_Node_Index expression);
static void            wasm_build_code_section_body_string    (Wasm_Builder *builder,
                                                               Ast_Node_Index literal,
                                                               bool is_c_str);
static void            wasm_build_data_section                (Wasm_Builder *builder);
static void            wasm_context_data_write                (Wasm_Builder *builder);
static bool            wasm_build_export_section              (Wasm_Builder *builder,
                                                               Ast_Node_Index module,
                                                               size_t definition_count);
static bool            wasm_wrapper_is_needed                 (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition);
static void            wasm_wrapper_signature_write           (Wasm_Builder *builder,
                                                               Ast_Node_Index definition);
static void            wasm_wrapper_body_write                (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               size_t wrapper_index);
static size_t          wasm_wrapper_function_index            (Wasm_Builder const *builder,
                                                               size_t wrapper_index);
static void            wasm_write_signature_from              (Wasm_Builder *builder,
                                                               Ast_Node_Index signature,
                                                               size_t first);
static void            wasm_build_function_section            (Wasm_Builder *builder,
                                                               size_t definition_count);
static void            wasm_build_memory_section              (Wasm_Builder *builder);
static void            wasm_build_type_section                (Wasm_Builder *builder,
                                                               Ast_Node_Index module,
                                                               size_t definition_count);
static byte            wasm_comparison_opcode                 (Ast_Comparison_Operator operator);
static byte            wasm_comparison_opcode_i32             (Ast_Comparison_Operator operator);
static byte            wasm_comparison_opcode_u64             (Ast_Comparison_Operator operator);
static byte            wasm_division_opcode                   (Wasm_Type type);
static byte            wasm_modulo_opcode                     (Wasm_Type type);
static void            wasm_remainder_write                   (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index operation);
static bool            wasm_type_is_32_bit_integer            (Wasm_Type type);
static bool            wasm_is_typed_ascii_rune            (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression);
static bool            wasm_is_ascii_string_constant          (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression);
static bool            wasm_type_is_byte_sequence             (Wasm_Type type);
static void            wasm_utf8_skip_write                   (Wasm_Builder *builder, size_t next,
                                                               size_t end, size_t count);
static void            wasm_utf8_decode_write                 (Wasm_Builder *builder, size_t next,
                                                               size_t value, size_t mask,
                                                               size_t extra);
static void            wasm_string_subscript_write            (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static void            wasm_string_length_write               (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static void            wasm_string_slice_write                (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               bool is_end_omitted);
static bool            wasm_comparison_is_of_sequences            (Wasm_Builder const *builder,
                                                               Ast_Node_Index comparison);
static bool            wasm_comparison_is_of_strings          (Wasm_Builder const *builder,
                                                               Ast_Node_Index comparison);
static void            wasm_build_code_section_body_string_comparison
                                                              (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Wasm_Type element,
                                                               Ast_Comparison_Operator operator);
static bool            wasm_check_signatures                  (Wasm_Builder *builder,
                                                               Ast_Node_Index module,
                                                               size_t definition_count);
static size_t          wasm_array_literal_count               (Wasm_Builder const *builder,
                                                               Ast_Node_Index literal);
static size_t          wasm_children_count                    (Wasm_Builder const *builder,
                                                               Ast_Node_Index parent);
static bool            wasm_check_foreign_targets             (Wasm_Builder *builder);
static bool            wasm_definition_is_of_library          (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition);
static bool            wasm_omitted_collect                   (Wasm_Builder *builder);
static bool            wasm_definition_is_omitted             (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition);
static Ast_Node_Index  wasm_enclosing_definition              (Wasm_Builder const *builder,
                                                               Ast_Node_Index node);
static bool            wasm_check_globals                     (Wasm_Builder *builder);
static Ast_Node_Index  wasm_constant_find                     (Wasm_Builder const *builder,
                                                               Ast_Node_Index from);
static Ast_Node_Index  wasm_function_find                     (Wasm_Builder const *builder,
                                                               Ast_Node_Index from,
                                                               bool is_foreign);
static size_t          wasm_function_count                    (Wasm_Builder const *builder,
                                                               Ast_Node_Index module,
                                                               bool is_foreign);
static size_t          wasm_function_index                    (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition);
static bool            wasm_call_is_field_append              (Wasm_Builder const *builder,
                                                               Ast_Node_Index call);
static bool            wasm_place_address_write               (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index operand);
static bool            wasm_pointer_calls_context_resolve     (Wasm_Builder *builder);
static bool            wasm_constant_is_foreign               (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition);
static void            wasm_build_import_section              (Wasm_Builder *builder,
                                                               Ast_Node_Index module);
static void            wasm_build_function_type               (Wasm_Builder *builder,
                                                               Ast_Node_Index definition);
static Ast_Node_Index  wasm_global_value                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index global);
static size_t          wasm_global_slot_index                 (Wasm_Builder const *builder,
                                                               Ast_Node_Index global);
static size_t          wasm_global_slot_count                 (Wasm_Builder const *builder);
static void            wasm_build_global_section              (Wasm_Builder *builder);
static void            wasm_build_code_section_body_make      (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index call);
static void            wasm_build_heap_functions              (Wasm_Builder *builder);
static bool            wasm_call_is_destroy                   (Wasm_Builder const *builder,
                                                               Ast_Node_Index call);
static bool wasm_type_starts_with_allocator(Wasm_Builder const *builder, Wasm_Type type);
static bool wasm_type_is_upcast(Wasm_Builder const *builder, Wasm_Type target, Wasm_Type value);
static Ast_Node_Index wasm_allocator_definition(Wasm_Builder const *builder, Str name);
static uint64_t wasm_allocator_table_index(Wasm_Builder const *builder, Str name);
static void wasm_allocator_context_write(Wasm_Builder *builder, Ast_Node_Index procedure);
static void wasm_allocator_call_write(Wasm_Builder *builder, Str name);
static void wasm_allocator_release_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                                         size_t base, size_t place, size_t allocator,
                                         size_t stride);
static bool            wasm_type_is_allocator_pointer         (Wasm_Builder const *builder,
                                                               Wasm_Type type);
static bool            wasm_call_is_make                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index call);
static size_t          wasm_heap_function_index               (Wasm_Builder const *builder,
                                                               Wasm_Heap_Function function);
static size_t          wasm_heap_global_index                 (Wasm_Builder const *builder,
                                                               Wasm_Heap_Global global);
static size_t          wasm_heap_start_bytes                  (Wasm_Builder const *builder);
static void            wasm_heap_trap_write                   (Wasm_Writer *writer);
static size_t          wasm_memory_page_count                 (Wasm_Builder const *builder);
static size_t          wasm_signature_count                   (Wasm_Builder const *builder);
static Wasm_Type       wasm_type_of_element_name              (Wasm_Builder const *builder,
                                                               Str type_name);
static bool            wasm_data_measure                      (Wasm_Builder *builder);
static Wasm_Type       wasm_signature_return_type             (Wasm_Builder const *builder,
                                                               Ast_Node_Index signature,
                                                               size_t index);
static Str             wasm_signature_return_unsupported      (Wasm_Builder const *builder,
                                                               Ast_Node_Index signature);
static size_t          wasm_signature_return_slot_count       (Wasm_Builder const *builder,
                                                               Ast_Node_Index signature);
static Wasm_Type       wasm_call_result_type                  (Wasm_Builder const *builder,
                                                               Ast_Node_Index call, size_t index);
static bool            wasm_build_code_section_body_results   (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index leader);
static void            wasm_variable_store                    (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index variable);
static Wasm_Type       wasm_literal_expected_type             (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index literal);
static Wasm_Type       wasm_literal_expected_type_in          (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index parent,
                                                               Ast_Node_Index literal);
static Ast_Node_Index  wasm_enum_literal_expected             (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index literal);
static bool            wasm_enum_member_find                  (Wasm_Builder const *builder,
                                                               Ast_Node_Index enum_node, Str name,
                                                               size_t *number);
static bool            wasm_enum_member_write                 (Wasm_Builder *builder,
                                                               Ast_Node_Index enum_node,
                                                               Str member_name);
static Ast_Node_Index  wasm_enum_of_access                    (Wasm_Builder const *builder,
                                                               Ast_Node_Index access);
static void            wasm_build_table_section               (Wasm_Builder *builder);
static void            wasm_build_element_section             (Wasm_Builder *builder);
static void            wasm_write_signature                   (Wasm_Builder *builder,
                                                               Ast_Node_Index signature);
static Ast_Node_Index  wasm_signature_canonical               (Wasm_Builder const *builder,
                                                               Ast_Node_Index signature);
static size_t          wasm_signature_parameter_count         (Wasm_Builder const *builder,
                                                               Ast_Node_Index signature);
static Ast_Node_Index  wasm_signature_parameter_type          (Wasm_Builder const *builder,
                                                               Ast_Node_Index signature,
                                                               size_t position);
static size_t          wasm_signature_type_index              (Wasm_Builder const *builder,
                                                               Ast_Node_Index signature);
static Ast_Node_Index  wasm_call_signature                    (Wasm_Builder const *builder,
                                                               Ast_Node_Index call);
static Str             wasm_expression_subject                (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index expression);
static bool            wasm_fail                              (Wasm_Builder *builder,
                                                               Wasm_Build_Status status,
                                                               Str subject);
static size_t          wasm_leb128_signed_encode              (int64_t number, byte *encoded);
static size_t          wasm_leb128_unsigned_encode            (uint64_t number, byte *encoded);
static size_t          wasm_parameter_count                   (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure);
static size_t          wasm_parameter_local_index             (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure,
                                                               size_t position);
static size_t          wasm_parameter_slot_count              (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure);
static Ast_Node_Index  wasm_procedure_of                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition);
static size_t          wasm_section_begin                     (Wasm_Writer *writer,
                                                               byte section_id);
static size_t          wasm_variable_local_index              (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index variable);
static void            wasm_variables_write_locals            (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static void            wasm_write_byte                        (Wasm_Writer *writer, byte content);
static void            wasm_write_bytes                       (Wasm_Writer *writer,
                                                               byte const *bytes, size_t count);
static void            wasm_write_signed                      (Wasm_Writer *writer, int64_t number);
static void            wasm_write_text                        (Wasm_Writer *writer, Str text);
static void            wasm_write_unsigned                    (Wasm_Writer *writer,
                                                               uint64_t number);
static size_t          wasm_array_length                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression);
static int64_t         wasm_range_length_known                (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression);
static void            wasm_array_decay                       (Wasm_Builder *builder,
                                                               Ast_Node_Index expression);
static bool            wasm_build_code_section_body_address_of(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index address_of);
static bool            wasm_build_code_section_body_array_literal(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index literal);
static bool            wasm_build_code_section_body_dereference(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index dereference);
static bool            wasm_build_code_section_body_dereference_assignment(
                                                               Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index assignment);
static void            wasm_build_code_section_body_last_element_of(Wasm_Builder *builder,
                                                                   Ast_Node_Index procedure,
                                                                   Wasm_Type type);
static bool            wasm_build_code_section_body_element_address(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index subscript);
static bool            wasm_build_code_section_body_pointer   (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index pointer,
                                                               bool is_checked);
static void            wasm_pointer_check_write               (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static void            wasm_variable_address_write            (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index variable,
                                                               size_t offset_bytes);
static bool            wasm_variable_is_in_memory             (Wasm_Builder const *builder,
                                                               Ast_Node_Index variable);
static size_t          wasm_variable_frame_offset             (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index variable);
static Wasm_Type       wasm_type_pointee                      (Wasm_Type pointer);
static Wasm_Type       wasm_type_pointer_to                   (Wasm_Type target);
static bool            wasm_type_elements_equal               (Wasm_Type first, Wasm_Type second);
static bool            wasm_build_code_section_body_child     (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index parent,
                                                               Ast_Node_Index child);
static void            wasm_short_circuit_write               (Wasm_Builder *builder,
                                                               Ast_Node_Index parent,
                                                               Ast_Node_Index child);
static bool            wasm_build_code_section_body_element_assignment(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index assignment);
static bool            wasm_build_code_section_body_for_each  (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index statement);
static bool            wasm_build_code_section_body_slice     (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index slice);
static bool            wasm_build_code_section_body_subscript (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index subscript);
static byte            wasm_assignment_opcode                 (Ast_Node_Type node_type,
                                                               Wasm_Type type);
static void            wasm_cast_write                        (Wasm_Builder *builder,
                                                               Ast_Node_Index cast);
static Wasm_Type       wasm_arithmetic_type                   (Wasm_Builder const *builder,
                                                               Ast_Node_Index operation);
static Wasm_Type       wasm_bitwise_type                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index operation);
static void            wasm_bitwise_write                     (Wasm_Builder *builder,
                                                               Ast_Node_Index operation);
static Wasm_Type       wasm_shift_type                        (Wasm_Builder const *builder,
                                                               Ast_Node_Index operation);
static void            wasm_shift_write                       (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index operation);
static bool            wasm_type_is_integer                   (Wasm_Type type);
static Wasm_Type       wasm_cast_target                       (Wasm_Builder const *builder,
                                                               Ast_Node_Index cast);
static bool            wasm_cast_is_array                     (Wasm_Builder const *builder,
                                                               Ast_Node_Index node);
static void            wasm_cast_array_write                  (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index cast);
static byte            wasm_comparison_opcode_float           (Ast_Comparison_Operator operator,
                                                               Wasm_Type type);
static void            wasm_write_f32_const                   (Wasm_Writer *writer,
                                                               double number);
static void            wasm_write_f64_const                   (Wasm_Writer *writer,
                                                               double number);
static void            wasm_write_float_const                 (Wasm_Writer *writer,
                                                               Wasm_Type type, double number);
static bool            wasm_type_is_float                     (Wasm_Type type);
static Wasm_Type       wasm_comparison_float_type             (Wasm_Builder const *builder,
                                                               Ast_Node_Index left,
                                                               Ast_Node_Index right);
static byte            wasm_float_operation_opcode            (Ast_Node_Type node_type,
                                                               Wasm_Type type);
static Ast_Node_Index  wasm_expression_child_first            (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression);
static void            wasm_frame_enter                       (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static bool            wasm_frame_is_needed                   (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure);
static void            wasm_frame_leave                       (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static size_t          wasm_frame_literal_offset              (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index literal);
static size_t          wasm_frame_size_bytes                  (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure);
static bool            wasm_for_is_each                       (Wasm_Builder const *builder,
                                                               Ast_Node_Index statement);
static Ast_Node_Index  wasm_global_type_node                  (Wasm_Builder const *builder,
                                                               Ast_Node_Index global);
static bool            wasm_node_is_type                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index node);
static bool            wasm_procedure_uses_arrays             (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure);
static size_t          wasm_scratch_local_index               (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure,
                                                               Wasm_Scratch scratch);
static size_t          wasm_stack_global_index                (Wasm_Builder const *builder);
static void            wasm_structured_trap                   (Wasm_Builder *builder);
static Str             wasm_type_subject                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index type);
static size_t          wasm_variable_locals_end               (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure);
static void            wasm_write_i32_const                   (Wasm_Writer *writer, int64_t number);
static void            wasm_write_local_instruction           (Wasm_Writer *writer, byte opcode,
                                                               size_t local_index);
static void            wasm_write_memory_instruction          (Wasm_Writer *writer, byte opcode,
                                                               uint64_t offset_bytes);
static Wasm_Type       wasm_binding_value_type                (Wasm_Builder const *builder,
                                                               Semantic_Binding binding);
static Wasm_Type       wasm_global_type                       (Wasm_Builder const *builder,
                                                               Ast_Node_Index global);
static Wasm_Type       wasm_expression_type                   (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression);
static Wasm_Type       wasm_variable_type                     (Wasm_Builder const *builder,
                                                               Ast_Node_Index variable);
static Constant_Type wasm_c_constant_type(Wasm_Type type);
static Wasm_Type wasm_type_make_c(Wasm_Value_Type kind);
static Str wasm_c_type_text(Wasm_Value_Type kind, int shape);
static Wasm_Type       wasm_type_make                         (Wasm_Value_Type kind);
static Wasm_Type       wasm_type_of_name                      (Wasm_Builder const *builder,
                                                               Str type_name);
static Wasm_Type       wasm_type_of_plain_name                (Wasm_Builder const *builder,
                                                               Str type_name);
static Wasm_Type       wasm_type_of_node                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index type);
static Wasm_Type       wasm_type_element                      (Wasm_Type sequence);
static size_t          wasm_type_slot_count                   (Wasm_Builder const *builder,
                                                               Wasm_Type type);
static byte            wasm_type_slot_kind                    (Wasm_Builder const *builder,
                                                               Wasm_Type type, size_t slot);
static size_t          wasm_type_scalar_bytes                 (Wasm_Type type);
static void            wasm_type_measure                      (Wasm_Type type, size_t *size,
                                                               size_t *alignment);
static bool            wasm_struct_measure                    (Wasm_Builder const *builder,
                                                               Ast_Node_Index struct_node,
                                                               size_t *size, size_t *alignment);
static bool            wasm_struct_measure_nested             (Wasm_Builder const *builder,
                                                               Ast_Node_Index struct_node,
                                                               size_t nesting, size_t *size,
                                                               size_t *alignment);
static bool            wasm_field_measure                     (Wasm_Builder const *builder,
                                                               Wasm_Type type, size_t nesting,
                                                               size_t *size, size_t *alignment);
static bool            wasm_type_has_array                    (Wasm_Builder const *builder,
                                                               Wasm_Type type, size_t depth);
static bool            wasm_slot_is_array                     (Wasm_Builder const *builder,
                                                               Wasm_Type type, size_t slot);
static void            wasm_address_add_write                 (Wasm_Builder *builder,
                                                               size_t offset_bytes);
static void            wasm_slot_array_store                  (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Wasm_Type type, size_t slot,
                                                               size_t address, size_t offset_bytes);
static void            wasm_slot_place                        (Wasm_Builder const *builder,
                                                               Wasm_Type type, size_t slot,
                                                               size_t *offset_bytes,
                                                               Wasm_Type *leaf);
static size_t          wasm_slot_offset_bytes                 (Wasm_Builder const *builder,
                                                               Wasm_Type type, size_t slot);
static Wasm_Type       wasm_type_make_narrow                  (Wasm_Value_Type kind, uint8_t bytes);
static Constant_Type   wasm_integer_constant_type             (Wasm_Type type);
static Wasm_Type       wasm_converted_type                    (Constant_Type type);
static bool            wasm_cast_fits                         (Wasm_Type source, Wasm_Type target);
static bool            wasm_enum_cast_fits                    (Wasm_Builder const *builder,
                                                               Wasm_Type source, Wasm_Type target);
static void            wasm_wrap_write                        (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Wasm_Type type, bool is_division);
static size_t          wasm_type_stride_bytes                 (Wasm_Builder const *builder,
                                                               Wasm_Type element);
static bool            wasm_type_accepts                      (Wasm_Type target, Wasm_Type value);
static bool            wasm_type_equals                       (Wasm_Type first, Wasm_Type second);
static bool            wasm_type_is_sequence                  (Wasm_Type type);
static Str             wasm_comparison_type_text              (Wasm_Builder const *builder,
                                                               Wasm_Type type);
static Str             wasm_type_text                         (Wasm_Builder const *builder,
                                                               Wasm_Type type);
static void            wasm_write_type                        (Wasm_Builder *builder,
                                                               Wasm_Type type);
static size_t          wasm_type_group_count                  (Wasm_Builder const *builder,
                                                               Wasm_Type type);
static void            wasm_write_type_groups                 (Wasm_Builder *builder,
                                                               Wasm_Type type);
static void            wasm_functions_number                  (Wasm_Builder *builder);
static void            wasm_globals_number                    (Wasm_Builder *builder);
static void            wasm_signatures_add                    (Wasm_Builder const *builder,
                                                               size_t end);
static Ast_Node_Index  wasm_type_value_find                   (Wasm_Builder const *builder, Str name,
                                                               Ast_Node_Type value_type);
static Ast_Node_Index  wasm_struct_find                       (Wasm_Builder const *builder,
                                                               Str name);
static size_t          wasm_struct_slots                      (Wasm_Builder const *builder,
                                                               Ast_Node_Index struct_node,
                                                               size_t wanted, byte *kind);
static bool            wasm_struct_field_find                 (Wasm_Builder const *builder,
                                                               Ast_Node_Index struct_node,
                                                               Str name, size_t *slot_offset,
                                                               size_t *offset_bytes,
                                                               Wasm_Type *type);
static bool            wasm_check_structs                     (Wasm_Builder *builder);
static bool            wasm_check_unions                      (Wasm_Builder *builder);
static Ast_Node_Index  wasm_field_union_match                 (Wasm_Builder const *builder,
                                                               Ast_Node_Index field);
static Ast_Node_Index  wasm_struct_field_node_find            (Wasm_Builder const *builder,
                                                               Ast_Node_Index struct_node,
                                                               Str name);
static Ast_Node_Index  wasm_union_enum                        (Wasm_Builder const *builder,
                                                               Ast_Node_Index struct_node,
                                                               Ast_Node_Index union_match);
static Str             wasm_union_enum_member_name            (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression,
                                                               Ast_Node_Index enum_node);
static Str             wasm_union_literal_member              (Wasm_Builder const *builder,
                                                               Ast_Node_Index literal,
                                                               Ast_Node_Index union_match,
                                                               Ast_Node_Index enum_node);
static bool            wasm_union_block_changes               (Wasm_Builder const *builder,
                                                               Ast_Node_Index block,
                                                               Ast_Node_Index container,
                                                               Str discriminant);
static bool            wasm_union_condition_matches           (Wasm_Builder const *builder,
                                                               Ast_Node_Index condition,
                                                               Ast_Node_Index container,
                                                               Ast_Node_Index union_match,
                                                               Ast_Node_Index enum_node);
static bool            wasm_union_is_matched                  (Wasm_Builder const *builder,
                                                               Ast_Node_Index access,
                                                               Ast_Node_Index struct_node,
                                                               Ast_Node_Index union_match);
static bool            wasm_path_equals                       (Wasm_Builder const *builder,
                                                               Ast_Node_Index first,
                                                               Ast_Node_Index second);
static void            wasm_default_write                     (Wasm_Builder *builder,
                                                               Wasm_Type type);
static void            wasm_slots_load                        (Wasm_Builder *builder,
                                                               Wasm_Type type, size_t address,
                                                               size_t offset_bytes);
static void            wasm_slots_load_from_stack             (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Wasm_Type type,
                                                               size_t offset_bytes);
static void            wasm_slots_store                       (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               Wasm_Type type, size_t address,
                                                               size_t offset_bytes);
static void            wasm_slots_set                         (Wasm_Builder *builder,
                                                               Wasm_Type type, byte opcode,
                                                               size_t first);
static void            wasm_scale_write                       (Wasm_Builder *builder,
                                                               size_t stride_bytes);
static void            wasm_element_address_write             (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               size_t stride_bytes);
static void            wasm_slice_write                       (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure,
                                                               size_t stride_bytes);
static bool            wasm_variables_check                   (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index procedure);
static bool            wasm_expression_fail                   (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index expression);
static bool            wasm_build_code_section_body_field_access(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index access);
static bool            wasm_build_code_section_body_field_assignment(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index assignment);
static bool            wasm_build_code_section_body_place_store(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index assignment,
                                                               Wasm_Type type,
                                                               size_t offset_bytes);
static bool            wasm_build_code_section_body_struct_literal(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index literal,
                                                               Ast_Node_Index expected);
static bool            wasm_build_code_section_body_variable_assignment(Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index assignment);
static bool            wasm_type_info_access_is                (Wasm_Builder const *builder,
                                                                Ast_Node_Index node);
static size_t          wasm_type_info_address                 (Wasm_Builder const *builder,
                                                                Ast_Node_Index info);
static bool            wasm_type_info_check                   (Wasm_Builder *builder,
                                                                Ast_Node_Index access);
static Ast_Node_Index  wasm_type_info_enum                    (Wasm_Builder const *builder,
                                                                Ast_Node_Index info);
static size_t          wasm_type_info_member_count            (Wasm_Builder const *builder,
                                                                Ast_Node_Index access);
static size_t          wasm_type_info_region_bytes            (Wasm_Builder const *builder,
                                                                Ast_Node_Index info);
static Wasm_Type       wasm_type_info_type                    (Wasm_Builder const *builder,
                                                                Ast_Node_Index access);
static void            wasm_type_info_field_write              (Wasm_Builder *builder,
                                                                Ast_Node_Index access);
static void            wasm_type_info_region_write            (Wasm_Builder *builder,
                                                                Ast_Node_Index info);
static Ast_Node_Index  wasm_parent_find                       (Wasm_Builder const *builder,
                                                                Ast_Node_Index child);
static bool wasm_call_gives_several(Wasm_Builder *builder, Ast_Node_Index value);
static bool            wasm_call_gives_built_in_pair          (Wasm_Builder const *builder,
                                                               Ast_Node_Index call);
static Constant_C_Conversion const *wasm_call_c_conversion(Wasm_Builder const *builder,
                                                           Ast_Node_Index call);
static void            wasm_build_code_section_body_c_conversion
    (Wasm_Builder *builder, Ast_Node_Index procedure, Constant_C_Conversion const *conversion);
static bool            wasm_call_is_try_int_to_byte           (Wasm_Builder const *builder,
                                                               Ast_Node_Index call);
static void            wasm_build_code_section_body_try_int_to_byte
                                                              (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static void            wasm_c_float_fits_write                (Wasm_Builder *builder,
                                                               size_t number);
static void            wasm_c_integer_fits_write              (Wasm_Builder *builder,
                                                               Wasm_Value_Type source,
                                                               size_t number);
static bool            wasm_call_is_try_str_to_int            (Wasm_Builder const *builder,
                                                               Ast_Node_Index call);
static void            wasm_build_code_section_body_try_str_to_int
                                                              (Wasm_Builder *builder,
                                                               Ast_Node_Index procedure);
static bool            wasm_build_code_section_body_append    (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index call);
static bool            wasm_variable_is_append_target         (Wasm_Builder const *builder,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index variable);
static bool            wasm_comparison_fail                   (Wasm_Builder *builder,
                                                               Wasm_Type left_type,
                                                               Wasm_Type right_type,
                                                               Str subject);
static void wasm_allocator_test_write(Wasm_Builder *builder, size_t base, size_t place, size_t arena);
static bool wasm_build_code_section_body_dynamic_destroy(Wasm_Builder *builder,
                                                         Ast_Node_Index definition,
                                                         Ast_Node_Index call);
static bool wasm_call_is_dynamic_destroy(Wasm_Builder const *builder, Ast_Node_Index call);
static bool wasm_make_is_dynamic(Wasm_Builder const *builder, Ast_Node_Index call);
static bool wasm_make_is_kept(Wasm_Builder const *builder, Ast_Node_Index call);
static bool wasm_variable_is_made(Wasm_Builder const *builder, Ast_Node_Index variable);
static bool wasm_variable_field_is_destroyed(Wasm_Builder const *builder, Ast_Node_Index variable);
static bool wasm_value_is_whole_dynamic(Wasm_Builder const *builder, Ast_Node_Index value);
static size_t wasm_result_slot_count(Wasm_Builder const *builder, Wasm_Type type);
static bool wasm_signature_returns_dynamic(Wasm_Builder const *builder, Ast_Node_Index signature);
static bool wasm_dynamic_return_write(Wasm_Builder *builder, Ast_Node_Index definition,
                                      Ast_Node_Index value);
static void wasm_dynamic_store(Wasm_Builder *builder, Ast_Node_Index procedure,
                               Ast_Node_Index variable);
static bool            wasm_call_is_append                    (Wasm_Builder const *builder,
                                                               Ast_Node_Index call);
static bool            wasm_call_is_built_in                  (Wasm_Builder const *builder,
                                                                Ast_Node_Index call);
static size_t          wasm_string_size_bytes                 (Ast_Node const *literal);
static size_t          wasm_string_address                    (Wasm_Builder const *builder,
                                                               Ast_Node_Index literal);
static bool            wasm_constant_is_accepted              (Wasm_Type target,
                                                               Constant_Value value);
static Wasm_Type       wasm_constant_type                     (Constant_Type type);
static void            wasm_constant_write                    (Wasm_Builder *builder,
                                                               Constant_Value value,
                                                               Wasm_Type target);
static bool            wasm_is_constant                       (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression);
static bool            wasm_build_code_section_body_node      (Wasm_Builder *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index procedure,
                                                               Ast_Node_Index current,
                                                               bool is_result_unused);
static Wasm_Type       wasm_constant_target_type              (Wasm_Builder const *builder,
                                                               Ast_Node_Index definition,
                                                               Ast_Node_Index expression,
                                                               Ast_Node_Index parent);
static Wasm_Field_Path wasm_field_path                        (Wasm_Builder const *builder,
                                                               Ast_Node_Index access);
static byte            wasm_load_opcode                       (byte kind);
static byte            wasm_store_opcode                      (byte kind);
static byte            wasm_comparison_opcode_byte            (Ast_Comparison_Operator operator);
static byte            wasm_type_load_opcode                  (Wasm_Builder const *builder,
                                                               Wasm_Type type, size_t slot);
static byte            wasm_type_store_opcode                 (Wasm_Builder const *builder,
                                                               Wasm_Type type, size_t slot);
static bool            wasm_is_byte_literal                   (Wasm_Builder const *builder,
                                                               Ast_Node_Index expression);
static bool            wasm_value_is_accepted                 (Wasm_Builder const *builder,
                                                               Wasm_Type target,
                                                               Ast_Node_Index value);
static size_t          wasm_frame_round_up                    (size_t bytes);

Wasm_Build_Result wasm_build(Array_Slice nodes, Array_Slice bindings, Array_Slice constants,
                             Name_Table definitions, Ast_Node_Index root, Array_Slice node_buffer,
                             Array_Slice output_buffer) {
    assert(nodes.elements != NULL);
    assert(bindings.elements != NULL);
    assert(constants.elements != NULL);
    assert(output_buffer.elements != NULL);
    assert(root < nodes.length);
    // The bindings and the constants are of this tree, one for each node.
    assert(bindings.length == nodes.length);
    assert(constants.length == nodes.length);

    Ast_Node *node_elements = nodes.elements;
    Semantic_Binding const *binding_elements = bindings.elements;
    assert(node_elements[root].node_type == AST_NODE_TYPE_MODULE);

    Node_Table table = node_table_make(node_buffer, nodes);
    Wasm_Builder builder = {
        .table = &table,
        .global_slot_count = 0,
        .writer =
            {
                .bytes = output_buffer.elements,
                .capacity = output_buffer.length,
                .length = 0,
                .is_overflowed = false,
            },
        .nodes = node_elements,
        .definitions = definitions,
        .bindings = binding_elements,
        .constants = constants.elements,
        .subject = STR_EMPTY,
        .detail = STR_EMPTY,
        .type_expected = STR_EMPTY,
        .type_found = STR_EMPTY,
        .value_offset = 0,
        .length_first = 0,
        .length_second = 0,
        .node_count = nodes.length,
        .module = root,
        .foreign_count = 0,
        .definition_count = 0,
        .data_size_bytes = 0,
        .stack_limit_bytes = 0,
        .stack_top_bytes = 0,
        .status = WASM_BUILD_STATUS_OK,
        .has_memory = false,
        .has_data = false,
        .has_stack = false,
        .has_table = false,
        .has_heap = false,
    };
    builder.context_address = 0;
    builder.wrapper_count = 0;
    // Before anything counts the functions, which the omitted definitions are not.
    bool is_ok = wasm_omitted_collect(&builder);

    // Only the constant definitions are functions. A global variable is a global of the module.
    // The foreign ones are imported, and the others are defined in the module and exported.
    builder.foreign_count = wasm_function_count(&builder, root, true);
    size_t definition_count = wasm_function_count(&builder, root, false);
    builder.definition_count = definition_count;
    wasm_functions_number(&builder);
    // The wrappers are counted once the memory is known, see `wasm_data_measure`, which is needed
    // before the code is written.
    wasm_write_bytes(&builder.writer, WASM_MODULE_HEADER, sizeof(WASM_MODULE_HEADER));

    // The types are checked first, so that the sections below can rely on every type being known.
    // The size of the data is needed before the code is written, because the memory has to be
    // big enough for it and comes before the code. Foreign procedures that JavaScript cannot
    // provide are rejected before anything counts on all of them being imported.
    if (is_ok) {
        is_ok = wasm_check_foreign_targets(&builder);
    }
    if (is_ok) {
        is_ok = wasm_data_measure(&builder);
    }
    if (is_ok) {
        is_ok = wasm_check_structs(&builder);
    }
    if (is_ok) {
        is_ok = wasm_check_unions(&builder);
    }
    if (is_ok) {
        is_ok = wasm_check_signatures(&builder, root, definition_count);
    }
    if (is_ok) {
        is_ok = wasm_check_globals(&builder);
    }
    if (is_ok) {
        is_ok = wasm_pointer_calls_context_resolve(&builder);
    }
    if (is_ok) {
        wasm_globals_number(&builder);
        // The exported procedures are wrapped, see `wasm_wrapper_is_needed`.
        Ast_Node_Index wrapped = wasm_function_find(&builder, builder.nodes[root].first_child, false);
        for (size_t i = 0; i < definition_count; i += 1) {
            assert(wrapped != AST_NODE_INDEX_NONE);
            if (wasm_wrapper_is_needed(&builder, wrapped)) {
                builder.wrapper_count += 1;
            }
            wrapped = wasm_function_find(&builder, builder.nodes[wrapped].next_sibling, false);
        }
    }

    // The sections must come in this order, and each function refers to its type and to its body
    // by the index of its definition, so one count describes the type, function and code sections.
    if (is_ok) {
        wasm_build_type_section(&builder, root, definition_count);
        if (builder.foreign_count > 0) {
            wasm_build_import_section(&builder, root);
        }
        wasm_build_function_section(&builder, definition_count);
        if (builder.has_table) {
            wasm_build_table_section(&builder);
        }
        if (builder.has_memory) {
            wasm_build_memory_section(&builder);
        }
        if (wasm_global_slot_count(&builder) > 0 || builder.has_stack || builder.has_heap) {
            wasm_build_global_section(&builder);
        }
        is_ok = wasm_build_export_section(&builder, root, definition_count);
    }
    if (is_ok && builder.has_table) {
        wasm_build_element_section(&builder);
    }
    if (is_ok) {
        is_ok = wasm_build_code_section(&builder, root, definition_count);
    }
    if (is_ok && builder.has_memory) {
        wasm_build_data_section(&builder);
    }

    // A real error is more useful than the overflow that may follow from it, so the overflow is
    // only reported when nothing else went wrong.
    if (is_ok) {
        if (builder.writer.is_overflowed) {
            is_ok = wasm_fail(&builder, WASM_BUILD_STATUS_OUTPUT_TOO_LARGE, STR_EMPTY);
        }
    }

    // Nothing was built when there was an error, so no bytes are handed out.
    size_t length_bytes = 0;
    if (is_ok) {
        length_bytes = builder.writer.length;
    }

    assert(is_ok == (builder.status == WASM_BUILD_STATUS_OK));
    assert(builder.writer.length <= output_buffer.length);
    return (Wasm_Build_Result){
        .bytes = array_slice_make(output_buffer.elements, length_bytes),
        .subject = builder.subject,
        .detail = builder.detail,
        .type_expected = builder.type_expected,
        .type_found = builder.type_found,
        .value_offset = builder.value_offset,
        .length_first = builder.length_first,
        .length_second = builder.length_second,
        .missing = builder.missing,
        .status = builder.status,
    };
}

/**
 * Returns whether `definition` is a definition of the standard library, whose names are the name
 * of the package `mu`, a dot and their own.
 */
static bool wasm_definition_is_of_library(Wasm_Builder const *builder, Ast_Node_Index definition) {
    if (builder->nodes[definition].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION) {
        return false;
    }
    Str name = builder->nodes[definition].payload.constant_definition.name;
    return name.length > 3 && str_equals(str_make(name.bytes, 3), STR("mu."));
}

/**
 * Finds the definitions of the standard library that need the C library, which this target does
 * not have: the procedures of a `foreign libc` block, and the procedures of the library that use
 * one of them, directly or through others. They are not functions of the module, so that a program
 * that imports a file of the library for the rest of it is built. `wasm_check_foreign_targets`
 * rejects a program that uses one. Returns false after it recorded an error, which is more of them
 * than `WASM_OMITTED_COUNT_MAX`.
 */
static bool wasm_omitted_collect(Wasm_Builder *builder) {
    builder->omitted_count = 0;
    for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
        if (not wasm_definition_is_of_library(builder, node)) {
            continue;
        }
        Ast_Node_Index value = builder->nodes[node].first_child;
        if (builder->nodes[value].node_type != AST_NODE_TYPE_PROCEDURE ||
            not ast_procedure_is_foreign(builder->nodes, value) ||
            ast_procedure_foreign_target(builder->nodes, value) != AST_FOREIGN_TARGET_LIBC) {
            continue;
        }
        if (builder->omitted_count == WASM_OMITTED_COUNT_MAX) {
            return wasm_fail(builder, WASM_BUILD_STATUS_FOREIGN_TARGET_UNSUPPORTED,
                             builder->nodes[node].payload.constant_definition.name);
        }
        builder->omitted[builder->omitted_count] = node;
        builder->omitted_count += 1;
    }

    // Every round that does not end adds a definition, so there are at most as many rounds as
    // there is room for definitions.
    bool is_added = builder->omitted_count > 0;
    for (size_t round = 0; round <= WASM_OMITTED_COUNT_MAX && is_added; round += 1) {
        is_added = false;
        for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
            if (builder->bindings[node].kind != SEMANTIC_BINDING_KIND_CONSTANT ||
                not wasm_definition_is_omitted(builder, builder->bindings[node].target)) {
                continue;
            }
            Ast_Node_Index user = wasm_enclosing_definition(builder, node);
            if (user == AST_NODE_INDEX_NONE || wasm_definition_is_omitted(builder, user) ||
                not wasm_definition_is_of_library(builder, user)) {
                continue;
            }
            if (builder->omitted_count == WASM_OMITTED_COUNT_MAX) {
                return wasm_fail(builder, WASM_BUILD_STATUS_FOREIGN_TARGET_UNSUPPORTED,
                                 builder->nodes[user].payload.constant_definition.name);
            }
            builder->omitted[builder->omitted_count] = user;
            builder->omitted_count += 1;
            is_added = true;
        }
    }
    return true;
}

/**
 * Returns whether `definition` is left out of the module, see `wasm_omitted_collect`.
 */
static bool wasm_definition_is_omitted(Wasm_Builder const *builder, Ast_Node_Index definition) {
    for (size_t i = 0; i < builder->omitted_count; i += 1) {
        if (builder->omitted[i] == definition) {
            return true;
        }
    }
    return false;
}

/**
 * Returns the definition of the module that `node` is in, or `AST_NODE_INDEX_NONE` for a node that
 * is in none.
 */
static Ast_Node_Index wasm_enclosing_definition(Wasm_Builder const *builder, Ast_Node_Index node) {
    Ast_Node_Index current = node;
    // Each step goes up one level, so there are fewer steps than nodes.
    for (size_t i = 0; i < builder->node_count && current != AST_NODE_INDEX_NONE; i += 1) {
        Ast_Node_Index parent = wasm_parent_find(builder, current);
        if (parent == builder->module) {
            return current;
        }
        current = parent;
    }
    return AST_NODE_INDEX_NONE;
}

/**
 * Checks that every foreign procedure is declared in a `foreign js ->` block, because the module
 * imports its foreign procedures from JavaScript and there is no C library to import from, and
 * that `str_to_c_str` is only given string literals and constants that are strings. Returns false
 * after it recorded an error.
 */
static bool wasm_check_foreign_targets(Wasm_Builder *builder) {
    for (size_t i = 0; i < builder->node_count; i += 1) {
        // `str_to_c_str` is the address of a string literal, which has a zero after its bytes. A
        // constant that is a string is a literal too. Any other string has no zero after it, so
        // the target cannot make a `C_Str` of it.
        if (builder->nodes[i].node_type == AST_NODE_TYPE_CALL &&
            builder->bindings[i].kind == SEMANTIC_BINDING_KIND_NONE &&
            str_equals(builder->nodes[i].payload.call.name, STR("str_to_c_str"))) {
            Ast_Node_Index argument = builder->nodes[i].first_child;
            if (argument == AST_NODE_INDEX_NONE ||
                not wasm_is_constant(builder, argument) ||
                builder->constants[argument].string == AST_NODE_INDEX_NONE) {
                return wasm_fail(builder, WASM_BUILD_STATUS_BUILT_IN_UNSUPPORTED,
                                 builder->nodes[i].payload.call.name);
            }
        }
    }

    // The program cannot use what was left out: the C library is not there for it.
    for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
        if (builder->bindings[node].kind == SEMANTIC_BINDING_KIND_CONSTANT &&
            wasm_definition_is_omitted(builder, builder->bindings[node].target)) {
            Ast_Node_Index user = wasm_enclosing_definition(builder, node);
            if (user != AST_NODE_INDEX_NONE && not wasm_definition_is_omitted(builder, user)) {
                // The name as the program writes it, so that the error is at the use.
                Str name = builder->nodes[node].node_type == AST_NODE_TYPE_CALL
                               ? builder->nodes[node].payload.call.name
                               : builder->nodes[node].payload.identifier.name;
                return wasm_fail(builder, WASM_BUILD_STATUS_LIBRARY_PROCEDURE_UNSUPPORTED, name);
            }
        }
    }

    Ast_Node_Index definition =
        wasm_constant_find(builder, builder->nodes[builder->module].first_child);
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && definition != AST_NODE_INDEX_NONE; i += 1) {
        if (wasm_constant_is_foreign(builder, definition)) {
            Ast_Node_Index procedure = builder->nodes[definition].first_child;
            if (ast_procedure_foreign_target(builder->nodes, procedure) !=
                AST_FOREIGN_TARGET_JS) {
                return wasm_fail(builder, WASM_BUILD_STATUS_FOREIGN_TARGET_UNSUPPORTED,
                                 builder->nodes[definition].payload.constant_definition.name);
            }
        }
        definition = wasm_constant_find(builder, builder->nodes[definition].next_sibling);
    }

    return true;
}

/**
 * Measures the bytes of all the string literals, and decides from them and from the arrays whether
 * the module has a memory, and how big it is. The data is at the start of the memory, and the stack
 * of the arrays is after it, where it grows down from the end of the memory. Returns false after it
 * recorded an error when they do not fit in the memory.
 */
static bool wasm_data_measure(Wasm_Builder *builder) {
    assert(builder->data_size_bytes == 0);
    assert(not builder->has_memory);

    size_t size_bytes = 0;
    bool has_literal = false;
    bool has_array_type = false;
    bool has_array_literal = false;
    bool has_address_of = false;
    bool has_pointer = false;
    bool has_procedure_pointer = false;
    bool has_heap = false;
    size_t reflection_bytes = 0;
    for (size_t i = 0; i < builder->node_count; i += 1) {
        if (builder->nodes[i].node_type == AST_NODE_TYPE_TYPE_INFO_OF) {
            reflection_bytes += wasm_type_info_region_bytes(builder, (Ast_Node_Index)i);
        }
        if (wasm_call_is_make(builder, (Ast_Node_Index)i) ||
            wasm_call_is_destroy(builder, (Ast_Node_Index)i) ||
            wasm_call_is_field_append(builder, (Ast_Node_Index)i)) {
            has_heap = true;
        }
        if (builder->nodes[i].node_type == AST_NODE_TYPE_PROCEDURE_TYPE) {
            has_procedure_pointer = true;
        } else if (builder->nodes[i].node_type == AST_NODE_TYPE_IDENTIFIER &&
                   builder->bindings[i].kind == SEMANTIC_BINDING_KIND_CONSTANT) {
            // The name of a procedure that is not called is the pointer to it.
            Ast_Node_Index constant_value = builder->nodes[builder->bindings[i].target].first_child;
            if (builder->nodes[constant_value].node_type == AST_NODE_TYPE_PROCEDURE) {
                has_procedure_pointer = true;
            }
        }
        if (builder->nodes[i].node_type == AST_NODE_TYPE_STRING_LITERAL) {
            has_literal = true;
            // The literals are in the data in the order of the nodes, so this one is after the
            // ones before it. An address that does not fit in 32 bits is rejected below.
            builder->table->entries[i].number = (uint32_t)size_bytes;
            // Each literal is shorter than 4 GiB and there are fewer than 4 Gi of them, so the
            // sum fits in 64 bits.
            size_bytes += wasm_string_size_bytes(&builder->nodes[i]);
        } else if (builder->nodes[i].node_type == AST_NODE_TYPE_ARRAY_TYPE) {
            has_array_type = true;
        } else if (builder->nodes[i].node_type == AST_NODE_TYPE_ARRAY_LITERAL ||
                   wasm_cast_is_array(builder, (Ast_Node_Index)i)) {
            // The array that a cast to bytes makes is in the stack of the module like an array
            // literal is.
            has_array_literal = true;
        } else if (builder->nodes[i].node_type == AST_NODE_TYPE_ADDRESS_OF) {
            has_address_of = true;
        } else if (builder->nodes[i].node_type == AST_NODE_TYPE_DEREFERENCE ||
                   builder->nodes[i].node_type == AST_NODE_TYPE_POINTER_TYPE) {
            has_pointer = true;
        }
    }

    // The information about types is after the string literals, at an address that is a multiple of
    // the size of an element, so that its slots are aligned.
    size_t strings_bytes = size_bytes;
    size_bytes = (size_bytes + WASM_ELEMENT_SIZE_BYTES - 1) / WASM_ELEMENT_SIZE_BYTES *
                 WASM_ELEMENT_SIZE_BYTES;
    size_bytes += reflection_bytes;

    // Addresses and lengths are written as `i32.const`, whose immediate is signed, so they stay
    // below 2 GiB. A module that big would not fit in the output anyway, so the same status says
    // it. The stack and the rounding up to a whole page are counted too.
    size_t stack_limit_bytes = (size_bytes + WASM_ELEMENT_SIZE_BYTES - 1) /
                               WASM_ELEMENT_SIZE_BYTES * WASM_ELEMENT_SIZE_BYTES;
    // The context that the exported functions give, with its allocator, is before the stack, see
    // `wasm_context_data_write`. The address 0 is `nil`, so when the data is empty the context is
    // not at the start of the memory but after 8 bytes that nothing uses.
    if (stack_limit_bytes == 0) {
        stack_limit_bytes = WASM_ELEMENT_SIZE_BYTES;
    }
    builder->context_address = stack_limit_bytes;
    stack_limit_bytes += WASM_CONTEXT_SIZE_BYTES;
    size_t stack_top_bytes = stack_limit_bytes + WASM_STACK_SIZE_BYTES;
    stack_top_bytes = (stack_top_bytes + WASM_MEMORY_PAGE_SIZE_BYTES - 1) /
                      WASM_MEMORY_PAGE_SIZE_BYTES * WASM_MEMORY_PAGE_SIZE_BYTES;
    if (size_bytes > INT32_MAX || stack_top_bytes > INT32_MAX) {
        return wasm_fail(builder, WASM_BUILD_STATUS_OUTPUT_TOO_LARGE, STR_EMPTY);
    }

    // Without information about types the data is the strings alone.
    if (reflection_bytes == 0) {
        size_bytes = strings_bytes;
    }
    builder->data_size_bytes = size_bytes;
    builder->has_data = has_literal || reflection_bytes > 0;
    // The elements of an array slice are read from memory, so a module that has a type for one
    // needs a memory, also when it has no array of its own. A pointer points into the memory, so a
    // module that has a pointer type or follows a pointer needs one as well, also when it takes no
    // address itself, because a caller from JavaScript can pass the address of something it wrote.
    // Every procedure has the pointer to the context as its first parameter, so every module that
    // has a procedure has one, see `wasm_wrapper_is_needed`.
    builder->has_memory = has_literal || has_array_type || has_array_literal || has_address_of ||
                          has_pointer || reflection_bytes > 0 || has_heap;
    // The elements that `make` makes are in the memory, after everything else, see
    // `wasm_heap_start_bytes`.
    builder->has_heap = has_heap;
    // A variable whose address is taken is on the stack, in the frame of its procedure, like the
    // elements of an array literal.
    builder->has_stack = has_array_literal || has_address_of;
    // A pointer to a procedure is an index in the table, so the module needs one as soon as such a
    // pointer can be made, which is when a procedure is used as a value, or called, which needs a
    // type of a pointer to a procedure to be written.
    builder->has_table = has_procedure_pointer;
    builder->stack_limit_bytes = stack_limit_bytes;
    builder->stack_top_bytes = stack_top_bytes;
    return true;
}

/**
 * Checks the types of the signature of every procedure: its parameters, and its return type when
 * it has one, and the same for every procedure type. Returns false after it recorded an error.
 * What comes after can ask for the type of a parameter or of a result and assume that it is known.
 */
static bool wasm_check_signatures(Wasm_Builder *builder, Ast_Node_Index module,
                                  size_t definition_count) {
    assert(module < builder->node_count);
    assert(builder->nodes[module].node_type == AST_NODE_TYPE_MODULE);

    // The numbers of an enum are of the type that its definition writes, which is `Int`.
    for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
        if (builder->nodes[node].node_type == AST_NODE_TYPE_ENUM_TYPE &&
            not str_equals(builder->nodes[node].payload.enum_type.value_type, STR("Int"))) {
            return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                             builder->nodes[node].payload.enum_type.value_type);
        }
    }

    // The types in the types of pointers to procedures too, wherever they are written.
    for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
        if (builder->nodes[node].node_type != AST_NODE_TYPE_PROCEDURE_TYPE) {
            continue;
        }
        size_t parameter_count = wasm_signature_parameter_count(builder, node);
        for (size_t i = 0; i < parameter_count; i += 1) {
            Ast_Node_Index parameter = wasm_signature_parameter_type(builder, node, i);
            if (wasm_type_of_node(builder, parameter).kind == WASM_VALUE_TYPE_NONE) {
                return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                                 wasm_type_subject(builder, parameter));
            }
        }
        Str unsupported = wasm_signature_return_unsupported(builder, node);
        if (unsupported.bytes != NULL) {
            return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED, unsupported);
        }
    }

    Ast_Node_Index definition = wasm_constant_find(builder, builder->nodes[module].first_child);
    for (size_t i = 0; i < definition_count; i += 1) {
        assert(definition != AST_NODE_INDEX_NONE);

        // A string has no signature to check: it has no parameters, and its type is known. The
        // member of an enum has a type that is known as well, but it must be a member of an enum.
        Ast_Node_Index value = builder->nodes[definition].first_child;
        if (builder->nodes[value].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
            Ast_Node_Index enum_node = wasm_enum_of_access(builder, value);
            Str member_name = builder->nodes[value].payload.field_access.name;
            if (enum_node == AST_NODE_INDEX_NONE) {
                return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                                 builder->nodes[builder->nodes[value].first_child]
                                     .payload.identifier.name);
            }
            size_t number = 0;
            if (not wasm_enum_member_find(builder, enum_node, member_name, &number)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_ENUM_MEMBER_UNKNOWN, member_name);
            }
        }
        if (builder->nodes[value].node_type == AST_NODE_TYPE_PROCEDURE) {
            size_t parameter_count = wasm_parameter_count(builder, value);
            Ast_Node_Index parameter = builder->nodes[value].first_child;
            for (size_t j = 0; j < parameter_count; j += 1) {
                assert(parameter != AST_NODE_INDEX_NONE);
                Ast_Node const *parameter_node = &builder->nodes[parameter];
                assert(parameter_node->node_type == AST_NODE_TYPE_PARAMETER);

                Ast_Node_Index type = parameter_node->first_child;
                Wasm_Type parameter_type = wasm_type_of_node(builder, type);
                if (parameter_type.kind == WASM_VALUE_TYPE_NONE) {
                    return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                                     wasm_type_subject(builder, type));
                }
                // The elements of an array are in the frame of the procedure that has it, and a
                // parameter would have to be a copy of them, so an array slice is passed instead.
                if (parameter_type.kind == WASM_VALUE_TYPE_ARRAY ||
                    parameter_type.kind == WASM_VALUE_TYPE_DYNAMIC) {
                    return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_TYPE_MISPLACED,
                                     wasm_type_subject(builder, type));
                }

                parameter = parameter_node->next_sibling;
            }

            Str unsupported = wasm_signature_return_unsupported(builder, value);
            if (unsupported.bytes != NULL) {
                return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED, unsupported);
            }
        }

        definition = wasm_constant_find(builder, builder->nodes[definition].next_sibling);
    }

    return true;
}

/**
 * Returns the first constant definition among `from` and the siblings after it, or
 * `AST_NODE_INDEX_NONE` when there is none. `from` can be `AST_NODE_INDEX_NONE`. The children of
 * the module are constant definitions, which become functions, and global variables, which do not.
 */
static Ast_Node_Index wasm_constant_find(Wasm_Builder const *builder, Ast_Node_Index from) {
    Ast_Node_Index current = from;
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && current != AST_NODE_INDEX_NONE; i += 1) {
        // A struct, an enum and an attribute are constants too, but they are not functions.
        if (builder->nodes[current].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
            not ast_node_type_is_declaration(
                builder->nodes[builder->nodes[current].first_child].node_type) &&
            not wasm_definition_is_omitted(builder, current)) {
            return current;
        }
        current = builder->nodes[current].next_sibling;
    }

    return AST_NODE_INDEX_NONE;
}

/**
 * The parser gives every call the context, and the type of a pointer to a procedure, which says
 * whether it takes it, is only known here: the calls through a pointer that takes none have it
 * taken out. Returns false after it recorded an error, which is a pointer that takes the context in
 * a contextless procedure.
 */
static bool wasm_pointer_calls_context_resolve(Wasm_Builder *builder) {
    bool has_context = false;
    for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
        // The nodes of a procedure come after its own, up to the next one.
        if (builder->nodes[node].node_type == AST_NODE_TYPE_PROCEDURE) {
            has_context = ast_signature_takes_context(builder->nodes, node);
        }
        if (builder->nodes[node].node_type != AST_NODE_TYPE_CALL) {
            continue;
        }
        Semantic_Binding_Kind kind = builder->bindings[node].kind;
        if (kind != SEMANTIC_BINDING_KIND_PARAMETER && kind != SEMANTIC_BINDING_KIND_VARIABLE &&
            kind != SEMANTIC_BINDING_KIND_GLOBAL) {
            continue;
        }
        Ast_Node_Index signature = wasm_call_signature(builder, node);
        if (signature == AST_NODE_INDEX_NONE) {
            continue;
        }
        if (not ast_signature_takes_context(builder->nodes, signature)) {
            ast_call_context_take_out(builder->nodes, node);
        } else if (not has_context) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CONTEXT_MISSING,
                             builder->nodes[node].payload.call.name);
        }
    }
    return true;
}

/**
 * Returns whether the constant `definition` is a procedure that is declared in a `foreign js ->`
 * block, which is imported and has no body in the module.
 */
static bool wasm_constant_is_foreign(Wasm_Builder const *builder, Ast_Node_Index definition) {
    assert(definition < builder->node_count);
    assert(builder->nodes[definition].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION);

    Ast_Node_Index value = builder->nodes[definition].first_child;
    return builder->nodes[value].node_type == AST_NODE_TYPE_PROCEDURE &&
           ast_procedure_is_foreign(builder->nodes, value);
}

/**
 * Returns the first function among the constant definitions `from` and the siblings after it that
 * is foreign when `is_foreign` is set and defined in the module otherwise, or
 * `AST_NODE_INDEX_NONE` when there is none. `from` can be `AST_NODE_INDEX_NONE`.
 */
static Ast_Node_Index wasm_function_find(Wasm_Builder const *builder, Ast_Node_Index from,
                                         bool is_foreign) {
    Ast_Node_Index current = wasm_constant_find(builder, from);
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && current != AST_NODE_INDEX_NONE; i += 1) {
        if (wasm_constant_is_foreign(builder, current) == is_foreign) {
            return current;
        }
        current = wasm_constant_find(builder, builder->nodes[current].next_sibling);
    }

    return AST_NODE_INDEX_NONE;
}

/**
 * Returns the number of functions of `module` that are foreign when `is_foreign` is set, and of
 * those that are defined in it otherwise.
 */
static size_t wasm_function_count(Wasm_Builder const *builder, Ast_Node_Index module,
                                  bool is_foreign) {
    assert(module < builder->node_count);

    size_t count = 0;
    Ast_Node_Index definition = wasm_function_find(builder, builder->nodes[module].first_child,
                                                   is_foreign);
    for (size_t i = 0; i < builder->node_count && definition != AST_NODE_INDEX_NONE; i += 1) {
        count += 1;
        definition = wasm_function_find(builder, builder->nodes[definition].next_sibling,
                                        is_foreign);
    }

    return count;
}

/**
 * Returns the index of the function that the constant `definition` is, in the function index space
 * of WebAssembly, where the imported functions come first. So a foreign procedure has the number of
 * foreign procedures above it, and any other has the number of foreign procedures there are in all
 * and the number of functions above it that are not foreign. That is not the position of the
 * definition among the constants, which does not tell the two kinds apart.
 */
static size_t wasm_function_index(Wasm_Builder const *builder, Ast_Node_Index definition) {
    assert(definition < builder->node_count);
    assert(builder->nodes[definition].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION);

    return builder->table->entries[definition].number;
}

/**
 * Gives every constant that is a function its index, see `wasm_function_index`.
 */
static void wasm_functions_number(Wasm_Builder *builder) {
    size_t foreign_index = 0;
    size_t defined_index = builder->foreign_count;
    Ast_Node_Index current =
        wasm_constant_find(builder, builder->nodes[builder->module].first_child);
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && current != AST_NODE_INDEX_NONE; i += 1) {
        size_t *index = &defined_index;
        if (wasm_constant_is_foreign(builder, current)) {
            index = &foreign_index;
        }
        builder->table->entries[current].number = (uint32_t)*index;
        *index += 1;
        current = wasm_constant_find(builder, builder->nodes[current].next_sibling);
    }
}

/**
 * Returns the pointer to the procedure that the constant `definition` is, which is its slot in the
 * table of the module: the function index plus one, because slot 0 is for `nil`, see
 * `wasm_build_table_section`.
 */
static size_t wasm_procedure_table_index(Wasm_Builder const *builder, Ast_Node_Index definition) {
    assert(builder->has_table);

    return wasm_function_index(builder, definition) + 1;
}

/**
 * Returns the initial value of the global variable `global`, which is its last child.
 */
static Ast_Node_Index wasm_global_value(Wasm_Builder const *builder, Ast_Node_Index global) {
    assert(global < builder->node_count);
    assert(builder->nodes[global].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION);

    Ast_Node_Index value = builder->nodes[global].last_child;
    assert(value != AST_NODE_INDEX_NONE);
    return value;
}

/**
 * Returns the type of the global variable `global`: the one its definition gives, which is the
 * child after the attributes, or else the type of its value. Returns a type of the kind
 * `WASM_VALUE_TYPE_NONE` when the type that the definition gives is not one that the target has,
 * which `wasm_check_globals` rejects.
 */
static Wasm_Type wasm_global_type(Wasm_Builder const *builder, Ast_Node_Index global) {
    assert(global < builder->node_count);
    assert(builder->nodes[global].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION);

    Ast_Node_Index type = wasm_global_type_node(builder, global);
    if (type != AST_NODE_INDEX_NONE) {
        return wasm_type_of_node(builder, type);
    }
    // Without a type the only child left is the value, which is a constant, and the global has
    // its type, which is the default type of an untyped constant.
    return wasm_expression_type(builder, wasm_global_value(builder, global));
}

/**
 * Returns the type that the definition of the global variable `global` gives, which is the child
 * after the attributes, or `AST_NODE_INDEX_NONE` when it gives none.
 */
static Ast_Node_Index wasm_global_type_node(Wasm_Builder const *builder, Ast_Node_Index global) {
    assert(global < builder->node_count);
    assert(builder->nodes[global].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION);

    Ast_Node_Index child = builder->nodes[global].first_child;
    // Every child is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count; i += 1) {
        assert(child != AST_NODE_INDEX_NONE);
        if (builder->nodes[child].node_type != AST_NODE_TYPE_ATTRIBUTE) {
            break;
        }
        child = builder->nodes[child].next_sibling;
    }

    if (wasm_node_is_type(builder, child)) {
        return child;
    }
    return AST_NODE_INDEX_NONE;
}

/**
 * Checks the type of every global variable: the type it gives must be one that the target has, and
 * the value must be of that type. Returns false after it recorded an error. What comes after can
 * ask for the type of a global variable and assume that it is known.
 */
static bool wasm_check_globals(Wasm_Builder *builder) {
    Ast_Node_Index global = builder->nodes[builder->module].first_child;
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && global != AST_NODE_INDEX_NONE; i += 1) {
        if (builder->nodes[global].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION) {
            Wasm_Type global_type = wasm_global_type(builder, global);
            Ast_Node_Index value = wasm_global_value(builder, global);
            // Information about a type is known when the program is compiled, so it is a constant
            // like a literal is. The array of the members is in the data of the module, and the
            // global holds its address.
            if (builder->nodes[value].node_type == AST_NODE_TYPE_TYPE_INFO_OF) {
                Ast_Node_Index type_name = builder->nodes[value].first_child;
                return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_INFO_MISPLACED,
                                 wasm_type_subject(builder, type_name));
            }
            if (wasm_type_info_access_is(builder, value)) {
                if (not wasm_type_info_check(builder, value)) {
                    return false;
                }
                Ast_Node_Index declared = wasm_global_type_node(builder, global);
                if (declared != AST_NODE_INDEX_NONE &&
                    not wasm_type_equals(wasm_type_info_type(builder, value), global_type)) {
                    return wasm_fail(
                        builder, WASM_BUILD_STATUS_VARIABLE_TYPE_MISMATCH,
                        builder->nodes[global].payload.global_variable_definition.name);
                }
                if (declared != AST_NODE_INDEX_NONE &&
                    global_type.kind == WASM_VALUE_TYPE_ARRAY &&
                    builder->nodes[declared].payload.array_type.length_kind ==
                        AST_ARRAY_LENGTH_FIXED &&
                    (size_t)builder->nodes[declared].payload.array_type.length !=
                        wasm_type_info_member_count(builder, value)) {
                    return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_LENGTH_MISMATCH,
                                     wasm_type_subject(builder, declared));
                }
                global = builder->nodes[global].next_sibling;
                continue;
            }
            if (not wasm_is_constant(builder, value)) {
                // The analysis checked that anything else is a constant, so this follows
                // `type_info_of(...)`, which only its field can.
                return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_INFO_MISPLACED,
                                 builder->nodes[global].payload.global_variable_definition.name);
            }
            // The global would hold the address of a string, which an untyped string can be, but
            // a `C_Str` is only for what is passed to the C functions of the program, as an
            // argument or in a variable of a procedure.
            if (global_type.kind == WASM_VALUE_TYPE_C_STR) {
                return wasm_fail(builder, WASM_BUILD_STATUS_VARIABLE_TYPE_MISMATCH,
                                 builder->nodes[global].payload.global_variable_definition.name);
            }
            if (global_type.kind == WASM_VALUE_TYPE_NONE) {
                // The only way to have no type is a type name that the target does not have, and
                // it is the child before the value.
                Ast_Node_Index type = wasm_global_type_node(builder, global);
                assert(type != AST_NODE_INDEX_NONE);
                return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                                 wasm_type_subject(builder, type));
            }
            // A global is set once, from a literal, and no literal makes an array or a slice.
            if (global_type.kind == WASM_VALUE_TYPE_ARRAY ||
                global_type.kind == WASM_VALUE_TYPE_DYNAMIC ||
                global_type.kind == WASM_VALUE_TYPE_SLICE) {
                Ast_Node_Index type = wasm_global_type_node(builder, global);
                assert(type != AST_NODE_INDEX_NONE);
                return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_TYPE_MISPLACED,
                                 wasm_type_subject(builder, type));
            }
            if (not wasm_value_is_accepted(builder, global_type, value)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_VARIABLE_TYPE_MISMATCH,
                                 builder->nodes[global].payload.global_variable_definition.name);
            }
        }
        global = builder->nodes[global].next_sibling;
    }

    return true;
}

/**
 * Returns the index of the first WebAssembly global that holds the global variable `global`: the
 * number of globals that the global variables before it take, which is not their number, because a
 * `Str` takes two. The types of the global variables must be known.
 */
static size_t wasm_global_slot_index(Wasm_Builder const *builder, Ast_Node_Index global) {
    assert(global < builder->node_count);
    assert(builder->nodes[global].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION);

    return builder->table->entries[global].number;
}

/**
 * Gives every global variable the first of its slots, which are after the ones of the global
 * variables above it, and counts the slots, see `wasm_global_slot_count`. The types of the global
 * variables have been checked.
 */
static void wasm_globals_number(Wasm_Builder *builder) {
    size_t slot_count = 0;
    Ast_Node_Index current = builder->nodes[builder->module].first_child;
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && current != AST_NODE_INDEX_NONE; i += 1) {
        if (builder->nodes[current].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION) {
            builder->table->entries[current].number = (uint32_t)slot_count;
            slot_count += wasm_type_slot_count(builder, wasm_global_type(builder, current));
        }
        current = builder->nodes[current].next_sibling;
    }
    builder->global_slot_count = slot_count;
}

/**
 * Returns the number of WebAssembly globals that all the global variables take together.
 */
static size_t wasm_global_slot_count(Wasm_Builder const *builder) {
    return builder->global_slot_count;
}

/**
 * Writes the global section, which has the WebAssembly globals of all the global variables, in the
 * order of the source: one for an `Int` or a `Bool`, and two for a `Str`, its address and its
 * length. They are mutable, so a procedure can assign to them, and the initial value is a constant
 * expression, which is evaluated once when the module is instantiated. That is why the value of a
 * global variable is a constant, which the analysis worked out. The address of a string is where
 * its bytes are in the data section, which is the length of the strings whose nodes come before it.
 * The types must have been checked by `wasm_check_globals`. When the program has array literals,
 * the stack pointer comes after the globals of the program.
 */
static void wasm_build_global_section(Wasm_Builder *builder) {
    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_GLOBAL);
    size_t stack_global_count = 0;
    if (builder->has_stack) {
        stack_global_count = 1;
    }
    size_t heap_global_count = 0;
    if (builder->has_heap) {
        heap_global_count = WASM_HEAP_GLOBAL_COUNT;
    }
    wasm_write_unsigned(&builder->writer,
                        wasm_global_slot_count(builder) + stack_global_count + heap_global_count);

    Ast_Node_Index global = builder->nodes[builder->module].first_child;
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && global != AST_NODE_INDEX_NONE; i += 1) {
        if (builder->nodes[global].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION) {
            Wasm_Type value_type = wasm_global_type(builder, global);
            Ast_Node_Index value = wasm_global_value(builder, global);

            // All are written as `i32.const`, `i64.const` or `f32.const` followed by the end of
            // the expression.
            if (wasm_type_info_access_is(builder, value)) {
                // The array of the members is in the data, and the global is its address. The name
                // of the type is a `Str`, which is two globals: its address and its length.
                Ast_Node_Index info = builder->nodes[value].first_child;
                size_t slot_count = wasm_type_slot_count(builder, value_type);
                for (size_t slot = 0; slot < slot_count; slot += 1) {
                    wasm_write_byte(&builder->writer, WASM_TYPE_I32);
                    wasm_write_byte(&builder->writer, WASM_GLOBAL_MUTABLE);
                    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_CONST);
                    if (value_type.kind == WASM_VALUE_TYPE_ARRAY) {
                        wasm_write_signed(&builder->writer,
                                          (int64_t)wasm_type_info_address(builder, info));
                    } else {
                        Ast_Node_Index enum_node = wasm_type_info_enum(builder, info);
                        Str name = builder->nodes[wasm_parent_find(builder, enum_node)]
                                       .payload.constant_definition.name;
                        size_t name_address = wasm_type_info_address(builder, info) +
                                              wasm_children_count(builder, enum_node) *
                                                  WASM_ENUM_MEMBER_INFO_SLOT_COUNT *
                                                  WASM_ELEMENT_SIZE_BYTES;
                        int64_t name_part = (int64_t)name.length;
                        if (slot == 0) {
                            name_part = (int64_t)name_address;
                        }
                        wasm_write_signed(&builder->writer, name_part);
                    }
                    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
                }
            } else {
                // Any other value is a constant, which the analysis worked out, and the global
                // starts with it as a value of its type. A `Str` is two globals, the address and
                // the length of its literal, and anything else is one.
                Constant_Value constant = builder->constants[value];
                assert(constant.status == CONSTANT_STATUS_OK);
                if (value_type.kind == WASM_VALUE_TYPE_STR) {
                    Ast_Node const *literal = &builder->nodes[constant.string];
                    // Both are below 2 GiB, because `wasm_data_measure` checked the total.
                    int64_t parts[2] = {
                        (int64_t)wasm_string_address(builder, constant.string),
                        (int64_t)literal->payload.string_literal.text.length,
                    };
                    for (size_t slot = 0; slot < 2; slot += 1) {
                        wasm_write_byte(&builder->writer, WASM_TYPE_I32);
                        wasm_write_byte(&builder->writer, WASM_GLOBAL_MUTABLE);
                        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_CONST);
                        wasm_write_signed(&builder->writer, parts[slot]);
                        wasm_write_byte(&builder->writer, WASM_OPCODE_END);
                    }
                } else if (value_type.kind == WASM_VALUE_TYPE_INT ||
                           value_type.kind == WASM_VALUE_TYPE_I64 ||
                           value_type.kind == WASM_VALUE_TYPE_U64) {
                    wasm_write_byte(&builder->writer, WASM_TYPE_I64);
                    wasm_write_byte(&builder->writer, WASM_GLOBAL_MUTABLE);
                    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
                    wasm_write_signed(&builder->writer, constant.integer);
                    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
                } else if (value_type.kind == WASM_VALUE_TYPE_F32 ||
                           value_type.kind == WASM_VALUE_TYPE_F64) {
                    wasm_write_byte(&builder->writer, wasm_type_slot_kind(builder, value_type, 0));
                    wasm_write_byte(&builder->writer, WASM_GLOBAL_MUTABLE);
                    wasm_write_float_const(&builder->writer, value_type, constant.floating);
                    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
                } else {
                    // A `Byte`, a `Bool`, a `Rune` and an `I32` are 32-bit values, and the number is
                    // from 0 to 255, 0 or 1, a code point, or one that fits in 32 bits, which the
                    // check of the global made sure of.
                    assert(value_type.kind == WASM_VALUE_TYPE_BYTE ||
                           value_type.kind == WASM_VALUE_TYPE_BOOL ||
                           value_type.kind == WASM_VALUE_TYPE_I32 ||
                           value_type.kind == WASM_VALUE_TYPE_U32 ||
                           value_type.kind == WASM_VALUE_TYPE_RUNE);
                    wasm_write_byte(&builder->writer, WASM_TYPE_I32);
                    wasm_write_byte(&builder->writer, WASM_GLOBAL_MUTABLE);
                    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_CONST);
                    // A `U32` above 2147483647 is the negative number that has its 32 bits.
                    wasm_write_signed(&builder->writer,
                                      (int64_t)(int32_t)(uint32_t)constant.integer);
                    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
                }
            }
        }
        global = builder->nodes[global].next_sibling;
    }

    // The last global is the stack pointer, which starts at the top of the stack, because the stack
    // grows down. It is after the globals of the program, see `wasm_stack_global_index`.
    if (builder->has_stack) {
        wasm_write_byte(&builder->writer, WASM_TYPE_I32);
        wasm_write_byte(&builder->writer, WASM_GLOBAL_MUTABLE);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_CONST);
        wasm_write_signed(&builder->writer, (int64_t)builder->stack_top_bytes);
        wasm_write_byte(&builder->writer, WASM_OPCODE_END);
    }

    // The globals of the heap come last: where it ends, which is where the memory ended when the
    // module started, because the heap has nothing in it then, and the first block that is free,
    // which is none, the address 0, because nothing was freed.
    if (builder->has_heap) {
        int64_t const starts[WASM_HEAP_GLOBAL_COUNT] = {
            (int64_t)wasm_heap_start_bytes(builder),
            0,
        };
        for (size_t i = 0; i < WASM_HEAP_GLOBAL_COUNT; i += 1) {
            wasm_write_byte(&builder->writer, WASM_TYPE_I32);
            wasm_write_byte(&builder->writer, WASM_GLOBAL_MUTABLE);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I32_CONST);
            wasm_write_signed(&builder->writer, starts[i]);
            wasm_write_byte(&builder->writer, WASM_OPCODE_END);
        }
    }

    wasm_block_end(&builder->writer, section);
}

/**
 * Returns the index of the global that is the stack pointer, which is the one after the globals of
 * the program. The module has it when `has_stack` is set.
 */
static size_t wasm_stack_global_index(Wasm_Builder const *builder) {
    assert(builder->has_stack);

    return wasm_global_slot_count(builder);
}

/**
 * Returns the index of the global of the heap `global`, which is after the globals of the program
 * and the stack pointer, see `wasm_build_global_section`. The module has it when `has_heap` is set.
 */
static size_t wasm_heap_global_index(Wasm_Builder const *builder, Wasm_Heap_Global global) {
    assert(builder->has_heap);
    assert((size_t)global < WASM_HEAP_GLOBAL_COUNT);

    size_t index = wasm_global_slot_count(builder) + (size_t)global;
    if (builder->has_stack) {
        index += 1;
    }
    return index;
}

/**
 * Writes the type section, which has one function type per function: first the foreign procedures,
 * which are the imported functions, and then the definitions of the module, so that the function at
 * index `i` has the type at index `i`. The type is the parameters and the result of its procedure.
 * Types are not shared, because that would save only a few bytes. After them come the types of the
 * pointers to procedures whose signature no procedure has first, see `wasm_signature_canonical`.
 * The types in the signatures must have been checked by `wasm_check_signatures`.
 */
static void wasm_build_type_section(Wasm_Builder *builder, Ast_Node_Index module,
                                    size_t definition_count) {
    assert(module < builder->node_count);
    assert(builder->nodes[module].node_type == AST_NODE_TYPE_MODULE);

    // The types of the procedures are followed by the signature of each type of a pointer to a
    // procedure that no procedure has the signature of first, see `wasm_signature_canonical`, and
    // then by the types of the functions of the heap, when the module has one.
    size_t signature_count = wasm_signature_count(builder);
    size_t heap_function_count = 0;
    if (builder->has_heap) {
        heap_function_count = WASM_HEAP_FUNCTION_COUNT;
    }

    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_TYPE);
    wasm_write_unsigned(&builder->writer, builder->foreign_count + definition_count +
                                              signature_count + heap_function_count +
                                              builder->wrapper_count);

    // Every function is in one of the two passes, and the foreign ones are first.
    for (int pass = 0; pass < 2; pass += 1) {
        bool is_foreign = pass == 0;
        size_t count = definition_count;
        if (is_foreign) {
            count = builder->foreign_count;
        }

        Ast_Node_Index definition =
            wasm_function_find(builder, builder->nodes[module].first_child, is_foreign);
        for (size_t i = 0; i < count; i += 1) {
            assert(definition != AST_NODE_INDEX_NONE);

            wasm_build_function_type(builder, definition);

            definition = wasm_function_find(builder, builder->nodes[definition].next_sibling,
                                            is_foreign);
        }
    }

    for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
        if (builder->nodes[node].node_type == AST_NODE_TYPE_PROCEDURE_TYPE &&
            wasm_signature_canonical(builder, node) == node) {
            wasm_write_signature(builder, node);
        }
    }

    // `allocate` takes a size and gives an address, and `free` takes an address, all 32-bit.
    if (builder->has_heap) {
        static byte const ALLOCATE_TYPE[] = {WASM_TYPE_FUNCTION, 1, WASM_TYPE_I32, 1,
                                             WASM_TYPE_I32};
        static byte const FREE_TYPE[] = {WASM_TYPE_FUNCTION, 1, WASM_TYPE_I32, 0};
        wasm_write_bytes(&builder->writer, ALLOCATE_TYPE, sizeof(ALLOCATE_TYPE));
        wasm_write_bytes(&builder->writer, FREE_TYPE, sizeof(FREE_TYPE));
    }

    // The types of the exported wrappers are the last, see `wasm_wrapper_is_needed`.
    Ast_Node_Index wrapped =
        wasm_function_find(builder, builder->nodes[module].first_child, false);
    for (size_t i = 0; i < definition_count; i += 1) {
        assert(wrapped != AST_NODE_INDEX_NONE);
        if (wasm_wrapper_is_needed(builder, wrapped)) {
            wasm_wrapper_signature_write(builder, wrapped);
        }
        wrapped = wasm_function_find(builder, builder->nodes[wrapped].next_sibling, false);
    }

    wasm_block_end(&builder->writer, section);
}

/**
 * Returns the number of types of pointers to procedures that the type section has after the types
 * of the functions, which are the procedure types whose signature no node before them has, see
 * `wasm_signature_canonical`.
 */
static size_t wasm_signature_count(Wasm_Builder const *builder) {
    wasm_signatures_add(builder, builder->node_count);
    return builder->table->signature_type_count;
}

/**
 * Returns the index of the function of the heap `function`, which comes after the functions of
 * the program, so that no procedure has another index because of it. The module has it when
 * `has_heap` is set.
 */
static size_t wasm_heap_function_index(Wasm_Builder const *builder, Wasm_Heap_Function function) {
    assert(builder->has_heap);
    assert((size_t)function < WASM_HEAP_FUNCTION_COUNT);

    return builder->foreign_count + builder->definition_count + (size_t)function;
}

/**
 * Writes the function type of the constant `definition`: the marker, the parameters and the result.
 */
static void wasm_build_function_type(Wasm_Builder *builder, Ast_Node_Index definition) {
    assert(definition < builder->node_count);

    Ast_Node_Index value = builder->nodes[definition].first_child;
    if (builder->nodes[value].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
        // A constant that is the member of an enum is a function without parameters that returns
        // its number.
        wasm_write_byte(&builder->writer, WASM_TYPE_FUNCTION);
        wasm_write_unsigned(&builder->writer, 0);
        wasm_write_unsigned(&builder->writer, 1);
        wasm_write_byte(&builder->writer, WASM_TYPE_I64);
        return;
    }
    if (constant_definition_is_value(builder->nodes, definition)) {
        // A constant that is a value is a function without parameters that returns the value, as
        // a value of the type that the constant has where nothing else says, see
        // `constant_type_default`, so `LIMIT :: 200` returns an `Int` and a string a `Str`.
        wasm_write_byte(&builder->writer, WASM_TYPE_FUNCTION);
        wasm_write_unsigned(&builder->writer, 0);
        Wasm_Type type = wasm_constant_type(builder->constants[definition].type);
        wasm_write_unsigned(&builder->writer, wasm_type_slot_count(builder, type));
        wasm_write_type(builder, type);
        return;
    }

    wasm_write_signature(builder, wasm_procedure_of(builder, definition));
}

/**
 * Writes a function type: the marker, the parameters and the result of `signature`, which is an
 * `AST_NODE_TYPE_PROCEDURE` or an `AST_NODE_TYPE_PROCEDURE_TYPE`. The types in it must have been
 * checked.
 */
static void wasm_write_signature(Wasm_Builder *builder, Ast_Node_Index signature) {
    wasm_write_signature_from(builder, signature, 0);
}

/**
 * Writes a function type like `wasm_write_signature`, without the parameters before the one at
 * `first`, which is 1 for the type of a wrapper, whose procedure has the context first.
 */
static void wasm_write_signature_from(Wasm_Builder *builder, Ast_Node_Index signature,
                                      size_t first) {
    assert(signature < builder->node_count);

    wasm_write_byte(&builder->writer, WASM_TYPE_FUNCTION);

    // A `Str` is two WebAssembly values, so the count is of values and not of parameters.
    size_t parameter_count = wasm_signature_parameter_count(builder, signature);
    assert(first <= parameter_count);
    size_t slot_count = 0;
    for (size_t i = first; i < parameter_count; i += 1) {
        Ast_Node_Index type = wasm_signature_parameter_type(builder, signature, i);
        slot_count += wasm_type_slot_count(builder, wasm_type_of_node(builder, type));
    }
    wasm_write_unsigned(&builder->writer, slot_count);
    for (size_t i = first; i < parameter_count; i += 1) {
        Ast_Node_Index type = wasm_signature_parameter_type(builder, signature, i);
        wasm_write_type(builder, wasm_type_of_node(builder, type));
    }

    // The values that are returned are the results of the function, one after the other.
    size_t return_count = ast_procedure_return_count(&builder->nodes[signature]);
    wasm_write_unsigned(&builder->writer, wasm_signature_return_slot_count(builder, signature));
    for (size_t i = 0; i < return_count; i += 1) {
        Wasm_Type type = wasm_signature_return_type(builder, signature, i);
        wasm_write_type(builder, type);
        // The room and where the elements are from, which are 32-bit like the other two.
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            wasm_write_byte(&builder->writer, WASM_TYPE_I32);
            wasm_write_byte(&builder->writer, WASM_TYPE_I32);
        }
    }
}

/**
 * Writes the import section, which brings in the foreign procedures as functions. The module name
 * of an import is the name that `import foreign js` gives, which is the property of the object of
 * imports that JavaScript passes when it instantiates the module, and the name of the import is the
 * name of the procedure, which is the property of that object. The type of the import at index `i`
 * is the type at index `i`, see `wasm_build_type_section`.
 */
static void wasm_build_import_section(Wasm_Builder *builder, Ast_Node_Index module) {
    assert(module < builder->node_count);
    assert(builder->foreign_count > 0);

    // The analysis checked that the program has one, above the first foreign procedure.
    Str module_name = STR_EMPTY;
    Ast_Node_Index child = builder->nodes[module].first_child;
    // Every child is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && child != AST_NODE_INDEX_NONE; i += 1) {
        // The foreign procedures of the module are all `js`, see `wasm_check_foreign_targets`.
        if (builder->nodes[child].node_type == AST_NODE_TYPE_FOREIGN_IMPORT &&
            builder->nodes[child].payload.foreign_import.target == AST_FOREIGN_TARGET_JS) {
            module_name = ast_foreign_import_name(&builder->nodes[child]);
            break;
        }
        child = builder->nodes[child].next_sibling;
    }
    assert(module_name.bytes != NULL);

    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_IMPORT);
    wasm_write_unsigned(&builder->writer, builder->foreign_count);

    Ast_Node_Index definition =
        wasm_function_find(builder, builder->nodes[module].first_child, true);
    for (size_t i = 0; i < builder->foreign_count; i += 1) {
        assert(definition != AST_NODE_INDEX_NONE);

        wasm_write_text(&builder->writer, module_name);
        wasm_write_text(&builder->writer,
                        ast_procedure_symbol(builder->nodes, definition));
        wasm_write_byte(&builder->writer, WASM_IMPORT_KIND_FUNCTION);
        // One type for each function, and the imports are the first of them.
        wasm_write_unsigned(&builder->writer, i);

        definition = wasm_function_find(builder, builder->nodes[definition].next_sibling, true);
    }

    wasm_block_end(&builder->writer, section);
}

/**
 * Writes the memory section, which declares the one memory of the module. It is just big enough
 * for the data, and the stack of the arrays when there is one, and at least one page, so that the
 * memory exists with nothing in it as well.
 */
static void wasm_build_memory_section(Wasm_Builder *builder) {
    assert(builder->has_memory);

    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_MEMORY);
    wasm_write_unsigned(&builder->writer, 1);
    wasm_write_byte(&builder->writer, WASM_MEMORY_LIMITS_MIN_ONLY);
    wasm_write_unsigned(&builder->writer, wasm_memory_page_count(builder));
    wasm_block_end(&builder->writer, section);
}

/**
 * Returns the number of pages that the memory has when the module starts: enough for the data, and
 * the stack of the arrays when there is one, and at least one. The heap has no pages then, and
 * grows the memory when it needs to, see `wasm_heap_start_bytes`.
 */
static size_t wasm_memory_page_count(Wasm_Builder const *builder) {
    assert(builder->has_memory);
    assert(builder->data_size_bytes <= INT32_MAX);

    size_t page_count = (builder->data_size_bytes + WASM_MEMORY_PAGE_SIZE_BYTES - 1) /
                        WASM_MEMORY_PAGE_SIZE_BYTES;
    // With a stack the memory ends where the stack starts, which is a whole number of pages.
    if (builder->has_stack) {
        assert(builder->stack_top_bytes % WASM_MEMORY_PAGE_SIZE_BYTES == 0);
        page_count = builder->stack_top_bytes / WASM_MEMORY_PAGE_SIZE_BYTES;
    }
    if (page_count == 0) {
        page_count = 1;
    }
    return page_count;
}

/**
 * Returns the address where the heap starts, which is the end of the memory that the module starts
 * with, so that it is after the data and the stack and nothing else is ever there.
 */
static size_t wasm_heap_start_bytes(Wasm_Builder const *builder) {
    assert(builder->has_heap);

    return wasm_memory_page_count(builder) * WASM_MEMORY_PAGE_SIZE_BYTES;
}

/**
 * Writes the data section, which has one segment: the bytes of all string literals, in the order
 * of their nodes, and after them the information about types that `type_info_of` gives, copied to
 * the start of the memory when the module is instantiated.
 */
static void wasm_build_data_section(Wasm_Builder *builder) {
    assert(builder->has_memory);
    assert(builder->data_size_bytes <= INT32_MAX);

    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_DATA);
    // The segment of the strings and of the information about types, and the one of the context.
    wasm_write_unsigned(&builder->writer, builder->has_data ? 2 : 1);
    if (not builder->has_data) {
        wasm_context_data_write(builder);
        wasm_block_end(&builder->writer, section);
        return;
    }
    wasm_write_byte(&builder->writer, WASM_DATA_SEGMENT_ACTIVE);
    // The address of the segment is a constant expression: a constant, and the end of it.
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_CONST);
    wasm_write_signed(&builder->writer, 0);
    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
    wasm_write_unsigned(&builder->writer, builder->data_size_bytes);

    size_t written_bytes = 0;
    for (size_t i = 0; i < builder->node_count; i += 1) {
        if (builder->nodes[i].node_type == AST_NODE_TYPE_STRING_LITERAL) {
            Str text = builder->nodes[i].payload.string_literal.text;
            wasm_write_bytes(&builder->writer, (byte const *)text.bytes, text.length);
            // The zero that ends the string for C, see `wasm_string_size_bytes`.
            wasm_write_byte(&builder->writer, 0);
            written_bytes += wasm_string_size_bytes(&builder->nodes[i]);
        }
    }

    // The information about types follows the strings, at the next multiple of the size of an
    // element, in the order of the nodes that ask for it, see `wasm_type_info_address`.
    for (size_t i = 0; i < builder->node_count; i += 1) {
        if (builder->nodes[i].node_type == AST_NODE_TYPE_TYPE_INFO_OF &&
            wasm_type_info_region_bytes(builder, (Ast_Node_Index)i) > 0) {
            for (; written_bytes % WASM_ELEMENT_SIZE_BYTES != 0; written_bytes += 1) {
                wasm_write_byte(&builder->writer, 0);
            }
            wasm_type_info_region_write(builder, (Ast_Node_Index)i);
            written_bytes += wasm_type_info_region_bytes(builder, (Ast_Node_Index)i);
        }
    }

    assert(written_bytes == builder->data_size_bytes);
    wasm_context_data_write(builder);
    wasm_block_end(&builder->writer, section);
}

/**
 * Writes the data segment of the context that the exported functions give, whose allocator is a
 * general purpose one. Its slots at `Wasm_Builder.context_address` are `Context.allocator`, the
 * `allocate` and the `deallocate` of that allocator, the count of the pieces that it gave out, and
 * the two of the `Allocator_Piece` that a dynamic array gives back, which starts at
 * `WASM_CONTEXT_PIECE_OFFSET_BYTES`. It is data, and not something that a function writes, so that
 * a call from JavaScript finds the allocator as the call before it left it.
 */
static void wasm_context_data_write(Wasm_Builder *builder) {
    assert(builder->has_memory);
    assert(builder->context_address > 0);
    assert(builder->context_address <= INT32_MAX - WASM_CONTEXT_SIZE_BYTES);

    wasm_write_byte(&builder->writer, WASM_DATA_SEGMENT_ACTIVE);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_CONST);
    wasm_write_signed(&builder->writer, (int64_t)builder->context_address);
    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
    wasm_write_unsigned(&builder->writer, WASM_CONTEXT_SIZE_BYTES);

    uint64_t const slots[] = {
        builder->context_address + WASM_ELEMENT_SIZE_BYTES,
        wasm_allocator_table_index(builder, STR("mu.general_purpose_allocator_allocate")),
        wasm_allocator_table_index(builder, STR("mu.general_purpose_allocator_deallocate")),
        0,
        0,
        0,
    };
    for (size_t i = 0; i < WASM_CONTEXT_SIZE_BYTES / WASM_ELEMENT_SIZE_BYTES; i += 1) {
        for (size_t j = 0; j < WASM_ELEMENT_SIZE_BYTES; j += 1) {
            wasm_write_byte(&builder->writer, (byte)(slots[i] >> (8 * j)));
        }
    }
}

/**
 * Writes the function section, which says which type each function of the module has. The
 * function at index `i` has the type at index `i`, because the type section has one type per
 * function. The imported functions are before the ones of the module, so the type of the first
 * function of the module is the one after theirs.
 */
static void wasm_build_function_section(Wasm_Builder *builder, size_t definition_count) {
    assert(definition_count <= builder->node_count);

    size_t heap_function_count = 0;
    if (builder->has_heap) {
        heap_function_count = WASM_HEAP_FUNCTION_COUNT;
    }
    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_FUNCTION);
    wasm_write_unsigned(&builder->writer,
                        definition_count + heap_function_count + builder->wrapper_count);
    for (size_t i = 0; i < definition_count; i += 1) {
        // The types of the imported functions come first.
        wasm_write_unsigned(&builder->writer, builder->foreign_count + i);
    }
    // The types of the functions of the heap come after the ones of the pointers to procedures,
    // and the types of the wrappers are the last of the type section.
    for (size_t i = 0; i < heap_function_count; i += 1) {
        wasm_write_unsigned(&builder->writer, builder->foreign_count + definition_count +
                                                  wasm_signature_count(builder) + i);
    }
    for (size_t i = 0; i < builder->wrapper_count; i += 1) {
        wasm_write_unsigned(&builder->writer, builder->foreign_count + definition_count +
                                                  wasm_signature_count(builder) +
                                                  heap_function_count + i);
    }
    wasm_block_end(&builder->writer, section);
}

/**
 * Writes the table section, which declares the one table of the module. It has a slot for each
 * function of the module, the imported ones too, and one more at index 0, which is left empty: a
 * pointer to a procedure is the index of the procedure in the table plus one, so that the null
 * pointer `nil`, which is 0, is a slot that has no function, and calling it traps.
 */
static void wasm_build_table_section(Wasm_Builder *builder) {
    assert(builder->has_table);

    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_TABLE);
    wasm_write_unsigned(&builder->writer, 1);
    wasm_write_byte(&builder->writer, WASM_TYPE_FUNCREF);
    wasm_write_byte(&builder->writer, WASM_TABLE_LIMITS_MIN_ONLY);
    wasm_write_unsigned(&builder->writer, 1 + builder->foreign_count + builder->definition_count);
    wasm_block_end(&builder->writer, section);
}

/**
 * Writes the element section, which has one segment: all functions of the module, in the order of
 * their indexes, put in the table from slot 1 on when the module is instantiated, see
 * `wasm_build_table_section`. So the slot of a function is its function index plus one.
 */
static void wasm_build_element_section(Wasm_Builder *builder) {
    assert(builder->has_table);

    size_t function_count = builder->foreign_count + builder->definition_count;
    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_ELEMENT);
    wasm_write_unsigned(&builder->writer, 1);
    wasm_write_byte(&builder->writer, WASM_ELEMENT_SEGMENT_ACTIVE);
    // The index of the first slot is a constant expression: a constant, and the end of it.
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_CONST);
    wasm_write_signed(&builder->writer, 1);
    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
    wasm_write_unsigned(&builder->writer, function_count);
    for (size_t i = 0; i < function_count; i += 1) {
        wasm_write_unsigned(&builder->writer, i);
    }
    wasm_block_end(&builder->writer, section);
}

/**
 * Writes the export section, which makes every function of the program callable from outside it
 * under the name of its definition, which the imported functions are not, and the memory, if there
 * is one, readable under the name `memory`. The functions of the files that the program imports
 * are the ones that come before the module in the nodes, and are not exported: they are the
 * program's own to call, and their names have a dot in them, which a caller cannot write.
 */
static bool wasm_build_export_section(Wasm_Builder *builder, Ast_Node_Index module,
                                      size_t definition_count) {
    assert(module < builder->node_count);
    assert(definition_count <= builder->node_count);

    // Strings are in the memory, and a caller that gets the address of one cannot read it
    // without it.
    size_t memory_export_count = 0;
    if (builder->has_memory) {
        memory_export_count = 1;
    }

    size_t function_export_count = 0;
    size_t wrapper_index = 0;
    Ast_Node_Index counted =
        wasm_function_find(builder, builder->nodes[module].first_child, false);
    for (size_t i = 0; i < definition_count; i += 1) {
        assert(counted != AST_NODE_INDEX_NONE);
        if (counted > module) {
            function_export_count += 1;
        }
        counted = wasm_function_find(builder, builder->nodes[counted].next_sibling, false);
    }

    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_EXPORT);
    wasm_write_unsigned(&builder->writer, function_export_count + memory_export_count);

    Ast_Node_Index definition =
        wasm_function_find(builder, builder->nodes[module].first_child, false);
    for (size_t i = 0; i < definition_count; i += 1) {
        assert(definition != AST_NODE_INDEX_NONE);
        Str name = builder->nodes[definition].payload.constant_definition.name;
        if (definition < module) {
            definition = wasm_function_find(builder, builder->nodes[definition].next_sibling, false);
            continue;
        }

        // The name is taken whether the module has a memory or not, so that adding a string to
        // a program does not make it stop compiling.
        if (str_equals(name, STR("memory"))) {
            return wasm_fail(builder, WASM_BUILD_STATUS_DEFINITION_NAME_RESERVED, name);
        }

        // Export names must be unique, which they are, because the names of constants are, as
        // `semantic_analyze` checked.

        // A procedure is exported through its wrapper, which gives it the context, so that the
        // caller passes the parameters that the source writes and no more.
        size_t function_index = builder->foreign_count + i;
        if (wasm_wrapper_is_needed(builder, definition)) {
            function_index = wasm_wrapper_function_index(builder, wrapper_index);
            wrapper_index += 1;
        }
        wasm_write_text(&builder->writer, name);
        wasm_write_byte(&builder->writer, WASM_EXPORT_KIND_FUNCTION);
        wasm_write_unsigned(&builder->writer, function_index);

        definition = wasm_function_find(builder, builder->nodes[definition].next_sibling, false);
    }

    if (builder->has_memory) {
        wasm_write_text(&builder->writer, STR("memory"));
        wasm_write_byte(&builder->writer, WASM_EXPORT_KIND_MEMORY);
        wasm_write_unsigned(&builder->writer, 0);
    }

    wasm_block_end(&builder->writer, section);
    return true;
}

/**
 * Returns whether the exported function of the constant `definition` is a wrapper. A procedure of
 * the program has the context as its hidden first parameter, which a caller from outside does not
 * have, so what is exported under its name is a function that gives the context of the program,
 * which is in the memory, see `Wasm_Builder.context_address`, and the parameters that it is given,
 * to the procedure. The functions of the files that the program imports are not exported, and a
 * constant that is a value is a function without parameters, which is exported as it is.
 */
static bool wasm_wrapper_is_needed(Wasm_Builder const *builder, Ast_Node_Index definition) {
    assert(definition < builder->node_count);

    if (definition < builder->module) {
        return false;
    }
    Ast_Node_Index value = builder->nodes[definition].first_child;
    return builder->nodes[value].node_type == AST_NODE_TYPE_PROCEDURE &&
           ast_signature_takes_context(builder->nodes, value);
}

/**
 * Returns the index of the function of the wrapper number `wrapper_index`, which is after the
 * functions of the program and those of the heap.
 */
static size_t wasm_wrapper_function_index(Wasm_Builder const *builder, size_t wrapper_index) {
    size_t heap_function_count = 0;
    if (builder->has_heap) {
        heap_function_count = WASM_HEAP_FUNCTION_COUNT;
    }
    return builder->foreign_count + builder->definition_count + heap_function_count +
           wrapper_index;
}

/**
 * Writes the function type of the wrapper of the procedure `definition`: the parameters of the
 * procedure but the first, which is the context, and its results.
 */
static void wasm_wrapper_signature_write(Wasm_Builder *builder, Ast_Node_Index definition) {
    Ast_Node_Index signature = builder->nodes[definition].first_child;
    wasm_write_signature_from(builder, signature, 1);
}

/**
 * Writes the body of the wrapper of the procedure `definition`: it puts the address of the context
 * of the program, then the parameters that the wrapper has, which are the ones of the procedure but
 * the first, and calls the procedure, whose results are its own.
 */
static void wasm_wrapper_body_write(Wasm_Builder *builder, Ast_Node_Index definition,
                                    size_t wrapper_index) {
    (void)wrapper_index;
    Wasm_Writer *writer = &builder->writer;
    Ast_Node_Index signature = builder->nodes[definition].first_child;

    // A `Str` is two values, so the parameters are counted in values.
    size_t slot_count = 0;
    size_t parameter_count = wasm_signature_parameter_count(builder, signature);
    for (size_t i = 1; i < parameter_count; i += 1) {
        Ast_Node_Index type = wasm_signature_parameter_type(builder, signature, i);
        slot_count += wasm_type_slot_count(builder, wasm_type_of_node(builder, type));
    }

    size_t body = wasm_block_begin(writer);
    // No locals.
    wasm_write_unsigned(writer, 0);
    wasm_write_i32_const(writer, (int64_t)builder->context_address);
    for (size_t i = 0; i < slot_count; i += 1) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, i);
    }
    wasm_write_byte(writer, WASM_OPCODE_CALL);
    wasm_write_unsigned(writer, wasm_function_index(builder, definition));
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_block_end(writer, body);
}

/**
 * Writes the code section, which has the body of each function, in the order of the definitions.
 */
static bool wasm_build_code_section(Wasm_Builder *builder, Ast_Node_Index module,
                                    size_t definition_count) {
    assert(module < builder->node_count);
    assert(definition_count <= builder->node_count);

    size_t heap_function_count = 0;
    if (builder->has_heap) {
        heap_function_count = WASM_HEAP_FUNCTION_COUNT;
    }
    size_t section = wasm_section_begin(&builder->writer, WASM_SECTION_ID_CODE);
    wasm_write_unsigned(&builder->writer,
                        definition_count + heap_function_count + builder->wrapper_count);

    Ast_Node_Index definition =
        wasm_function_find(builder, builder->nodes[module].first_child, false);
    for (size_t i = 0; i < definition_count; i += 1) {
        assert(definition != AST_NODE_INDEX_NONE);

        if (not wasm_build_code_section_body(builder, definition)) {
            return false;
        }
        definition = wasm_function_find(builder, builder->nodes[definition].next_sibling, false);
    }
    if (builder->has_heap) {
        wasm_build_heap_functions(builder);
    }

    // The wrappers are the last functions, in the order of the definitions that they wrap.
    size_t wrapper_index = 0;
    definition = wasm_function_find(builder, builder->nodes[module].first_child, false);
    for (size_t i = 0; i < definition_count; i += 1) {
        assert(definition != AST_NODE_INDEX_NONE);
        if (wasm_wrapper_is_needed(builder, definition)) {
            wasm_wrapper_body_write(builder, definition, wrapper_index);
            wrapper_index += 1;
        }
        definition = wasm_function_find(builder, builder->nodes[definition].next_sibling, false);
    }
    assert(wrapper_index == builder->wrapper_count);

    wasm_block_end(&builder->writer, section);
    return true;
}

/**
 * Writes the bodies of the two functions of the heap, which `make` and `destroy` call, see
 * `Wasm_Heap_Function`. The heap is the memory after what the module starts with, and a block of
 * it is a header and the bytes of the elements, see `WASM_HEAP_HEADER_SIZE_BYTES`. A block that is
 * freed goes to the front of a list of free blocks, and `allocate` takes the first free block that
 * is large enough, which it makes zero, so that the elements have the default value of their type.
 * When no free block is large enough, the block is made at the end of the heap, which grows the
 * memory by as many pages as it needs. Memory that has just grown is zero already. A size that does
 * not fit in the 32-bit addresses of the memory, or memory that cannot grow, traps, as running out
 * of the stack does. A block is not split or joined with others, which keeps the code short, at the
 * cost of memory that a program that frees blocks of many sizes wastes.
 */
static void wasm_build_heap_functions(Wasm_Builder *builder) {
    assert(builder->has_heap);

    Wasm_Writer *writer = &builder->writer;
    size_t end_global = wasm_heap_global_index(builder, WASM_HEAP_GLOBAL_END);
    size_t free_global = wasm_heap_global_index(builder, WASM_HEAP_GLOBAL_FREE);

    // `allocate`: the parameter is the size, local 0, and the four locals after it are the size of
    // the block, the block before the one that is looked at, which is 0 for the first, the block
    // that is looked at, and the end of the new block, all 32-bit.
    size_t const size = 0;
    size_t const need = 1;
    size_t const previous = 2;
    size_t const block = 3;
    size_t const end = 4;
    size_t body = wasm_block_begin(writer);
    wasm_write_unsigned(writer, 1);
    wasm_write_unsigned(writer, 4);
    wasm_write_byte(writer, WASM_TYPE_I32);

    // The size of the block is the size rounded up to the alignment, and at least that, so that
    // two blocks never have one address.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, size);
    wasm_write_i32_const(writer, WASM_HEAP_ALIGNMENT_BYTES - 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_i32_const(writer, -WASM_HEAP_ALIGNMENT_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, need);
    // A size so large that the rounding goes past 2^32 is 0 now, which is less than the size.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, size);
    wasm_write_byte(writer, WASM_OPCODE_I32_LT_U);
    wasm_heap_trap_write(writer);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, need);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_write_byte(writer, WASM_OPCODE_IF);
    wasm_write_byte(writer, WASM_BLOCK_TYPE_EMPTY);
    wasm_write_i32_const(writer, WASM_HEAP_ALIGNMENT_BYTES);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, need);
    wasm_write_byte(writer, WASM_OPCODE_END);

    // The free blocks are looked through from the first, in a block that the loop leaves when the
    // list ends: `previous` is 0 and `block` is the first.
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, previous);
    wasm_write_byte(writer, WASM_OPCODE_GLOBAL_GET);
    wasm_write_unsigned(writer, free_global);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, block);
    wasm_write_byte(writer, WASM_OPCODE_BLOCK);
    wasm_write_byte(writer, WASM_BLOCK_TYPE_EMPTY);
    wasm_write_byte(writer, WASM_OPCODE_LOOP);
    wasm_write_byte(writer, WASM_BLOCK_TYPE_EMPTY);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);
    // A block whose size is at least the size that is needed is taken out of the list: the one
    // before it, or the global of the first, gets the one after it.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, need);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_write_byte(writer, WASM_OPCODE_IF);
    wasm_write_byte(writer, WASM_BLOCK_TYPE_EMPTY);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, previous);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_write_byte(writer, WASM_OPCODE_IF);
    wasm_write_byte(writer, WASM_BLOCK_TYPE_EMPTY);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, WASM_HEAP_HEADER_NEXT_OFFSET_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_GLOBAL_SET);
    wasm_write_unsigned(writer, free_global);
    wasm_write_byte(writer, WASM_OPCODE_ELSE);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, previous);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, WASM_HEAP_HEADER_NEXT_OFFSET_BYTES);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE,
                                  WASM_HEAP_HEADER_NEXT_OFFSET_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_END);
    // Its bytes are made zero, all of them, and its address is the result.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_i32_const(writer, WASM_HEAP_HEADER_SIZE_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, 0);
    wasm_write_byte(writer, WASM_OPCODE_PREFIX_MISC);
    wasm_write_unsigned(writer, WASM_OPCODE_MISC_MEMORY_FILL);
    wasm_write_byte(writer, 0x00);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_i32_const(writer, WASM_HEAP_HEADER_SIZE_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_byte(writer, WASM_OPCODE_RETURN);
    wasm_write_byte(writer, WASM_OPCODE_END);
    // Otherwise the next block is looked at.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, previous);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, WASM_HEAP_HEADER_NEXT_OFFSET_BYTES);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, block);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);

    // A new block at the end of the heap, whose end must not pass 2^32.
    wasm_write_byte(writer, WASM_OPCODE_GLOBAL_GET);
    wasm_write_unsigned(writer, end_global);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, block);
    wasm_write_i32_const(writer, WASM_HEAP_HEADER_SIZE_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, need);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, end);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_byte(writer, WASM_OPCODE_I32_LT_U);
    wasm_heap_trap_write(writer);
    // The memory grows by the pages that the end is past it, which is `(end - 1) / page + 1` pages
    // in all, less the pages that it has: `previous` holds that number for a while.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
    wasm_write_i32_const(writer, WASM_MEMORY_PAGE_SHIFT);
    wasm_write_byte(writer, WASM_OPCODE_I32_SHR_U);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_byte(writer, WASM_OPCODE_MEMORY_SIZE);
    wasm_write_byte(writer, 0x00);
    wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, previous);
    wasm_write_i32_const(writer, 0);
    wasm_write_byte(writer, WASM_OPCODE_I32_GT_S);
    wasm_write_byte(writer, WASM_OPCODE_IF);
    wasm_write_byte(writer, WASM_BLOCK_TYPE_EMPTY);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, previous);
    wasm_write_byte(writer, WASM_OPCODE_MEMORY_GROW);
    wasm_write_byte(writer, 0x00);
    wasm_write_i32_const(writer, -1);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQ);
    wasm_heap_trap_write(writer);
    wasm_write_byte(writer, WASM_OPCODE_END);
    // The header gets the size, and the heap ends after the block.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, need);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_GLOBAL_SET);
    wasm_write_unsigned(writer, end_global);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, block);
    wasm_write_i32_const(writer, WASM_HEAP_HEADER_SIZE_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_block_end(writer, body);

    // `free`: the parameter is the address, local 0. The address 0 is no block, so nothing is done
    // for it. Any other block goes to the front of the list of free blocks.
    size_t const address = 0;
    body = wasm_block_begin(writer);
    wasm_write_unsigned(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_write_byte(writer, WASM_OPCODE_IF);
    wasm_write_byte(writer, WASM_BLOCK_TYPE_EMPTY);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_write_i32_const(writer, WASM_HEAP_HEADER_SIZE_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
    wasm_write_byte(writer, WASM_OPCODE_GLOBAL_GET);
    wasm_write_unsigned(writer, free_global);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE,
                                  WASM_HEAP_HEADER_NEXT_OFFSET_BYTES);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_write_i32_const(writer, WASM_HEAP_HEADER_SIZE_BYTES);
    wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
    wasm_write_byte(writer, WASM_OPCODE_GLOBAL_SET);
    wasm_write_unsigned(writer, free_global);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_block_end(writer, body);
}

/**
 * Writes `if`, `unreachable` and `end`, which stop the function of the heap when the value on the
 * stack is true. The functions of the heap are not procedures of the program, so they do not use
 * `wasm_structured_trap`, which counts the blocks of a procedure.
 */
static void wasm_heap_trap_write(Wasm_Writer *writer) {
    wasm_write_byte(writer, WASM_OPCODE_IF);
    wasm_write_byte(writer, WASM_BLOCK_TYPE_EMPTY);
    wasm_write_byte(writer, WASM_OPCODE_UNREACHABLE);
    wasm_write_byte(writer, WASM_OPCODE_END);
}

/**
 * Writes one entry of the code section: the size of the body, then the body.
 */
static bool wasm_build_code_section_body(Wasm_Builder *builder, Ast_Node_Index definition) {
    assert(definition < builder->node_count);
    assert(builder->nodes[definition].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION);

    size_t body = wasm_block_begin(&builder->writer);

    Ast_Node_Index value = builder->nodes[definition].first_child;
    if (constant_definition_is_value(builder->nodes, definition)) {
        // A constant that is a value has no locals. The value is the result, and is left on the
        // stack for the `end` to return.
        wasm_write_unsigned(&builder->writer, 0);
        Constant_Value constant = builder->constants[definition];
        assert(constant.status == CONSTANT_STATUS_OK);
        wasm_constant_write(builder, constant, wasm_constant_type(constant.type));
    } else if (builder->nodes[value].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
        // The same for the number of the member of an enum, which was checked.
        wasm_write_unsigned(&builder->writer, 0);
        Ast_Node_Index enum_node = wasm_enum_of_access(builder, value);
        assert(enum_node != AST_NODE_INDEX_NONE);
        if (not wasm_enum_member_write(builder, enum_node,
                                   builder->nodes[value].payload.field_access.name)) {
            return false;
        }
    } else {
        // The parameters are the first locals of the function already, and the variables come
        // after them.
        if (not wasm_variables_check(builder, definition, value)) {
            return false;
        }
        wasm_variables_write_locals(builder, value);
        wasm_frame_enter(builder, value);
        if (not wasm_build_code_section_body_procedure(builder, definition)) {
            return false;
        }
    }

    // After a `return` the code is unreachable, and WebAssembly accepts anything there, so the
    // body ends with the `end` instruction even though no value is left on the stack. When the
    // last statement is not a `return`, for example an if statement that returns in every branch,
    // WebAssembly does not know that the end cannot be reached, so it is marked as unreachable.
    if (builder->nodes[value].node_type == AST_NODE_TYPE_PROCEDURE) {
        Ast_Node const *procedure_node = &builder->nodes[value];
        bool has_result = ast_procedure_return_count(procedure_node) > 0;
        Ast_Node_Type last_type = builder->nodes[procedure_node->last_child].node_type;
        // A `return` gives the frame back before it returns, so only the end of the body, which
        // is reached when the last statement is something else, has to do it.
        if (last_type != AST_NODE_TYPE_RETURN_STATEMENT) {
            wasm_frame_leave(builder, value);
        }
        if (has_result && last_type != AST_NODE_TYPE_RETURN_STATEMENT) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_UNREACHABLE);
        }
    }
    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
    wasm_block_end(&builder->writer, body);
    return true;
}

/**
 * Writes the instructions that push the string of `literal`: its address and then its length, or
 * only its address when `is_c_str` is set, because a `C_Str` has no length: the zero after the
 * bytes ends it. The address is where the string is in the data section, see
 * `wasm_string_address`.
 */
static void wasm_build_code_section_body_string(Wasm_Builder *builder, Ast_Node_Index literal,
                                                bool is_c_str) {
    assert(literal < builder->node_count);
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_STRING_LITERAL);
    assert(builder->has_memory);

    size_t address = wasm_string_address(builder, literal);
    size_t length_bytes = builder->nodes[literal].payload.string_literal.text.length;
    assert(address + length_bytes <= builder->data_size_bytes);

    // Both are below 2 GiB, because `wasm_data_measure` checked the total.
    wasm_write_i32_const(&builder->writer, (int64_t)address);
    if (not is_c_str) {
        wasm_write_i32_const(&builder->writer, (int64_t)length_bytes);
    }
}

/**
 * Writes the structured instruction `opcode`, which is a `block`, a `loop` or an `if`, with the
 * block type that takes and leaves no values.
 */
static void wasm_structured_begin(Wasm_Builder *builder, byte opcode) {
    wasm_write_byte(&builder->writer, opcode);
    wasm_write_byte(&builder->writer, WASM_BLOCK_TYPE_EMPTY);
}

/**
 * Opens the list of the children of `node` as the innermost one in `frames`, which has
 * `*frame_count` open lists. `statement` is the statement whose block `node` is, or
 * `AST_NODE_INDEX_NONE`, see `Wasm_Statement_Frame`.
 */
static void wasm_frame_push(Wasm_Builder const *builder, Wasm_Statement_Frame *frames,
                            size_t *frame_count, Ast_Node_Index node, Ast_Node_Index statement) {
    assert(node < builder->node_count);
    assert(*frame_count < WASM_STATEMENT_DEPTH_MAX);

    frames[*frame_count] = (Wasm_Statement_Frame){
        .node = node,
        .next = builder->nodes[node].first_child,
        .if_count = 0,
        .statement = statement,
        .defer_bound = AST_NODE_INDEX_NONE,
        .exit_level = 0,
    };
    *frame_count += 1;
}

/**
 * Opens the frame of the `return`, `break` or `continue` statement `jump`, which is in the list of
 * the innermost of `frames`, so that the deferred statements of the blocks that it leaves are
 * written before it, see `wasm_build_code_section_body_exit`. The jump has no children to write,
 * and the label of a `break` is not one.
 */
static void wasm_frame_push_exit(Wasm_Builder const *builder, Wasm_Statement_Frame *frames,
                                 size_t *frame_count, Ast_Node_Index jump) {
    // The builder is only read by the assertion, which a release build leaves out.
    (void)builder;
    assert(*frame_count > 0);
    assert(*frame_count < WASM_STATEMENT_DEPTH_MAX);
    assert(wasm_node_type_is_exit(builder->nodes[jump].node_type));

    frames[*frame_count] = (Wasm_Statement_Frame){
        .node = jump,
        .next = AST_NODE_INDEX_NONE,
        .if_count = 0,
        .statement = AST_NODE_INDEX_NONE,
        .defer_bound = jump,
        .exit_level = *frame_count - 1,
    };
    *frame_count += 1;
}

/**
 * Returns whether nodes of `node_type` are statements that leave blocks: `return`, `break` and
 * `continue`.
 */
static bool wasm_node_type_is_exit(Ast_Node_Type node_type) {
    return node_type == AST_NODE_TYPE_RETURN_STATEMENT ||
           node_type == AST_NODE_TYPE_BREAK_STATEMENT ||
           node_type == AST_NODE_TYPE_CONTINUE_STATEMENT;
}

/**
 * Returns the last defer statement among the children of `list`, a procedure, a block or another
 * node whose children are statements, that comes before the index `bound`, or `AST_NODE_INDEX_NONE`
 * when there is none. The children are in the order of the source, so going on with the result as
 * the bound finds the defer statements from the last one to the first, which is the order that
 * their statements run in.
 */
static Ast_Node_Index wasm_defer_last_before(Wasm_Builder const *builder, Ast_Node_Index list,
                                             Ast_Node_Index bound) {
    assert(list < builder->node_count);

    Ast_Node_Index found = AST_NODE_INDEX_NONE;
    Ast_Node_Index child = builder->nodes[list].first_child;
    // Every child is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && child != AST_NODE_INDEX_NONE && child < bound;
         i += 1) {
        if (builder->nodes[child].node_type == AST_NODE_TYPE_DEFER_STATEMENT) {
            found = child;
        }
        child = builder->nodes[child].next_sibling;
    }

    assert(found == AST_NODE_INDEX_NONE || found < bound);
    return found;
}

/**
 * Returns the number of defer statements in `procedure`, also the ones in its blocks.
 */
static size_t wasm_defer_count(Wasm_Builder const *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);
    assert(builder->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    size_t count = 0;
    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    for (Ast_Node_Index node = procedure + 1; node < end; node += 1) {
        if (builder->nodes[node].node_type == AST_NODE_TYPE_DEFER_STATEMENT) {
            count += 1;
        }
    }

    assert(count < end - procedure);
    return count;
}

/**
 * Writes the next part of the jump whose frame is the innermost of `frames`, which is a `return`,
 * a `break` or a `continue`: each step opens the frame of the next deferred statement to write, or
 * goes on to the next list, or writes the jump itself and closes the frame. The deferred statements
 * of each list that the jump leaves are written, from the list that it is in, the last one first,
 * out to the list of the procedure for a `return`, or to the block of the statement that a `break`
 * leaves or a `continue` goes on with, which is left too: a `continue` starts the next pass of the
 * block. The block of a labeled if statement is inside the frame of the statement, which has no
 * defer statements of its own. A `break` or a `continue` inside a deferred statement stays inside
 * it, which the analysis checked, so it never reaches the frame of the deferred statement or the
 * frames below it.
 */
static void wasm_build_code_section_body_exit(Wasm_Builder *builder, Ast_Node_Index procedure,
                                              Wasm_Statement_Frame *frames, size_t *frame_count) {
    assert(*frame_count > 1);
    assert(builder->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    Wasm_Statement_Frame *jump_frame = &frames[*frame_count - 1];
    Ast_Node_Index jump = jump_frame->node;
    assert(wasm_node_type_is_exit(builder->nodes[jump].node_type));
    assert(jump_frame->exit_level < *frame_count - 1);

    Wasm_Statement_Frame const *level = &frames[jump_frame->exit_level];
    Ast_Node_Index deferred =
        wasm_defer_last_before(builder, level->node, jump_frame->defer_bound);
    if (deferred != AST_NODE_INDEX_NONE) {
        jump_frame->defer_bound = deferred;
        wasm_frame_push(builder, frames, frame_count, deferred, AST_NODE_INDEX_NONE);
        return;
    }

    bool is_return = builder->nodes[jump].node_type == AST_NODE_TYPE_RETURN_STATEMENT;
    bool is_last_level = jump_frame->exit_level == 0;
    if (not is_return) {
        is_last_level = level->statement == builder->bindings[jump].target;
    }
    if (not is_last_level) {
        assert(jump_frame->exit_level > 0);
        jump_frame->exit_level -= 1;
        jump_frame->defer_bound = jump;
        return;
    }

    *frame_count -= 1;
    if (is_return) {
        wasm_build_code_section_body_return_end(builder, procedure);
    } else {
        wasm_build_code_section_body_jump(builder, frames, *frame_count, jump);
    }
}

/**
 * Returns whether the last child of `list`, a node whose children are statements, is a `return`,
 * a `break` or a `continue`, after which the end of the list is never reached.
 */
static bool wasm_list_ends_with_exit(Wasm_Builder const *builder, Ast_Node_Index list) {
    assert(list < builder->node_count);

    Ast_Node_Index last = builder->nodes[list].last_child;
    if (last == AST_NODE_INDEX_NONE) {
        return false;
    }
    return wasm_node_type_is_exit(builder->nodes[last].node_type);
}

/**
 * Writes the statements of a procedure. A variable definition becomes its value stored in the
 * locals of the variable, an assignment becomes the new value of the variable stored in the same
 * way, and a `return` becomes the value followed by the `return` instruction.
 *
 * A for statement becomes a `block` that holds a `loop` that holds a `block`, see
 * `wasm_build_code_section_body_for`, and so does a loop statement, without the test. `break` and
 * `continue` are a `br`, see `wasm_build_code_section_body_jump`.
 *
 * An if statement becomes the structured instructions of WebAssembly: the condition, `if`, the
 * statements of its block, and `else` followed by what the next branch is, up to `end`. An
 * `else if` is an `else` that holds another `if`, so the statement ends with as many `end`
 * instructions as it has `if` instructions. The tree is walked with an array of the lists of
 * statements that are open, the way expressions are, instead of calling itself. A match statement
 * becomes such a chain too, after its subject is stored, see `wasm_build_code_section_body_match`:
 * its frame counts the `if` instructions of its cases.
 *
 * A defer statement writes nothing where it is. Its statement is written where its block is left
 * instead, which is known when the code is written, so nothing about it is left for the program
 * to do when it runs: before the end of the block, and before each `return`, `break` and `continue`
 * below it that leaves the block, after the value of a `return`. The statement is written as many
 * times as there are such places, because each place needs its own code, as with the end of a loop
 * that a `continue` leads to. Code after a jump at the end of a block is never reached, so the
 * end of such a block has no deferred statements.
 */
static bool wasm_build_code_section_body_procedure(Wasm_Builder *builder,
                                                   Ast_Node_Index definition) {
    assert(definition < builder->node_count);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    size_t defer_count = wasm_defer_count(builder, procedure);

    // JavaScript can call the procedure with any number for an integer of 8 or 16 bits, which is
    // cut down to the type before it is used.
    size_t parameter_count = wasm_parameter_count(builder, procedure);
    Ast_Node_Index parameter = builder->nodes[procedure].first_child;
    for (size_t i = 0; i < parameter_count; i += 1) {
        Wasm_Type type = wasm_type_of_node(builder, builder->nodes[parameter].first_child);
        if (type.narrow_bytes != 0 && type.kind != WASM_VALUE_TYPE_POINTER) {
            size_t local = wasm_parameter_local_index(builder, procedure, i);
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, local);
            wasm_wrap_write(builder, procedure, type, false);
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, local);
        }
        parameter = builder->nodes[parameter].next_sibling;
    }

    Wasm_Statement_Frame frames[WASM_STATEMENT_DEPTH_MAX];
    size_t frame_count = 0;
    wasm_frame_push(builder, frames, &frame_count, procedure, AST_NODE_INDEX_NONE);

    // Without deferred statements, every step takes a child of a list or closes a list, and each
    // node is a child once and each list is closed once, so twice the number of nodes steps are
    // enough. A jump takes a step for each list that it leaves on top of that, which is less than
    // `WASM_STATEMENT_DEPTH_MAX`. Each end of a list and each jump writes each deferred statement
    // at most once, and a deferred statement has no `defer` in it, so writing one takes no more
    // steps than the procedure does without deferred statements. The counts are 64 bits, because
    // the product can be beyond 32 bits, although nothing that big is ever written.
    uint64_t node_count = (uint64_t)(ast_procedure_end(builder->nodes, builder->node_count,
                                                       procedure) - procedure);
    uint64_t pass_step_max = node_count * (WASM_STATEMENT_DEPTH_MAX + 2) + 2;
    uint64_t step_max = pass_step_max * (1 + 2 * node_count * (uint64_t)defer_count);
    for (uint64_t step = 0; step < step_max && frame_count > 0; step += 1) {
        Wasm_Statement_Frame *frame = &frames[frame_count - 1];
        Ast_Node const *frame_node = &builder->nodes[frame->node];

        if (wasm_node_type_is_exit(frame_node->node_type)) {
            wasm_build_code_section_body_exit(builder, procedure, frames, &frame_count);
            continue;
        }

        if (frame->next == AST_NODE_INDEX_NONE) {
            // The deferred statements of the list come before its end, the last one first, unless
            // the list ends with a jump, which wrote them before itself.
            if (defer_count > 0 && not wasm_list_ends_with_exit(builder, frame->node)) {
                Ast_Node_Index deferred =
                    wasm_defer_last_before(builder, frame->node, frame->defer_bound);
                if (deferred != AST_NODE_INDEX_NONE) {
                    frame->defer_bound = deferred;
                    wasm_frame_push(builder, frames, &frame_count, deferred, AST_NODE_INDEX_NONE);
                    continue;
                }
            }
            for (size_t i = 0; i < frame->if_count; i += 1) {
                wasm_write_byte(&builder->writer, WASM_OPCODE_END);
            }
            if (frame->statement != AST_NODE_INDEX_NONE &&
                (builder->nodes[frame->statement].node_type == AST_NODE_TYPE_SCOPE_STATEMENT ||
                 builder->nodes[frame->statement].node_type == AST_NODE_TYPE_IF_STATEMENT)) {
                // The `block` of a scope, or the one around a labeled if statement.
                wasm_write_byte(&builder->writer, WASM_OPCODE_END);
            } else if (frame->statement != AST_NODE_INDEX_NONE) {
                wasm_build_code_section_body_for_end(builder, definition, frame->statement);
            }
            frame_count -= 1;
            continue;
        }

        Ast_Node_Index child = frame->next;
        Ast_Node const *child_node = &builder->nodes[child];
        frame->next = child_node->next_sibling;

        // A label on an if, for or loop statement is a node around it that writes nothing.
        bool is_labeled = child_node->node_type == AST_NODE_TYPE_LABELED_STATEMENT;
        if (is_labeled) {
            child = child_node->first_child;
            child_node = &builder->nodes[child];
        }

        if (frame_node->node_type == AST_NODE_TYPE_MATCH_STATEMENT) {
            if (not wasm_build_code_section_body_match_case(builder, procedure, frames,
                                                            &frame_count, child, definition)) {
                return false;
            }
        } else if (frame_node->node_type == AST_NODE_TYPE_IF_STATEMENT) {
            bool is_first = child == frame_node->first_child;
            if (child_node->node_type != AST_NODE_TYPE_BLOCK) {
                // A condition after the first is an `else if`, which is inside the `else` of the
                // branch before it.
                if (not is_first) {
                    wasm_write_byte(&builder->writer, WASM_OPCODE_ELSE);
                }
                if (not wasm_build_code_section_body_expression(builder, definition, child,
                                                            false)) {
                    return false;
                }
                // There is no conversion to a `Bool`, so an `Int` or a `Str` is not a condition.
                if (wasm_expression_type(builder, child).kind != WASM_VALUE_TYPE_BOOL) {
                    Str subject = wasm_expression_subject(builder, definition, child);
                    return wasm_fail(builder, WASM_BUILD_STATUS_CONDITION_TYPE_INVALID, subject);
                }
                wasm_structured_begin(builder, WASM_OPCODE_IF);
                frame->if_count += 1;
            } else {
                assert(child_node->node_type == AST_NODE_TYPE_BLOCK);
                // A block that is last, and is not the block of a condition, is the `else`.
                if (child == frame_node->last_child && frame_node->payload.if_statement.has_else) {
                    wasm_write_byte(&builder->writer, WASM_OPCODE_ELSE);
                }
                wasm_frame_push(builder, frames, &frame_count, child, AST_NODE_INDEX_NONE);
            }
        } else if (child_node->node_type == AST_NODE_TYPE_RETURN_STATEMENT) {
            // The value is computed before the deferred statements run, so they cannot change it.
            if (not wasm_build_code_section_body_return(builder, definition, child)) {
                return false;
            }
            if (defer_count > 0) {
                wasm_frame_push_exit(builder, frames, &frame_count, child);
            } else {
                wasm_build_code_section_body_return_end(builder, procedure);
            }
        } else if (child_node->node_type == AST_NODE_TYPE_DEFER_STATEMENT) {
            // Written where its block is left, see above.
        } else if (child_node->node_type == AST_NODE_TYPE_CALL_STATEMENT) {
            if (not wasm_build_code_section_body_call_statement(builder, definition, child)) {
                return false;
            }
        } else if (child_node->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION) {
            if (not wasm_build_code_section_body_variable(builder, definition, child)) {
                return false;
            }
        } else if (ast_node_type_is_assignment(child_node->node_type)) {
            if (not wasm_build_code_section_body_assignment(builder, definition, child)) {
                return false;
            }
        } else if (child_node->node_type == AST_NODE_TYPE_IF_STATEMENT) {
            // A labeled if statement is inside a `block`, which a `break` with the label leaves.
            if (is_labeled) {
                wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
            }
            Ast_Node_Index label_owner = AST_NODE_INDEX_NONE;
            if (is_labeled) {
                label_owner = child;
            }
            wasm_frame_push(builder, frames, &frame_count, child, label_owner);
        } else if (child_node->node_type == AST_NODE_TYPE_MATCH_STATEMENT) {
            // The frame of the match goes through its cases, which come after the subject.
            if (not wasm_build_code_section_body_match(builder, definition, child)) {
                return false;
            }
            wasm_frame_push(builder, frames, &frame_count, child, AST_NODE_INDEX_NONE);
            frames[frame_count - 1].next =
                builder->nodes[ast_match_subject(builder->nodes, child)].next_sibling;
        } else if (child_node->node_type == AST_NODE_TYPE_BREAK_STATEMENT ||
                   child_node->node_type == AST_NODE_TYPE_CONTINUE_STATEMENT) {
            if (defer_count > 0) {
                wasm_frame_push_exit(builder, frames, &frame_count, child);
            } else {
                wasm_build_code_section_body_jump(builder, frames, frame_count, child);
            }
        } else if (child_node->node_type == AST_NODE_TYPE_SCOPE_STATEMENT) {
            // A scope is a `block` that `break` leaves with a `br`.
            wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
            Ast_Node_Index block = child_node->last_child;
            wasm_frame_push(builder, frames, &frame_count, block, child);
        } else if (child_node->node_type == AST_NODE_TYPE_LOOP_STATEMENT) {
            // The same three structured instructions as a for statement has, with the test of its
            // condition, if it has one.
            wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
            wasm_structured_begin(builder, WASM_OPCODE_LOOP);
            Ast_Node_Index block = child_node->last_child;
            if (child_node->first_child != block) {
                // A condition is tested at the start of each pass, and the loop is left when it is
                // false, which is the `br_if` out of the `block` that is outside the `loop`.
                Ast_Node_Index condition = child_node->first_child;
                if (not wasm_build_code_section_body_expression(builder, definition, condition,
                                                                false)) {
                    return false;
                }
                if (wasm_expression_type(builder, condition).kind != WASM_VALUE_TYPE_BOOL) {
                    Str subject = wasm_expression_subject(builder, definition, condition);
                    return wasm_fail(builder, WASM_BUILD_STATUS_CONDITION_TYPE_INVALID, subject);
                }
                wasm_write_byte(&builder->writer, WASM_OPCODE_I32_EQZ);
                wasm_write_byte(&builder->writer, WASM_OPCODE_BR_IF);
                wasm_write_unsigned(&builder->writer, 1);
            }
            wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
            wasm_frame_push(builder, frames, &frame_count, block, child);
        } else if (child_node->node_type == AST_NODE_TYPE_FOR_STATEMENT) {
            if (not wasm_build_code_section_body_for(builder, definition, child)) {
                return false;
            }
            Ast_Node_Index block = child_node->last_child;
            wasm_frame_push(builder, frames, &frame_count, block, child);
        } else {
            // Parameters come first and are not code.
            assert(child_node->node_type == AST_NODE_TYPE_PARAMETER);
        }
    }

    assert(frame_count == 0);
    return true;
}

/**
 * Writes the start of the for statement `statement`: the first number of the range is stored in the
 * local of the iterator and the end in the local after it, so that the end is read once and the
 * block cannot change it. Then come a `block` that a finished loop leaves, a `loop` that is
 * repeated, and the test that leaves the block when the iterator is past the end, which is when it
 * is not below the end of an exclusive range or above the end of an inclusive one. The statements
 * of the block follow, in a `block` of their own, and then `wasm_build_code_section_body_for_end`.
 * Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_for(Wasm_Builder *builder, Ast_Node_Index definition,
                                             Ast_Node_Index statement) {
    assert(statement < builder->node_count);
    assert(builder->nodes[statement].node_type == AST_NODE_TYPE_FOR_STATEMENT);

    // The other kind of for statement goes through the elements of an array.
    if (wasm_for_is_each(builder, statement)) {
        return wasm_build_code_section_body_for_each(builder, definition, statement);
    }

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index range = builder->nodes[statement].first_child;
    assert(builder->nodes[range].node_type == AST_NODE_TYPE_RANGE);
    Ast_Node_Index first = builder->nodes[range].first_child;
    Ast_Node_Index end = builder->nodes[range].last_child;

    size_t local_index = wasm_variable_local_index(builder, procedure, statement);

    // Both ends are `Int`, there is no conversion to one.
    Ast_Node_Index ends[2] = {first, end};
    for (size_t i = 0; i < 2; i += 1) {
        if (not wasm_build_code_section_body_expression(builder, definition, ends[i], false)) {
            return false;
        }
        if (wasm_expression_type(builder, ends[i]).kind != WASM_VALUE_TYPE_INT) {
            Str subject = wasm_expression_subject(builder, definition, ends[i]);
            return wasm_fail(builder, WASM_BUILD_STATUS_RANGE_TYPE_INVALID, subject);
        }
        wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_SET);
        wasm_write_unsigned(&builder->writer, local_index + i);
    }

    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);

    wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_GET);
    wasm_write_unsigned(&builder->writer, local_index);
    wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_GET);
    wasm_write_unsigned(&builder->writer, local_index + 1);
    if (builder->nodes[range].payload.range.is_inclusive) {
        wasm_write_byte(&builder->writer, WASM_OPCODE_I64_GT_S);
    } else {
        wasm_write_byte(&builder->writer, WASM_OPCODE_I64_GE_S);
    }
    // Label 0 is the loop, and label 1 is the block around it, which is left.
    wasm_write_byte(&builder->writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(&builder->writer, 1);

    // The statements of the block are in a `block` of their own, which `continue` leaves.
    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);

    return true;
}

/**
 * Writes the end of the for statement or loop statement `statement`, after the statements of its
 * block. A loop statement starts over. For a for statement the iterator goes to the next number and
 * the loop starts over. An inclusive range leaves the loop before the step when the iterator is at
 * the end, so that the step cannot overflow when the end is the largest `Int`.
 */
static void wasm_build_code_section_body_for_end(Wasm_Builder *builder, Ast_Node_Index definition,
                                                 Ast_Node_Index statement) {
    assert(statement < builder->node_count);
    assert(builder->nodes[statement].node_type == AST_NODE_TYPE_FOR_STATEMENT ||
           builder->nodes[statement].node_type == AST_NODE_TYPE_LOOP_STATEMENT);

    // The `block` that `continue` leaves.
    wasm_write_byte(&builder->writer, WASM_OPCODE_END);

    // A for statement over the elements of an array has stepped before its block, see
    // `wasm_build_code_section_body_for_each`, so like a loop statement it has nothing to step.
    if (builder->nodes[statement].node_type == AST_NODE_TYPE_LOOP_STATEMENT ||
        wasm_for_is_each(builder, statement)) {
        // Nothing to step: the block starts over, and only a `break` or a `return` ends it.
        wasm_write_byte(&builder->writer, WASM_OPCODE_BR);
        wasm_write_unsigned(&builder->writer, 0);
        wasm_write_byte(&builder->writer, WASM_OPCODE_END);
        wasm_write_byte(&builder->writer, WASM_OPCODE_END);
        return;
    }

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index range = builder->nodes[statement].first_child;
    size_t local_index = wasm_variable_local_index(builder, procedure, statement);

    if (builder->nodes[range].payload.range.is_inclusive) {
        wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_GET);
        wasm_write_unsigned(&builder->writer, local_index);
        wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_GET);
        wasm_write_unsigned(&builder->writer, local_index + 1);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I64_EQ);
        wasm_write_byte(&builder->writer, WASM_OPCODE_BR_IF);
        wasm_write_unsigned(&builder->writer, 1);
    }

    wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_GET);
    wasm_write_unsigned(&builder->writer, local_index);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(&builder->writer, 1);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_ADD);
    wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_SET);
    wasm_write_unsigned(&builder->writer, local_index);
    wasm_write_byte(&builder->writer, WASM_OPCODE_BR);
    wasm_write_unsigned(&builder->writer, 0);

    // The `loop` and then the `block`.
    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
}

/**
 * Returns the type of the subject of `match`, an `AST_NODE_TYPE_MATCH_STATEMENT`, which is the
 * type of its locals, see `wasm_variable_slot_count`.
 */
static Wasm_Type wasm_match_subject_type(Wasm_Builder const *builder, Ast_Node_Index match) {
    assert(builder->nodes[match].node_type == AST_NODE_TYPE_MATCH_STATEMENT);

    return wasm_expression_type(builder, ast_match_subject(builder->nodes, match));
}

/**
 * Returns whether the constant `pattern`, a pattern of a case or an end of its range, can be
 * matched with a subject of the type `subject`: it is a constant that `subject` accepts, or a rune
 * in the ASCII range when the subject is a `Byte`, which is the byte that is its UTF-8 encoding, as
 * when a `Byte` is compared with `==`.
 */
static bool wasm_match_constant_is_accepted(Wasm_Builder const *builder, Wasm_Type subject,
                                            Ast_Node_Index pattern) {
    if (subject.kind == WASM_VALUE_TYPE_BYTE && wasm_is_typed_ascii_rune(builder, pattern)) {
        return true;
    }
    return wasm_constant_is_accepted(subject, builder->constants[pattern]);
}

/**
 * Returns what `pattern`, the pattern of a case of a match statement whose subject is of the type
 * `subject`, matches, see `Wasm_Match_Pattern`. A pattern is known when the program is compiled:
 * for an enum it is a member of the enum of the subject, written `.RED` or `Color.RED`, and for an
 * integer, a `Rune` or a `Str` it is a constant of that type, or for an integer and a `Rune` a
 * range of constants, which must have a number in it. The status says what is wrong otherwise.
 */
static Wasm_Match_Pattern wasm_match_pattern(Wasm_Builder const *builder, Wasm_Type subject,
                                             Ast_Node_Index pattern) {
    assert(pattern < builder->node_count);
    assert(subject.kind == WASM_VALUE_TYPE_BYTE || subject.kind == WASM_VALUE_TYPE_ENUM ||
           subject.kind == WASM_VALUE_TYPE_I32 || subject.kind == WASM_VALUE_TYPE_I64 ||
           subject.kind == WASM_VALUE_TYPE_INT || subject.kind == WASM_VALUE_TYPE_RUNE ||
           subject.kind == WASM_VALUE_TYPE_STR || subject.kind == WASM_VALUE_TYPE_U32 ||
           subject.kind == WASM_VALUE_TYPE_U64);

    Wasm_Match_Pattern result = {
        .low = 0,
        .high = 0,
        .string = AST_NODE_INDEX_NONE,
        .variable = AST_NODE_INDEX_NONE,
        .status = WASM_BUILD_STATUS_OK,
    };
    Ast_Node const *node = &builder->nodes[pattern];

    if (subject.kind == WASM_VALUE_TYPE_ENUM) {
        Str member = wasm_union_enum_member_name(builder, pattern, subject.definition);
        size_t number = 0;
        if (member.bytes == NULL) {
            result.status = WASM_BUILD_STATUS_MATCH_PATTERN_TYPE_MISMATCH;
        } else if (not wasm_enum_member_find(builder, subject.definition, member, &number)) {
            result.status = WASM_BUILD_STATUS_ENUM_MEMBER_UNKNOWN;
        }
        // An enum has fewer members than there are nodes, which is far below the largest `Int`.
        result.low = (int64_t)number;
        result.high = (int64_t)number;
        return result;
    }

    // A member of an enum is not a constant of the kinds that the other subjects have, but it is
    // known when the program is compiled, so it is a pattern of the wrong type.
    bool is_member = node->node_type == AST_NODE_TYPE_ENUM_LITERAL ||
                     (node->node_type == AST_NODE_TYPE_FIELD_ACCESS &&
                      wasm_enum_of_access(builder, pattern) != AST_NODE_INDEX_NONE);
    if (is_member) {
        result.status = WASM_BUILD_STATUS_MATCH_PATTERN_TYPE_MISMATCH;
        return result;
    }

    // A `Str` is also compared with what a variable holds when the program runs.
    if (subject.kind == WASM_VALUE_TYPE_STR && not wasm_is_constant(builder, pattern) &&
        ast_expression_is_name(builder->nodes, pattern)) {
        if (wasm_expression_type(builder, pattern).kind != WASM_VALUE_TYPE_STR) {
            result.status = WASM_BUILD_STATUS_MATCH_PATTERN_TYPE_MISMATCH;
        }
        result.variable = pattern;
        return result;
    }

    if (node->node_type == AST_NODE_TYPE_RANGE) {
        if (subject.kind == WASM_VALUE_TYPE_STR) {
            result.status = WASM_BUILD_STATUS_MATCH_PATTERN_TYPE_MISMATCH;
            return result;
        }
        Ast_Node_Index ends[2] = {node->first_child, node->last_child};
        for (size_t i = 0; i < 2; i += 1) {
            if (not wasm_is_constant(builder, ends[i])) {
                result.status = WASM_BUILD_STATUS_MATCH_PATTERN_NOT_CONSTANT;
                return result;
            }
            if (not wasm_match_constant_is_accepted(builder, subject, ends[i])) {
                result.status = WASM_BUILD_STATUS_MATCH_PATTERN_TYPE_MISMATCH;
                return result;
            }
        }
        result.low = wasm_pattern_number(builder, subject, ends[0]);
        int64_t end = wasm_pattern_number(builder, subject, ends[1]);
        // The end of an exclusive range is above its last number, so it is above the first one
        // too, and one less than it does not overflow.
        if (node->payload.range.is_inclusive) {
            if (end < result.low) {
                result.status = WASM_BUILD_STATUS_MATCH_RANGE_EMPTY;
            }
            result.high = end;
        } else {
            if (end <= result.low) {
                result.status = WASM_BUILD_STATUS_MATCH_RANGE_EMPTY;
                return result;
            }
            result.high = end - 1;
        }
        return result;
    }

    if (not wasm_is_constant(builder, pattern)) {
        result.status = WASM_BUILD_STATUS_MATCH_PATTERN_NOT_CONSTANT;
        return result;
    }
    Constant_Value constant = builder->constants[pattern];
    if (not wasm_match_constant_is_accepted(builder, subject, pattern)) {
        result.status = WASM_BUILD_STATUS_MATCH_PATTERN_TYPE_MISMATCH;
        return result;
    }
    if (subject.kind == WASM_VALUE_TYPE_STR) {
        assert(constant.string != AST_NODE_INDEX_NONE);
        result.string = constant.string;
    } else {
        result.low = wasm_pattern_number(builder, subject, pattern);
        result.high = result.low;
    }
    return result;
}

/**
 * Returns the number of the pattern `pattern`, which a subject of `subject` accepts: that of the
 * constant, which for a type of C can be written as a float with no fraction.
 */
static int64_t wasm_pattern_number(Wasm_Builder const *builder, Wasm_Type subject,
                                   Ast_Node_Index pattern) {
    Constant_Value constant = builder->constants[pattern];
    if (subject.is_c) {
        constant = constant_to_c(wasm_c_constant_type(subject), constant);
    }
    return constant.integer;
}

/**
 * Returns whether the patterns `first` and `second` of one match statement, whose subject is of the
 * type `subject`, match a value in common. Both are patterns that `wasm_match_pattern` accepts.
 * Members of an enum are compared by their names and strings by their bytes, which does not need
 * to look for the number of a member.
 */
static bool wasm_match_patterns_overlap(Wasm_Builder const *builder, Wasm_Type subject,
                                        Ast_Node_Index first, Ast_Node_Index second) {
    assert(first < builder->node_count);
    assert(second < builder->node_count);

    if (subject.kind == WASM_VALUE_TYPE_ENUM) {
        return str_equals(wasm_union_enum_member_name(builder, first, subject.definition),
                          wasm_union_enum_member_name(builder, second, subject.definition));
    }

    Wasm_Match_Pattern first_pattern = wasm_match_pattern(builder, subject, first);
    Wasm_Match_Pattern second_pattern = wasm_match_pattern(builder, subject, second);
    assert(first_pattern.status == WASM_BUILD_STATUS_OK);
    assert(second_pattern.status == WASM_BUILD_STATUS_OK);
    if (first_pattern.variable != AST_NODE_INDEX_NONE ||
        second_pattern.variable != AST_NODE_INDEX_NONE) {
        // What variables hold is not known, but the second of two of the same name never matches.
        return first_pattern.variable != AST_NODE_INDEX_NONE &&
               second_pattern.variable != AST_NODE_INDEX_NONE &&
               ast_names_are_equal(builder->nodes, first, second);
    }
    if (subject.kind == WASM_VALUE_TYPE_STR) {
        return str_equals(builder->nodes[first_pattern.string].payload.string_literal.text,
                          builder->nodes[second_pattern.string].payload.string_literal.text);
    }
    return first_pattern.low <= second_pattern.high && second_pattern.low <= first_pattern.high;
}

/**
 * Checks the match statement `match` of the constant `definition`: its subject is an integer, a
 * `Rune`, a `Str` or an enum, every pattern is one of that type, see `wasm_match_pattern`, no two
 * patterns match a value in common, and a match of an enum without a default case has a case for
 * every member, unless it is `#(partial)`, which only a match of an enum without a default case
 * can be. The parser checked that the default case is last and that the last case has a block.
 * Returns false after it recorded an error.
 */
static bool wasm_match_check(Wasm_Builder *builder, Ast_Node_Index definition,
                             Ast_Node_Index match) {
    assert(builder->nodes[match].node_type == AST_NODE_TYPE_MATCH_STATEMENT);

    Ast_Node_Index subject = ast_match_subject(builder->nodes, match);
    Wasm_Type subject_type = wasm_match_subject_type(builder, match);
    if (subject_type.kind == WASM_VALUE_TYPE_NONE) {
        return wasm_expression_fail(builder, definition, subject);
    }
    if (subject_type.kind == WASM_VALUE_TYPE_ENUM_LITERAL) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ENUM_TYPE_UNKNOWN,
                         builder->nodes[subject].payload.enum_literal.name);
    }
    if (subject_type.kind != WASM_VALUE_TYPE_BYTE && subject_type.kind != WASM_VALUE_TYPE_ENUM &&
        subject_type.kind != WASM_VALUE_TYPE_I32 && subject_type.kind != WASM_VALUE_TYPE_I64 &&
        subject_type.kind != WASM_VALUE_TYPE_INT && subject_type.kind != WASM_VALUE_TYPE_RUNE &&
        subject_type.kind != WASM_VALUE_TYPE_STR && subject_type.kind != WASM_VALUE_TYPE_U32 &&
        subject_type.kind != WASM_VALUE_TYPE_U64) {
        return wasm_fail(builder, WASM_BUILD_STATUS_MATCH_SUBJECT_TYPE_INVALID,
                         wasm_expression_subject(builder, definition, subject));
    }

    Ast_Node_Index first_case = builder->nodes[subject].next_sibling;
    Ast_Node_Index last_case = builder->nodes[match].last_child;
    bool has_default = ast_match_case_pattern(builder->nodes, last_case) == AST_NODE_INDEX_NONE;
    // The analysis allows `partial` as the only attribute, once, so it is the first child if any.
    Ast_Node_Index attribute = builder->nodes[match].first_child;
    bool is_partial = builder->nodes[attribute].node_type == AST_NODE_TYPE_ATTRIBUTE;
    if (is_partial && (subject_type.kind != WASM_VALUE_TYPE_ENUM || has_default)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_MATCH_PARTIAL_INVALID,
                         builder->nodes[attribute].payload.attribute.name);
    }

    size_t pattern_count = 0;
    Ast_Node_Index match_case = first_case;
    // Every case is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && match_case != AST_NODE_INDEX_NONE; i += 1) {
        Ast_Node_Index pattern = ast_match_case_pattern(builder->nodes, match_case);
        Str keyword = builder->nodes[match_case].payload.match.keyword;
        if (pattern == AST_NODE_INDEX_NONE) {
            // The default case is the last one.
            assert(match_case == last_case);
            break;
        }

        Wasm_Match_Pattern checked = wasm_match_pattern(builder, subject_type, pattern);
        if (checked.status == WASM_BUILD_STATUS_ENUM_MEMBER_UNKNOWN) {
            // The member that is not there says more than the word of the case.
            return wasm_fail(builder, checked.status,
                             wasm_union_enum_member_name(builder, pattern,
                                                         subject_type.definition));
        }
        if (checked.status != WASM_BUILD_STATUS_OK) {
            return wasm_fail(builder, checked.status, keyword);
        }

        Ast_Node_Index earlier = first_case;
        for (size_t j = 0; j < i; j += 1) {
            Ast_Node_Index earlier_pattern = ast_match_case_pattern(builder->nodes, earlier);
            if (wasm_match_patterns_overlap(builder, subject_type, earlier_pattern, pattern)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_MATCH_CASE_DUPLICATE, keyword);
            }
            earlier = builder->nodes[earlier].next_sibling;
        }

        pattern_count += 1;
        match_case = builder->nodes[match_case].next_sibling;
    }

    if (subject_type.kind != WASM_VALUE_TYPE_ENUM || has_default || is_partial) {
        return true;
    }
    // Every pattern is a different member, so the match has a case for each one when it has as
    // many patterns as the enum has members.
    Ast_Node_Index enum_node = subject_type.definition;
    if (pattern_count == wasm_children_count(builder, enum_node)) {
        return true;
    }

    // The message names the first member that is left out, which takes looking for it.
    Ast_Node_Index member = builder->nodes[enum_node].first_child;
    // Every member is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && member != AST_NODE_INDEX_NONE; i += 1) {
        Str name = builder->nodes[member].payload.enum_member.name;
        bool is_handled = false;
        match_case = first_case;
        for (size_t j = 0; j < pattern_count && not is_handled; j += 1) {
            Ast_Node_Index pattern = ast_match_case_pattern(builder->nodes, match_case);
            is_handled = str_equals(
                wasm_union_enum_member_name(builder, pattern, enum_node), name);
            match_case = builder->nodes[match_case].next_sibling;
        }
        if (not is_handled) {
            builder->detail = name;
            break;
        }
        member = builder->nodes[member].next_sibling;
    }
    assert(builder->detail.bytes != NULL);
    return wasm_fail(builder, WASM_BUILD_STATUS_MATCH_NOT_EXHAUSTIVE,
                     builder->nodes[match].payload.match.keyword);
}

/**
 * Writes the start of the match statement `match`: its subject, which is stored in the locals of
 * the statement, so that every case compares the same value and the subject is computed once.
 * Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_match(Wasm_Builder *builder, Ast_Node_Index definition,
                                               Ast_Node_Index match) {
    assert(builder->nodes[match].node_type == AST_NODE_TYPE_MATCH_STATEMENT);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index subject = ast_match_subject(builder->nodes, match);
    if (not wasm_build_code_section_body_expression(builder, definition, subject, false)) {
        return false;
    }
    wasm_slots_set(builder, wasm_match_subject_type(builder, match), WASM_OPCODE_LOCAL_SET,
                   wasm_variable_local_index(builder, procedure, match));
    return true;
}

/**
 * Writes the condition of the case `match_case` of the match statement `match`, which leaves 1 when
 * the subject in the locals of the statement matches the pattern of the case, and 0 when it does
 * not. The pattern was checked, see `wasm_match_check`.
 */
static bool wasm_build_code_section_body_match_condition(Wasm_Builder *builder,
                                                         Ast_Node_Index procedure,
                                                         Ast_Node_Index match,
                                                         Ast_Node_Index match_case,
                                                         Ast_Node_Index definition) {
    assert(builder->nodes[match].node_type == AST_NODE_TYPE_MATCH_STATEMENT);
    assert(builder->nodes[match_case].node_type == AST_NODE_TYPE_MATCH_CASE);

    Wasm_Writer *writer = &builder->writer;
    Wasm_Type subject = wasm_match_subject_type(builder, match);
    Ast_Node_Index pattern_node = ast_match_case_pattern(builder->nodes, match_case);
    Wasm_Match_Pattern pattern = wasm_match_pattern(builder, subject, pattern_node);
    assert(pattern.status == WASM_BUILD_STATUS_OK);
    size_t local = wasm_variable_local_index(builder, procedure, match);

    if (subject.kind == WASM_VALUE_TYPE_STR && pattern.variable != AST_NODE_INDEX_NONE) {
        if (not wasm_build_code_section_body_expression(builder, definition, pattern.variable,
                                                        false)) {
            return false;
        }
        wasm_build_code_section_body_match_variable(builder, local);
        return true;
    }
    if (subject.kind == WASM_VALUE_TYPE_STR) {
        wasm_build_code_section_body_match_string(builder, local, pattern.string);
        return true;
    }

    // A `Byte`, an `I32`, a `Rune` and a `U32` are 32-bit values, and the others are 64-bit
    // numbers, which the number of a member is too. A `Byte`, a `U32` and a `U64` have no sign, so
    // they are compared without one, and a `Rune` is compared with one, as `<` compares it.
    bool is_32 = subject.kind == WASM_VALUE_TYPE_BYTE || subject.kind == WASM_VALUE_TYPE_I32 ||
                 subject.kind == WASM_VALUE_TYPE_RUNE || subject.kind == WASM_VALUE_TYPE_U32;
    bool is_unsigned = subject.kind == WASM_VALUE_TYPE_BYTE ||
                       subject.kind == WASM_VALUE_TYPE_U32 || subject.kind == WASM_VALUE_TYPE_U64;
    byte equal = is_32 ? WASM_OPCODE_I32_EQ : WASM_OPCODE_I64_EQ;
    byte at_least = WASM_OPCODE_I64_GE_S;
    byte at_most = WASM_OPCODE_I64_LE_S;
    if (is_32 && is_unsigned) {
        at_least = WASM_OPCODE_I32_GE_U;
        at_most = WASM_OPCODE_I32_LE_U;
    } else if (is_32) {
        at_least = WASM_OPCODE_I32_GE_S;
        at_most = WASM_OPCODE_I32_LE_S;
    } else if (is_unsigned) {
        at_least = WASM_OPCODE_I64_GE_U;
        at_most = WASM_OPCODE_I64_LE_U;
    }

    // One value, or a range of one number, is one comparison.
    int64_t bounds[2] = {pattern.low, pattern.high};
    byte comparisons[2] = {at_least, at_most};
    size_t bound_count = 2;
    if (pattern.low == pattern.high) {
        comparisons[0] = equal;
        bound_count = 1;
    }
    for (size_t i = 0; i < bound_count; i += 1) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, local);
        if (is_32) {
            // A `U32` above 2147483647 is the negative number that has its 32 bits.
            wasm_write_i32_const(writer, (int32_t)(uint32_t)bounds[i]);
        } else {
            wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
            wasm_write_signed(writer, bounds[i]);
        }
        wasm_write_byte(writer, comparisons[i]);
    }
    if (bound_count == 2) {
        wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    }
    return true;
}

/**
 * Writes the instructions that leave 1 when the `Str` in the locals from `local` on, its address
 * and its length, has the bytes of the string literal `literal`, and 0 when it does not. The two
 * locals after them are the index of the byte that is compared and whether the strings are equal
 * so far, see `wasm_variable_slot_count`. When the lengths are equal a loop compares the bytes one
 * at a time, and leaves at the first that differs.
 */
static void wasm_build_code_section_body_match_string(Wasm_Builder *builder, size_t local,
                                                      Ast_Node_Index literal) {
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_STRING_LITERAL);
    assert(builder->has_memory);

    Wasm_Writer *writer = &builder->writer;
    size_t address_local = local;
    size_t length_local = local + 1;
    size_t index_local = local + 2;
    size_t equal_local = local + 3;
    // Both are below 2 GiB, because `wasm_data_measure` checked the total.
    int64_t length_bytes = (int64_t)builder->nodes[literal].payload.string_literal.text.length;
    int64_t address = (int64_t)wasm_string_address(builder, literal);

    // The empty string has no bytes to compare, so its length says it all.
    if (length_bytes == 0) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, length_local);
        wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
        return;
    }

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, length_local);
    wasm_write_i32_const(writer, length_bytes);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQ);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, equal_local);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, index_local);
    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);

    // Label 0 is the loop, and label 1 the block around it, which is left after the last byte.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, index_local);
    wasm_write_i32_const(writer, length_bytes);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address_local);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, index_local);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_i32_const(writer, address);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, index_local);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_byte(writer, WASM_OPCODE_I32_NE);

    // A byte that differs leaves the `if` that it is in, the loop and the block, which are labels
    // 0, 1 and 2.
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, equal_local);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 2);
    wasm_write_byte(writer, WASM_OPCODE_END);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, index_local);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, index_local);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);

    // The loop, the block and the `if` of the lengths.
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, equal_local);
}

/**
 * Writes the comparison of the subject in the locals from `local` on with the `Str` whose address
 * and length are on the stack, which leaves 1 when they have the same bytes and 0 when they do not.
 */
static void wasm_build_code_section_body_match_variable(Wasm_Builder *builder, size_t local) {
    assert(builder->has_memory);

    Wasm_Writer *writer = &builder->writer;
    size_t address_local = local;
    size_t length_local = local + 1;
    size_t index_local = local + 2;
    size_t equal_local = local + 3;
    size_t other_address_local = local + 4;
    size_t other_length_local = local + 5;

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, other_length_local);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, other_address_local);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, length_local);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, other_length_local);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQ);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, equal_local);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, index_local);
    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);

    // Label 0 is the loop, and label 1 the block around it, which is left after the last byte.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, index_local);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, length_local);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address_local);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, index_local);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, other_address_local);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, index_local);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_byte(writer, WASM_OPCODE_I32_NE);

    // A byte that differs leaves the `if` that it is in, the loop and the block, which are labels
    // 0, 1 and 2.
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, equal_local);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 2);
    wasm_write_byte(writer, WASM_OPCODE_END);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, index_local);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, index_local);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);

    // The loop, the block and the `if` of the lengths.
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, equal_local);
}

/**
 * Writes the case `first` of the match statement whose frame is the innermost of `frames`, and the
 * cases after it that have no block, up to the one that has the block that they share, which is
 * opened as a frame of its own. The cases are a chain of `if` and `else`, like the branches of an
 * if statement: the condition is whether the subject matches any of their patterns, which are
 * joined with `i32.or`, and the default case is the `else` of the case above it. Each case that is
 * written counts one `if` of the frame of the match, which its end closes.
 */
static bool wasm_build_code_section_body_match_case(Wasm_Builder *builder,
                                                    Ast_Node_Index procedure,
                                                    Wasm_Statement_Frame *frames,
                                                    size_t *frame_count, Ast_Node_Index first,
                                                    Ast_Node_Index definition) {
    assert(*frame_count > 0);
    assert(builder->nodes[first].node_type == AST_NODE_TYPE_MATCH_CASE);

    Wasm_Statement_Frame *frame = &frames[*frame_count - 1];
    Ast_Node_Index match = frame->node;
    assert(builder->nodes[match].node_type == AST_NODE_TYPE_MATCH_STATEMENT);

    // The parser made sure that the last case has a block, so the search ends at it at the latest.
    Ast_Node_Index last = first;
    for (size_t i = 0; i < builder->node_count &&
                       ast_match_case_block(builder->nodes, last) == AST_NODE_INDEX_NONE;
         i += 1) {
        last = builder->nodes[last].next_sibling;
    }
    Ast_Node_Index block = ast_match_case_block(builder->nodes, last);
    assert(block != AST_NODE_INDEX_NONE);
    frame->next = builder->nodes[last].next_sibling;

    if (frame->if_count > 0) {
        wasm_write_byte(&builder->writer, WASM_OPCODE_ELSE);
    }
    // The default case is last, and runs whatever the cases that share its block match, so it
    // needs no condition: it is the `else` of the cases above.
    if (ast_match_case_pattern(builder->nodes, last) != AST_NODE_INDEX_NONE) {
        Ast_Node_Index match_case = first;
        for (size_t i = 0; i < builder->node_count; i += 1) {
            if (not wasm_build_code_section_body_match_condition(builder, procedure, match,
                                                                 match_case, definition)) {
                return false;
            }
            if (match_case != first) {
                wasm_write_byte(&builder->writer, WASM_OPCODE_I32_OR);
            }
            if (match_case == last) {
                break;
            }
            match_case = builder->nodes[match_case].next_sibling;
        }
        wasm_structured_begin(builder, WASM_OPCODE_IF);
        frame->if_count += 1;
    }

    wasm_frame_push(builder, frames, frame_count, block, AST_NODE_INDEX_NONE);
    return true;
}

/**
 * Returns the number of locals that `variable` takes: the ones of its type for a variable
 * definition, none when it is in the frame, and for the iterator of a for statement two, which also
 * keeps the end of its range, or the ones of an element and two more when it goes through the
 * elements of an array, which keeps where it is and where it ends. A match statement keeps its
 * subject, and a `Str` four 32-bit locals more: the index of the byte that is compared, whether the
 * bytes are equal so far, and the address and the length of the variable that it is compared with,
 * see `wasm_build_code_section_body_match_string`.
 */
static size_t wasm_variable_slot_count(Wasm_Builder const *builder, Ast_Node_Index variable) {
    assert(variable < builder->node_count);

    // A variable in the frame is in memory, and takes no local.
    if (wasm_variable_is_in_memory(builder, variable)) {
        return 0;
    }
    if (builder->nodes[variable].node_type == AST_NODE_TYPE_MATCH_STATEMENT) {
        Wasm_Type subject = wasm_match_subject_type(builder, variable);
        if (subject.kind == WASM_VALUE_TYPE_STR) {
            return wasm_type_slot_count(builder, subject) + 4;
        }
        return wasm_type_slot_count(builder, subject);
    }
    if (builder->nodes[variable].node_type == AST_NODE_TYPE_FOR_STATEMENT) {
        if (wasm_for_is_each(builder, variable)) {
            return wasm_type_slot_count(builder, wasm_variable_type(builder, variable)) + 2;
        }
        return 2;
    }
    return wasm_type_slot_count(builder, wasm_variable_type(builder, variable));
}

/**
 * Writes the `br` of the `break` or `continue` statement `jump`. A loop is written as a `block`
 * that holds a `loop` that holds a second `block`, around the statements of its block, and a scope
 * as a `block`. `continue` leaves the inner `block` of a loop, which is followed by what the loop
 * does after every pass, and `break` leaves the outer one, or the `block` of a scope. The label is
 * the number of structured instructions between the jump and the target, which the analysis bound
 * the jump to: going down the frames from the jump, each `if` that is open counts one, a scope
 * that is passed counts one, and a loop that is passed counts three, until the frame of the target.
 * Then the inner `block` and the `loop` are counted for a `break` out of a loop.
 */
static void wasm_build_code_section_body_jump(Wasm_Builder *builder,
                                              Wasm_Statement_Frame const *frames,
                                              size_t frame_count, Ast_Node_Index jump) {
    assert(frame_count > 0);
    assert(builder->nodes[jump].node_type == AST_NODE_TYPE_BREAK_STATEMENT ||
           builder->nodes[jump].node_type == AST_NODE_TYPE_CONTINUE_STATEMENT);
    assert(builder->bindings[jump].kind == SEMANTIC_BINDING_KIND_JUMP_TARGET);

    Ast_Node_Index target = builder->bindings[jump].target;

    size_t label = 0;
    size_t i = frame_count;
    // The analysis checked that the target is around the jump, so it is found before the bottom.
    while (i > 0 && frames[i - 1].statement != target) {
        label += frames[i - 1].if_count;
        if (frames[i - 1].statement != AST_NODE_INDEX_NONE) {
            // A scope and a labeled if statement are one `block`, and a loop is three.
            Ast_Node_Type passed = builder->nodes[frames[i - 1].statement].node_type;
            bool is_loop_passed = passed == AST_NODE_TYPE_FOR_STATEMENT ||
                                  passed == AST_NODE_TYPE_LOOP_STATEMENT;
            if (is_loop_passed) {
                label += 3;
            } else {
                label += 1;
            }
        }
        i -= 1;
    }
    assert(i > 0);

    // The frame of a labeled if statement counts its open `if` instructions, which are inside the
    // `block` that is left.
    if (builder->nodes[target].node_type == AST_NODE_TYPE_IF_STATEMENT) {
        label += frames[i - 1].if_count;
    }

    bool is_loop = builder->nodes[target].node_type == AST_NODE_TYPE_FOR_STATEMENT ||
                   builder->nodes[target].node_type == AST_NODE_TYPE_LOOP_STATEMENT;
    if (is_loop && builder->nodes[jump].node_type == AST_NODE_TYPE_BREAK_STATEMENT) {
        label += 2;
    }
    wasm_write_byte(&builder->writer, WASM_OPCODE_BR);
    wasm_write_unsigned(&builder->writer, label);
}

/**
 * Writes the instructions of a call that is a statement: the call, and then a drop for each value
 * that it leaves, because nobody uses it. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_call_statement(Wasm_Builder *builder,
                                                        Ast_Node_Index definition,
                                                        Ast_Node_Index statement) {
    assert(statement < builder->node_count);
    assert(builder->nodes[statement].node_type == AST_NODE_TYPE_CALL_STATEMENT);

    Ast_Node_Index call = builder->nodes[statement].first_child;
    if (wasm_call_is_append(builder, call)) {
        return wasm_build_code_section_body_append(builder, definition, call);
    }
    if (wasm_call_is_dynamic_destroy(builder, call)) {
        return wasm_build_code_section_body_dynamic_destroy(builder, definition, call);
    }
    if (not wasm_build_code_section_body_expression(builder, definition, call, true)) {
        return false;
    }

    // A call of a procedure that returns several values leaves all of them.
    size_t slot_count = 0;
    Wasm_Type value_type = wasm_expression_type(builder, call);
    if (value_type.kind != WASM_VALUE_TYPE_NONE) {
        slot_count = wasm_type_slot_count(builder, value_type);
    } else if (wasm_call_c_conversion(builder, call) != NULL ||
               wasm_call_is_try_int_to_byte(builder, call) ||
               wasm_call_is_try_str_to_int(builder, call)) {
        slot_count = 2;
    } else if (not wasm_call_is_built_in(builder, call)) {
        Ast_Node_Index callee = wasm_call_signature(builder, call);
        if (callee != AST_NODE_INDEX_NONE) {
            slot_count = wasm_signature_return_slot_count(builder, callee);
        }
    }
    for (size_t slot = 0; slot < slot_count; slot += 1) {
        wasm_write_byte(&builder->writer, WASM_OPCODE_DROP);
    }
    return true;
}

/**
 * Checks the call `call`, whose arguments were written already: there must be as many arguments as
 * the procedure has parameters, each of the type of its parameter, and the procedure must return a
 * value unless `is_result_unused`. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_call(Wasm_Builder *builder, Ast_Node_Index call,
                                              bool is_result_unused) {
    assert(call < builder->node_count);
    assert(builder->nodes[call].node_type == AST_NODE_TYPE_CALL);

    Str name = builder->nodes[call].payload.call.name;

    // `make` takes the type of an array slice and the number of its elements, an `Int`, and
    // `destroy` takes an array slice and gives nothing.
    if (wasm_call_is_make(builder, call)) {
        Ast_Node_Index type_node = builder->nodes[call].first_child;
        size_t children = wasm_children_count(builder, call);
        if (children != 2 && children != 3) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_COUNT_MISMATCH, name);
        }
        if (children == 3) {
            Ast_Node_Index allocator =
                builder->nodes[builder->nodes[type_node].next_sibling].next_sibling;
            Wasm_Type given = wasm_expression_type(builder, allocator);
            if (not wasm_type_is_allocator_pointer(builder, given) &&
                not wasm_type_starts_with_allocator(builder, given)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_TYPE_MISMATCH, name);
            }
        }
        Wasm_Value_Type made = wasm_type_of_node(builder, type_node).kind;
        if (made != WASM_VALUE_TYPE_SLICE &&
            not(made == WASM_VALUE_TYPE_DYNAMIC && wasm_make_is_kept(builder, call))) {
            return wasm_fail(builder, WASM_BUILD_STATUS_MAKE_TYPE_INVALID,
                             wasm_type_subject(builder, type_node));
        }
        Ast_Node_Index count = builder->nodes[type_node].next_sibling;
        if (not wasm_expression_is_accepted(builder, wasm_type_make(WASM_VALUE_TYPE_INT), count)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_TYPE_MISMATCH, name);
        }
        return true;
    }
    if (wasm_call_is_destroy(builder, call)) {
        if (wasm_children_count(builder, call) != 1) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_COUNT_MISMATCH, name);
        }
        Ast_Node_Index argument = builder->nodes[call].first_child;
        if (wasm_expression_type(builder, argument).kind != WASM_VALUE_TYPE_SLICE) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_TYPE_MISMATCH, name);
        }
        if (not is_result_unused) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_RESULT_MISSING, name);
        }
        return true;
    }

    // A built-in procedure takes one argument, which was written already. `length_of` takes an
    // array or an array slice, and an array was made into a slice of all its elements, so the
    // length is on the stack either way. `try_int_to_byte` takes an `Int`.
    if (wasm_call_is_built_in(builder, call)) {
        if (wasm_children_count(builder, call) != 1) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_COUNT_MISMATCH, name);
        }
        Wasm_Type argument_type =
            wasm_expression_type(builder, builder->nodes[call].first_child);
        // `length_of` takes an array, an array slice, or a string, which it counts by the
        // character.
        bool is_argument_valid = wasm_type_is_sequence(argument_type) ||
                                 (argument_type.kind == WASM_VALUE_TYPE_STR &&
                                  str_equals(name, STR("length_of")));
        if (str_equals(name, STR("try_int_to_byte")) ||
            constant_int_conversion_find(name, &(Constant_Type){0})) {
            is_argument_valid = argument_type.kind == WASM_VALUE_TYPE_INT ||
                                (argument_type.kind == WASM_VALUE_TYPE_I64 &&
                                 constant_int_conversion_find(name, &(Constant_Type){0}));
        } else if (str_equals(name, STR("str_to_c_str")) ||
                   str_equals(name, STR("try_str_to_int"))) {
            is_argument_valid = argument_type.kind == WASM_VALUE_TYPE_STR;
        }
        // `last_element_of` and `last_index_of` take a sequence, and a string is not one.
        if (str_equals(name, STR("last_element_of")) ||
            str_equals(name, STR("last_index_of"))) {
            is_argument_valid = wasm_type_is_sequence(argument_type);
        }
        // `bytes_to_str` takes an array or an array slice of bytes, and writes nothing, as the
        // address and the length of the slice are the string.
        if (str_equals(name, STR("bytes_to_str"))) {
            is_argument_valid = wasm_type_is_sequence(argument_type) &&
                                wasm_type_element(argument_type).kind == WASM_VALUE_TYPE_BYTE;
        }
        // A conversion to a type of C takes a number of one type, or an untyped one that fits.
        Constant_C_Conversion const *conversion = wasm_call_c_conversion(builder, call);
        if (conversion != NULL) {
            is_argument_valid =
                wasm_expression_is_accepted(builder, wasm_constant_type(conversion->parameter),
                                            builder->nodes[call].first_child);
        }
        if (not is_argument_valid) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_TYPE_MISMATCH, name);
        }
        return true;
    }

    // The procedure is known by its name, or by the type of the pointer to it that the name stands
    // for. A name that is not a pointer to a procedure has none.
    Ast_Node_Index callee = wasm_call_signature(builder, call);
    if (callee == AST_NODE_INDEX_NONE) {
        return wasm_fail(builder, WASM_BUILD_STATUS_CALL_TARGET_NOT_PROCEDURE, name);
    }

    size_t argument_count = wasm_children_count(builder, call);
    if (argument_count != wasm_signature_parameter_count(builder, callee)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_COUNT_MISMATCH, name);
    }

    Ast_Node_Index argument = builder->nodes[call].first_child;
    for (size_t i = 0; i < argument_count; i += 1) {
        assert(argument != AST_NODE_INDEX_NONE);

        Ast_Node_Index type = wasm_signature_parameter_type(builder, callee, i);
        Wasm_Type parameter_type = wasm_type_of_node(builder, type);
        // An array is passed as an array slice, see `wasm_array_decay`.
        // A rune that is known when the program is compiled and is in the ASCII range is the byte
        // that is its UTF-8 encoding, which a `Byte` parameter is given, as in a comparison.
        bool is_byte_rune = parameter_type.kind == WASM_VALUE_TYPE_BYTE &&
                            wasm_is_typed_ascii_rune(builder, argument);
        if (not is_byte_rune &&
            not wasm_expression_is_accepted(builder, parameter_type, argument)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_TYPE_MISMATCH, name);
        }
        argument = builder->nodes[argument].next_sibling;
    }

    bool has_result = ast_procedure_return_count(&builder->nodes[callee]) > 0;
    if (not has_result && not is_result_unused) {
        return wasm_fail(builder, WASM_BUILD_STATUS_CALL_RESULT_MISSING, name);
    }
    for (size_t i = 0; i < ast_procedure_return_count(&builder->nodes[callee]); i += 1) {
        if (wasm_signature_return_type(builder, callee, i).kind == WASM_VALUE_TYPE_DYNAMIC &&
            not ast_call_result_is_kept(builder->nodes, builder->node_count, call)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_DYNAMIC_ARRAY_RESULT_UNKEPT, name);
        }
    }
    return true;
}

/**
 * Writes a dynamic array that is returned, `value`, and leaves its four values on the stack. Its
 * elements must be able to outlive the procedure: it is made or returned by a call right here, or
 * it is empty, or it is in a variable that was given one of those, or in a field of a struct.
 * Returns false after it recorded an error.
 */
static bool wasm_dynamic_return_write(Wasm_Builder *builder, Ast_Node_Index definition,
                                      Ast_Node_Index value) {
    if (wasm_value_is_whole_dynamic(builder, value)) {
        return wasm_build_code_section_body_expression(builder, definition, value, false);
    }

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Wasm_Writer *writer = &builder->writer;
    Ast_Node_Type node_type = builder->nodes[value].node_type;
    if (node_type == AST_NODE_TYPE_ARRAY_LITERAL) {
        // `[dynamic]T`, which is empty.
        for (size_t i = 0; i < WASM_DYNAMIC_SLOT_COUNT; i += 1) {
            wasm_write_i32_const(writer, 0);
        }
        return true;
    }

    bool is_variable = node_type == AST_NODE_TYPE_IDENTIFIER &&
                       builder->bindings[value].kind == SEMANTIC_BINDING_KIND_VARIABLE &&
                       wasm_variable_is_made(builder, builder->bindings[value].target);
    if (not is_variable && node_type != AST_NODE_TYPE_FIELD_ACCESS) {
        return wasm_fail(builder, WASM_BUILD_STATUS_DYNAMIC_ARRAY_RETURN_INVALID,
                         wasm_expression_subject(builder, definition, value));
    }
    // A field of a parameter, and of a variable that is not in the frame, is in locals.
    if (not is_variable) {
        Wasm_Field_Path path = wasm_field_path(builder, value);
        if (not path.is_through_pointer &&
            builder->nodes[path.root].node_type == AST_NODE_TYPE_IDENTIFIER) {
            Semantic_Binding binding = builder->bindings[path.root];
            bool is_parameter = binding.kind == SEMANTIC_BINDING_KIND_PARAMETER;
            if (is_parameter || not wasm_variable_is_in_memory(builder, binding.target)) {
                size_t first =
                    is_parameter
                        ? wasm_parameter_local_index(builder, procedure, binding.position)
                        : wasm_variable_local_index(builder, procedure, binding.target);
                for (size_t i = 0; i < WASM_DYNAMIC_SLOT_COUNT; i += 1) {
                    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET,
                                                 first + path.slot_offset + i);
                }
                return true;
            }
        }
    }
    // The four values are in memory, in the frame for a variable and at its address for a field.
    size_t base = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME);
    size_t place = 0;
    if (is_variable) {
        place = wasm_variable_frame_offset(builder, procedure, builder->bindings[value].target);
    } else {
        if (not wasm_place_address_write(builder, definition, value)) {
            return false;
        }
        base = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_ADDRESS);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, base);
    }
    for (size_t i = 0; i < WASM_DYNAMIC_SLOT_COUNT; i += 1) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, base);
        wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD,
                                      place + i * WASM_ELEMENT_SIZE_BYTES);
    }
    return true;
}

/**
 * Writes the value of a `return`, which `wasm_build_code_section_body_return_end` returns after the
 * deferred statements that come in between, if any. The value must be of the return type of the
 * procedure that `definition` is. A procedure that returns nothing has no return type, and its
 * `return` has no value, so nothing is written. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_return(Wasm_Builder *builder, Ast_Node_Index definition,
                                                Ast_Node_Index statement) {
    assert(statement < builder->node_count);
    assert(builder->nodes[statement].node_type == AST_NODE_TYPE_RETURN_STATEMENT);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Str name = builder->nodes[definition].payload.constant_definition.name;
    size_t return_count = ast_procedure_return_count(&builder->nodes[procedure]);
    if (return_count == 0) {
        if (wasm_children_count(builder, statement) > 0) {
            return wasm_fail(builder, WASM_BUILD_STATUS_RETURN_TYPE_MISSING, name);
        }
        return true;
    }
    // Every value that the procedure returns must be given, and no more.
    if (wasm_children_count(builder, statement) != return_count) {
        return wasm_fail(builder, WASM_BUILD_STATUS_RETURN_COUNT_MISMATCH, name);
    }

    // The values are left on the stack in the order of the source, which is the order of the
    // results of the function.
    Ast_Node_Index value = builder->nodes[statement].first_child;
    for (size_t i = 0; i < return_count; i += 1) {
        Wasm_Type return_type = wasm_signature_return_type(builder, procedure, i);
        // A dynamic array is returned with all four of its values, which not every expression of
        // one gives.
        if (return_type.kind == WASM_VALUE_TYPE_DYNAMIC &&
            wasm_type_equals(wasm_expression_type(builder, value), return_type)) {
            if (not wasm_dynamic_return_write(builder, definition, value)) {
                return false;
            }
            value = builder->nodes[value].next_sibling;
            continue;
        }
        if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
            return false;
        }

        // The value on the stack must be what the procedure says that it returns. The expression
        // was written already, so every name in it is known.
        if (not wasm_value_is_accepted(builder, return_type, value)) {
            Wasm_Type value_type = wasm_expression_type(builder, value);
            if (wasm_is_constant(builder, value)) {
                value_type = wasm_constant_type(builder->constants[value].type);
            }
            wasm_fail(builder, WASM_BUILD_STATUS_RETURN_TYPE_MISMATCH, name);
            builder->type_expected = wasm_type_text(builder, return_type);
            builder->type_found = wasm_type_text(builder, value_type);
            builder->value_offset = builder->nodes[value].source_offset;
            return false;
        }
        value = builder->nodes[value].next_sibling;
    }
    return true;
}

/**
 * Writes the end of a `return` of `procedure`, after its value if it has one: the frame is given
 * back and the `return` instruction returns the value. A deferred statement between the value and this leaves
 * the stack as it found it, so the value is still on top.
 */
static void wasm_build_code_section_body_return_end(Wasm_Builder *builder,
                                                    Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);
    assert(builder->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    // The value is on the stack already, and giving the frame back does not touch it. The deferred
    // statements may use the frame, so it is given back after them.
    wasm_frame_leave(builder, procedure);
    wasm_write_byte(&builder->writer, WASM_OPCODE_RETURN);
}

/**
 * Writes the instructions of `assignment`. What is assigned to decides how: a variable is stored in
 * its locals, a field of a variable too, in the locals that it takes, and an element of an array, a
 * field of an element, a range of elements, what a pointer points to and a variable whose address
 * is taken are in memory. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_assignment(Wasm_Builder *builder,
                                                    Ast_Node_Index definition,
                                                    Ast_Node_Index assignment) {
    assert(assignment < builder->node_count);
    assert(ast_node_type_is_assignment(builder->nodes[assignment].node_type));

    Ast_Node_Index target = builder->nodes[assignment].first_child;
    Ast_Node_Type target_type = builder->nodes[target].node_type;
    if (target_type == AST_NODE_TYPE_IDENTIFIER) {
        return wasm_build_code_section_body_variable_assignment(builder, definition, assignment);
    }
    if (target_type == AST_NODE_TYPE_FIELD_ACCESS) {
        return wasm_build_code_section_body_field_assignment(builder, definition, assignment);
    }
    if (target_type == AST_NODE_TYPE_DEREFERENCE) {
        return wasm_build_code_section_body_dereference_assignment(builder, definition,
                                                                   assignment);
    }
    return wasm_build_code_section_body_element_assignment(builder, definition, assignment);
}

/**
 * Writes the instructions of an assignment to a variable. The plain `=` stores the value in the
 * locals of the variable, or in the globals when it is a global variable, with the last one first
 * because the last value is on top of the stack. For `x += 2` and the others the value of the
 * variable is pushed, then the value of the assignment, then the operator is applied to them, and
 * the result is stored. Only an `Int` or a float can be assigned that way, so a variable of any
 * other type, or a value of another type than the variable, is rejected. Returns false after it
 * recorded an error.
 */
static bool wasm_build_code_section_body_variable_assignment(Wasm_Builder *builder,
                                                             Ast_Node_Index definition,
                                                             Ast_Node_Index assignment) {
    assert(assignment < builder->node_count);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index target = builder->nodes[assignment].first_child;
    Ast_Node_Index value = builder->nodes[assignment].last_child;

    // The analysis checked that the name stands for a variable or a global variable. A global is
    // read and stored with the global instructions, and a variable with the local ones.
    Semantic_Binding binding = builder->bindings[target];
    assert(binding.kind == SEMANTIC_BINDING_KIND_VARIABLE ||
           binding.kind == SEMANTIC_BINDING_KIND_GLOBAL);
    bool is_global = binding.kind == SEMANTIC_BINDING_KIND_GLOBAL;
    Str target_name = builder->nodes[target].payload.identifier.name;
    Wasm_Type variable_type = wasm_binding_value_type(builder, binding);

    // A variable whose address is taken is in the frame. Its address is the frame plus its offset,
    // and from there it is a place in memory like an element is.
    if (not is_global && wasm_variable_is_in_memory(builder, binding.target)) {
        wasm_write_local_instruction(
            &builder->writer, WASM_OPCODE_LOCAL_GET,
            wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME));
        wasm_write_local_instruction(
            &builder->writer, WASM_OPCODE_LOCAL_SET,
            wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_ADDRESS));
        return wasm_build_code_section_body_place_store(
            builder, definition, assignment, variable_type,
            wasm_variable_frame_offset(builder, procedure, binding.target));
    }

    size_t storage_index = 0;
    if (is_global) {
        storage_index = wasm_global_slot_index(builder, binding.target);
    } else {
        storage_index = wasm_variable_local_index(builder, procedure, binding.target);
    }

    if (builder->nodes[assignment].node_type == AST_NODE_TYPE_ASSIGNMENT) {
        // The address of an array is where its elements are, and an array is never given another.
        if (variable_type.kind == WASM_VALUE_TYPE_ARRAY) {
            return wasm_fail(builder, WASM_BUILD_STATUS_VARIABLE_TYPE_MISMATCH, target_name);
        }
        if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
            return false;
        }
        if (not wasm_expression_is_accepted(builder, variable_type, value)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_VARIABLE_TYPE_MISMATCH, target_name);
        }
        if (variable_type.kind == WASM_VALUE_TYPE_SLICE) {
            wasm_array_decay(builder, value);
        }

        byte opcode = WASM_OPCODE_LOCAL_SET;
        if (is_global) {
            opcode = WASM_OPCODE_GLOBAL_SET;
        }
        wasm_slots_set(builder, variable_type, opcode, storage_index);
        return true;
    }

    if (variable_type.kind != WASM_VALUE_TYPE_INT && variable_type.kind != WASM_VALUE_TYPE_I32 &&
        variable_type.kind != WASM_VALUE_TYPE_I64 && variable_type.kind != WASM_VALUE_TYPE_U32 &&
        variable_type.kind != WASM_VALUE_TYPE_U64 && not wasm_type_is_float(variable_type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID, target_name);
    }

    if (is_global) {
        wasm_write_byte(&builder->writer, WASM_OPCODE_GLOBAL_GET);
    } else {
        wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_GET);
    }
    wasm_write_unsigned(&builder->writer, storage_index);

    if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
        return false;
    }

    if (not wasm_value_is_accepted(builder, variable_type, value)) {
        Str subject = wasm_expression_subject(builder, definition, value);
        return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID, subject);
    }

    // The operator of the assignment is applied to the variable and the value.
    wasm_write_byte(&builder->writer,
                    wasm_assignment_opcode(builder->nodes[assignment].node_type, variable_type));
    wasm_wrap_write(builder, procedure, variable_type,
                    builder->nodes[assignment].node_type == AST_NODE_TYPE_DIVISION_ASSIGNMENT);
    if (is_global) {
        wasm_write_byte(&builder->writer, WASM_OPCODE_GLOBAL_SET);
    } else {
        wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_SET);
    }
    wasm_write_unsigned(&builder->writer, storage_index);

    return true;
}

/**
 * Writes the instructions of an assignment to a field, such as `p.age = 31` or `p.age += 1`. The
 * field of a variable is in the locals of the variable, so it is stored there, unless the address
 * of the variable is taken, which puts it in the frame. The field of an element of an array, such
 * as `persons[0].age = 31`, and of what a pointer points to, such as `q^.age = 31`, is in memory,
 * at the address of the element or the pointer plus the offset of the field. Its address is
 * computed first and kept in a local while the value is evaluated, see
 * `wasm_build_code_section_body_place_store`. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_field_assignment(Wasm_Builder *builder,
                                                          Ast_Node_Index definition,
                                                          Ast_Node_Index assignment) {
    assert(assignment < builder->node_count);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index target = builder->nodes[assignment].first_child;
    Ast_Node_Index value = builder->nodes[assignment].last_child;
    bool is_plain = builder->nodes[assignment].node_type == AST_NODE_TYPE_ASSIGNMENT;

    Wasm_Field_Path path = wasm_field_path(builder, target);
    if (path.status != WASM_BUILD_STATUS_OK) {
        return wasm_fail(builder, path.status, path.subject);
    }
    Str field_name = builder->nodes[target].payload.field_access.name;
    if (path.type.kind == WASM_VALUE_TYPE_DYNAMIC || path.type.kind == WASM_VALUE_TYPE_ARRAY) {
        // An array and a dynamic array are not assigned to as a whole.
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_INITIALIZER_INVALID, field_name);
    }

    // The field is of what a pointer points to, as in `p.age = 31` and `p^.age = 31`, which is in
    // memory at the address that the pointer is, plus the offset of the field. The pointer is not
    // changed, so it can be a parameter.
    if (path.is_through_pointer) {
        if (not wasm_build_code_section_body_pointer(builder, definition, path.root, true)) {
            return false;
        }
        wasm_write_local_instruction(
            &builder->writer, WASM_OPCODE_LOCAL_SET,
            wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_ADDRESS));
        return wasm_build_code_section_body_place_store(
            builder, definition, assignment, path.type,
            path.offset_bytes);
    }

    if (builder->nodes[path.root].node_type == AST_NODE_TYPE_IDENTIFIER) {
        // A field is assigned through a variable only: a parameter and the iterator of a for
        // statement cannot be assigned to, and so neither can their fields. The analysis cannot
        // tell, because a field of a pointer is not a field of the pointer, so it is told here.
        Semantic_Binding binding = builder->bindings[path.root];
        if (binding.kind != SEMANTIC_BINDING_KIND_VARIABLE ||
            builder->nodes[binding.target].node_type != AST_NODE_TYPE_VARIABLE_DEFINITION) {
            return wasm_fail(builder, WASM_BUILD_STATUS_FIELD_TARGET_READ_ONLY,
                             builder->nodes[path.root].payload.identifier.name);
        }

        // A variable whose address is taken is in the frame, and its field is in memory.
        if (wasm_variable_is_in_memory(builder, binding.target)) {
            wasm_write_local_instruction(
                &builder->writer, WASM_OPCODE_LOCAL_GET,
                wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME));
            wasm_write_local_instruction(
                &builder->writer, WASM_OPCODE_LOCAL_SET,
                wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_ADDRESS));
            return wasm_build_code_section_body_place_store(
                builder, definition, assignment, path.type,
                wasm_variable_frame_offset(builder, procedure, binding.target) +
                    path.offset_bytes);
        }
        size_t first = wasm_variable_local_index(builder, procedure, binding.target) +
                       path.slot_offset;

        if (is_plain) {
            if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
                return false;
            }
            if (not wasm_value_is_accepted(builder, path.type, value)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_TYPE_MISMATCH,
                                 field_name);
            }
            wasm_slots_set(builder, path.type, WASM_OPCODE_LOCAL_SET, first);
            return true;
        }

        if (path.type.kind != WASM_VALUE_TYPE_INT && path.type.kind != WASM_VALUE_TYPE_I32 &&
            path.type.kind != WASM_VALUE_TYPE_I64 && path.type.kind != WASM_VALUE_TYPE_U32 &&
            path.type.kind != WASM_VALUE_TYPE_U64 && not wasm_type_is_float(path.type)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID,
                             field_name);
        }
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, first);
        if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
            return false;
        }
        if (not wasm_value_is_accepted(builder, path.type, value)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, value));
        }
        wasm_write_byte(&builder->writer,
                        wasm_assignment_opcode(builder->nodes[assignment].node_type, path.type));
        wasm_wrap_write(builder, procedure, path.type,
                        builder->nodes[assignment].node_type == AST_NODE_TYPE_DIVISION_ASSIGNMENT);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, first);
        return true;
    }

    // The field is of an element, which is in memory.
    assert(builder->nodes[path.root].node_type == AST_NODE_TYPE_SUBSCRIPT);
    Ast_Node_Index base = builder->nodes[path.root].first_child;
    Ast_Node_Index index = builder->nodes[path.root].last_child;
    if (not wasm_build_code_section_body_expression(builder, definition, base, false)) {
        return false;
    }
    Wasm_Type base_type = wasm_expression_type(builder, base);
    if (not wasm_type_is_sequence(base_type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                         wasm_expression_subject(builder, definition, base));
    }
    wasm_array_decay(builder, base);

    if (not wasm_build_code_section_body_expression(builder, definition, index, false)) {
        return false;
    }
    if (wasm_expression_type(builder, index).kind != WASM_VALUE_TYPE_INT) {
        return wasm_fail(builder, WASM_BUILD_STATUS_INDEX_TYPE_INVALID,
                         wasm_expression_subject(builder, definition, index));
    }
    wasm_element_address_write(builder, procedure,
                               wasm_type_stride_bytes(builder, wasm_type_element(base_type)));
    wasm_write_local_instruction(
        &builder->writer, WASM_OPCODE_LOCAL_SET,
        wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_ADDRESS));

    return wasm_build_code_section_body_place_store(builder, definition, assignment, path.type,
                                                    path.offset_bytes);
}

/**
 * Writes the rest of an assignment to a place in memory, whose address is in the scratch local
 * `WASM_SCRATCH_ADDRESS` already, plus `offset_bytes`, and which holds a value of `type`. The plain
 * `=` evaluates the value and stores its slots. For `+=` and the others the address is used by the
 * load and by the store, so it is pushed for each, and the type must be an `Int` or a float. The
 * scratch local is not used by the evaluation of a value, which is why the address is kept there.
 * Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_place_store(Wasm_Builder *builder,
                                                     Ast_Node_Index definition,
                                                     Ast_Node_Index assignment, Wasm_Type type,
                                                     size_t offset_bytes) {
    assert(assignment < builder->node_count);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index target = builder->nodes[assignment].first_child;
    Ast_Node_Index value = builder->nodes[assignment].last_child;
    bool is_plain = builder->nodes[assignment].node_type == AST_NODE_TYPE_ASSIGNMENT;
    size_t address = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_ADDRESS);

    if (is_plain) {
        if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
            return false;
        }
        if (not wasm_value_is_accepted(builder, type, value)) {
            if (builder->nodes[target].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
                return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_TYPE_MISMATCH,
                                 builder->nodes[target].payload.field_access.name);
            }
            if (builder->nodes[target].node_type == AST_NODE_TYPE_IDENTIFIER) {
                return wasm_fail(builder, WASM_BUILD_STATUS_VARIABLE_TYPE_MISMATCH,
                                 builder->nodes[target].payload.identifier.name);
            }
            if (builder->nodes[target].node_type == AST_NODE_TYPE_DEREFERENCE) {
                return wasm_fail(builder, WASM_BUILD_STATUS_POINTER_TARGET_TYPE_MISMATCH,
                                 wasm_expression_subject(builder, definition, target));
            }
            return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_ELEMENT_TYPE_MISMATCH,
                             wasm_expression_subject(builder, definition, value));
        }
        wasm_slots_store(builder, procedure, type, address, offset_bytes);
        return true;
    }

    if (type.kind != WASM_VALUE_TYPE_INT && type.kind != WASM_VALUE_TYPE_I32 &&
        type.kind != WASM_VALUE_TYPE_I64 && type.kind != WASM_VALUE_TYPE_U32 &&
        type.kind != WASM_VALUE_TYPE_U64 && not wasm_type_is_float(type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID,
                         wasm_expression_subject(builder, definition, target));
    }
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_write_memory_instruction(&builder->writer, wasm_type_load_opcode(builder, type, 0),
                                  offset_bytes);

    if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
        return false;
    }
    if (not wasm_value_is_accepted(builder, type, value)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID,
                         wasm_expression_subject(builder, definition, value));
    }
    wasm_write_byte(&builder->writer,
                    wasm_assignment_opcode(builder->nodes[assignment].node_type, type));
    wasm_wrap_write(builder, procedure, type,
                    builder->nodes[assignment].node_type == AST_NODE_TYPE_DIVISION_ASSIGNMENT);
    wasm_write_memory_instruction(&builder->writer, wasm_type_store_opcode(builder, type, 0),
                                  offset_bytes);
    return true;
}

/**
 * Writes the instructions of the definition of `variable`: the initial value is left on the stack
 * and then stored in the locals of the variable. The last local is stored first, because the
 * value of a `Str` has its length on top of the stack. A definition that has a type and no value
 * gets the default value of the type.
 */
static bool wasm_build_code_section_body_variable(Wasm_Builder *builder,
                                                  Ast_Node_Index definition,
                                                  Ast_Node_Index variable) {
    assert(variable < builder->node_count);
    assert(builder->nodes[variable].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);

    // A name after the first of the definition of several is given its value by the first.
    if (builder->nodes[variable].result_index > 0) {
        return true;
    }
    if (builder->nodes[variable].result_count > 0) {
        return wasm_build_code_section_body_results(builder, definition, variable);
    }

    Ast_Node_Index declared = builder->nodes[variable].first_child;
    Ast_Node_Index value = builder->nodes[variable].last_child;
    Wasm_Type variable_type = wasm_variable_type(builder, variable);

    if (variable_type.kind == WASM_VALUE_TYPE_DYNAMIC && wasm_variable_is_made(builder, variable)) {
        if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
            return false;
        }
        if (not wasm_value_is_accepted(builder, variable_type, value)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_VARIABLE_TYPE_MISMATCH,
                             builder->nodes[variable].payload.variable_definition.name);
        }
        wasm_dynamic_store(builder, procedure, variable);
        return true;
    }
    if (variable_type.kind == WASM_VALUE_TYPE_DYNAMIC) {
        // A dynamic array has no elements where it is made, which is `[dynamic]Int` as the value or
        // nothing at all, and no room: its address, its number of elements and its room are 0.
        bool is_empty = (declared == value && wasm_node_is_type(builder, declared)) ||
                        (builder->nodes[value].node_type == AST_NODE_TYPE_ARRAY_LITERAL &&
                         wasm_type_of_node(builder, builder->nodes[value].first_child).kind ==
                             WASM_VALUE_TYPE_DYNAMIC);
        if (not is_empty) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_INITIALIZER_INVALID,
                             builder->nodes[variable].payload.variable_definition.name);
        }
        wasm_default_write(builder, variable_type);
        wasm_variable_store(builder, procedure, variable);
        for (size_t i = 2; i < 4 && wasm_variable_is_in_memory(builder, variable); i += 1) {
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET,
                                         wasm_scratch_local_index(builder, procedure,
                                                                  WASM_SCRATCH_FRAME));
            wasm_write_i32_const(&builder->writer, 0);
            wasm_write_memory_instruction(
                &builder->writer, WASM_OPCODE_I32_STORE,
                wasm_variable_frame_offset(builder, procedure, variable) +
                    i * WASM_ELEMENT_SIZE_BYTES);
        }
        return true;
    }
    if (declared == value && wasm_node_is_type(builder, declared)) {
        // The check of the variables rejected an array without a value.
        wasm_default_write(builder, variable_type);
    } else {
        if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
            return false;
        }

        // The value was written, so every name in it is known. It must be of the type of the
        // variable, which is the type that was written when the definition has one, and deduced
        // otherwise.
        if (not wasm_expression_is_accepted(builder, variable_type, value)) {
            Str name = builder->nodes[variable].payload.variable_definition.name;
            return wasm_fail(builder, WASM_BUILD_STATUS_VARIABLE_TYPE_MISMATCH, name);
        }

        // An array whose type gives the length must have exactly that many elements.
        if (variable_type.kind == WASM_VALUE_TYPE_ARRAY &&
            builder->nodes[declared].node_type == AST_NODE_TYPE_ARRAY_TYPE &&
            builder->nodes[declared].payload.array_type.length_kind == AST_ARRAY_LENGTH_FIXED &&
            (size_t)builder->nodes[declared].payload.array_type.length !=
                wasm_array_length(builder, value)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_LENGTH_MISMATCH,
                             wasm_type_subject(builder, declared));
        }

        // A slice is given an array by viewing all of its elements.
        if (variable_type.kind == WASM_VALUE_TYPE_SLICE) {
            wasm_array_decay(builder, value);
        }
    }

    wasm_variable_store(builder, procedure, variable);
    return true;
}

/**
 * Stores the value that is on the stack in `variable`, whose type is known: in the frame when its
 * address is taken, where the address points to, and in its locals otherwise.
 */
static void wasm_variable_store(Wasm_Builder *builder, Ast_Node_Index procedure,
                                Ast_Node_Index variable) {
    assert(variable < builder->node_count);

    Wasm_Type variable_type = wasm_variable_type(builder, variable);
    if (wasm_variable_is_in_memory(builder, variable)) {
        wasm_slots_store(builder, procedure, variable_type,
                         wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME),
                         wasm_variable_frame_offset(builder, procedure, variable));
        return;
    }

    wasm_slots_set(builder, variable_type, WASM_OPCODE_LOCAL_SET,
                   wasm_variable_local_index(builder, procedure, variable));
}

/**
 * Returns whether `value` is a call that gives several values.
 */
static bool wasm_call_gives_several(Wasm_Builder *builder, Ast_Node_Index value) {
    assert(value < builder->node_count);

    if (builder->nodes[value].node_type != AST_NODE_TYPE_CALL) {
        return false;
    }
    if (wasm_call_gives_built_in_pair(builder, value)) {
        return true;
    }
    if (wasm_call_is_built_in(builder, value)) {
        return false;
    }
    Ast_Node_Index callee = wasm_call_signature(builder, value);
    return callee != AST_NODE_INDEX_NONE &&
           ast_procedure_return_count(&builder->nodes[callee]) > 1;
}

/**
 * Takes the four values of a dynamic array from the stack and stores them in `variable`, which
 * `wasm_variable_is_made` says is kept whole in the frame.
 */
static void wasm_dynamic_store(Wasm_Builder *builder, Ast_Node_Index procedure,
                               Ast_Node_Index variable) {
    // The fourth and the third value are on top of the two of the array.
    size_t held = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
    for (size_t i = WASM_DYNAMIC_SLOT_COUNT - 1; i >= 2; i -= 1) {
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, held);
        wasm_write_local_instruction(
            &builder->writer, WASM_OPCODE_LOCAL_GET,
            wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME));
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, held);
        wasm_write_memory_instruction(&builder->writer, WASM_OPCODE_I32_STORE,
                                      wasm_variable_frame_offset(builder, procedure, variable) +
                                          i * WASM_ELEMENT_SIZE_BYTES);
    }
    wasm_variable_store(builder, procedure, variable);
}

/**
 * Writes the definition of several names, `first, second := call(...)`, whose first name is
 * `leader`: the call leaves its values on the stack in the order of the names, so the last name is
 * stored first. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_results(Wasm_Builder *builder, Ast_Node_Index definition,
                                                 Ast_Node_Index leader) {
    assert(leader < builder->node_count);
    assert(builder->nodes[leader].result_count > 0);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index call = builder->nodes[leader].last_child;
    Str name = builder->nodes[leader].payload.variable_definition.name;
    size_t result_count = builder->nodes[leader].result_count;

    // The call must be of a procedure that returns as many values as there are names, or of a
    // built-in procedure that returns two, such as `try_str_to_int`.
    Ast_Node_Index callee = AST_NODE_INDEX_NONE;
    bool is_built_in_pair = builder->nodes[call].node_type == AST_NODE_TYPE_CALL &&
                            wasm_call_gives_built_in_pair(builder, call);
    if (builder->nodes[call].node_type == AST_NODE_TYPE_CALL &&
        not wasm_call_is_built_in(builder, call)) {
        callee = wasm_call_signature(builder, call);
    }
    if (is_built_in_pair ? result_count != 2
                         : (callee == AST_NODE_INDEX_NONE ||
                            ast_procedure_return_count(&builder->nodes[callee]) !=
                                result_count)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_RESULT_COUNT_MISMATCH,
                         builder->nodes[call].node_type == AST_NODE_TYPE_CALL
                             ? builder->nodes[call].payload.call.name
                             : name);
    }
    if (not wasm_build_code_section_body_expression(builder, definition, call, false)) {
        return false;
    }

    // The names after the first are the definitions at the end of the group, which is where the
    // parser made them, so the last one is the last node before the next statement.
    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    for (size_t position = result_count; position > 0; position -= 1) {
        Ast_Node_Index variable = leader;
        if (position > 1) {
            for (Ast_Node_Index node = leader + 1; node < end; node += 1) {
                if (builder->nodes[node].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
                    builder->nodes[node].result_index == position - 1 &&
                    ast_variable_leader(builder->nodes, node) == leader) {
                    variable = node;
                    break;
                }
            }
            assert(variable != leader);
        }
        if (wasm_variable_type(builder, variable).kind == WASM_VALUE_TYPE_DYNAMIC) {
            wasm_dynamic_store(builder, procedure, variable);
        } else {
            wasm_variable_store(builder, procedure, variable);
        }
    }
    return true;
}

/**
 * Checks the type of every variable of `procedure`, also the ones in its blocks, so that what
 * comes after can ask for the type of a variable and assume that it is known. A variable has the
 * type that its definition gives, or else the type of its value. A variable of an array type
 * must be given an array literal, and a for statement that goes through elements must have an
 * array or an array slice to go through. A match statement is checked too, see
 * `wasm_match_check`, because its subject has locals. Returns false after it recorded an error.
 */
static bool wasm_variables_check(Wasm_Builder *builder, Ast_Node_Index definition,
                                 Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);
    assert(builder->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    for (Ast_Node_Index statement = procedure + 1; statement < end; statement += 1) {
        Ast_Node const *statement_node = &builder->nodes[statement];

        // The subject of a match has locals like a variable, so its type has to be known too.
        if (statement_node->node_type == AST_NODE_TYPE_MATCH_STATEMENT &&
            not wasm_match_check(builder, definition, statement)) {
            return false;
        }

        if (statement_node->node_type == AST_NODE_TYPE_FOR_STATEMENT &&
            wasm_for_is_each(builder, statement)) {
            Ast_Node_Index elements = statement_node->first_child;
            Wasm_Type sequence = wasm_expression_type(builder, elements);
            if (sequence.kind == WASM_VALUE_TYPE_NONE) {
                return wasm_expression_fail(builder, definition, elements);
            }
            if (sequence.kind != WASM_VALUE_TYPE_STR && not wasm_type_is_sequence(sequence)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                                 wasm_expression_subject(builder, definition, elements));
            }
        }

        // An assignment and a definition with a type have one name, so they cannot take several
        // values.
        Ast_Node_Index single = AST_NODE_INDEX_NONE;
        if (ast_node_type_is_assignment(statement_node->node_type)) {
            single = builder->nodes[statement_node->first_child].next_sibling;
        } else if (statement_node->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
                   statement_node->result_index == 0 && statement_node->result_count == 0 &&
                   wasm_node_is_type(builder, statement_node->first_child) &&
                   statement_node->first_child != statement_node->last_child) {
            single = statement_node->last_child;
        }
        if (single != AST_NODE_INDEX_NONE && wasm_call_gives_several(builder, single)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_RESULT_COUNT_MISMATCH,
                             builder->nodes[single].payload.call.name);
        }

        if (statement_node->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
            statement_node->result_index > 0) {
            // A name after the first of several has the type of the value of the call at its
            // place, which must be one that the target has. The number of values is checked
            // where the definition is written.
            if (wasm_variable_type(builder, statement).kind == WASM_VALUE_TYPE_NONE) {
                Ast_Node_Index leader = ast_variable_leader(builder->nodes, statement);
                Ast_Node_Index call = builder->nodes[leader].last_child;
                return wasm_fail(builder, WASM_BUILD_STATUS_RESULT_COUNT_MISMATCH,
                                 builder->nodes[call].node_type == AST_NODE_TYPE_CALL
                                     ? builder->nodes[call].payload.call.name
                                     : builder->nodes[leader].payload.variable_definition.name);
            }
            continue;
        }

        if (statement_node->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION) {
            Ast_Node_Index first = statement_node->first_child;
            Ast_Node_Index value = statement_node->last_child;
            // A definition with a type can leave out the value, and then the type is the only
            // child.
            bool has_value = not wasm_node_is_type(builder, first) || first != value;

            if (wasm_node_is_type(builder, first)) {
                if (wasm_type_of_node(builder, first).kind == WASM_VALUE_TYPE_NONE) {
                    return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                                     wasm_type_subject(builder, first));
                }
            } else if (wasm_variable_type(builder, statement).kind == WASM_VALUE_TYPE_NONE) {
                // A call that returns several values needs a name for each of them.
                if (builder->nodes[value].node_type == AST_NODE_TYPE_CALL &&
                    (statement_node->result_count > 0 ||
                     wasm_call_gives_several(builder, value))) {
                    return wasm_fail(builder, WASM_BUILD_STATUS_RESULT_COUNT_MISMATCH,
                                     builder->nodes[value].payload.call.name);
                }
                return wasm_expression_fail(builder, definition, value);
            }

            // The elements of an array are put in the frame of the procedure by the array literal
            // that makes them, so an array variable is made by one, and is not a copy of another.
            // The exception is the members of an enum, which are in the data of the module and are
            // not copied: the variable holds the address of them.
            if (wasm_variable_type(builder, statement).kind == WASM_VALUE_TYPE_ARRAY &&
                (not has_value ||
                 (builder->nodes[value].node_type != AST_NODE_TYPE_ARRAY_LITERAL &&
                  not wasm_cast_is_array(builder, value) &&
                  not wasm_type_info_access_is(builder, value)))) {
                return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_INITIALIZER_INVALID,
                                 statement_node->payload.variable_definition.name);
            }

            // `nil` is a pointer of any type, so it does not say the type of a variable. The same
            // is true of the member of an enum that is written without the enum.
            if (wasm_variable_type(builder, statement).kind == WASM_VALUE_TYPE_NIL) {
                return wasm_fail(builder, WASM_BUILD_STATUS_NIL_TYPE_UNKNOWN,
                                 statement_node->payload.variable_definition.name);
            }
            if (wasm_variable_type(builder, statement).kind == WASM_VALUE_TYPE_ENUM_LITERAL) {
                return wasm_fail(builder, WASM_BUILD_STATUS_ENUM_TYPE_UNKNOWN,
                                 builder->nodes[value].payload.enum_literal.name);
            }

            // There is no pointer to an array or to an array slice, and a variable in the frame is
            // one that has a pointer to it. An array already is the address of its elements. A
            // dynamic array has its address taken by `append`, which is no pointer.
            Wasm_Type variable_type = wasm_variable_type(builder, statement);
            if (wasm_variable_is_in_memory(builder, statement) &&
                variable_type.kind != WASM_VALUE_TYPE_DYNAMIC &&
                not wasm_variable_is_append_target(builder, procedure, statement) &&
                wasm_type_pointer_to(variable_type).kind == WASM_VALUE_TYPE_NONE) {
                return wasm_fail(builder, WASM_BUILD_STATUS_ADDRESS_INVALID,
                                 statement_node->payload.variable_definition.name);
            }
        }
    }

    // Every array literal has its place in the frame, which must fit in the stack. Each element is
    // a node, so this takes a source that is far larger than the buffers of the compiler allow.
    if (wasm_frame_size_bytes(builder, procedure) > WASM_STACK_SIZE_BYTES) {
        return wasm_fail(builder, WASM_BUILD_STATUS_OUTPUT_TOO_LARGE, STR_EMPTY);
    }

    return true;
}

/**
 * Records the error for the expression `expression`, which has no type that the target has, and
 * returns false. What is wrong depends on what the expression is: a call of a procedure that
 * returns nothing, a name that is a procedure or a struct, a field that is not there, a struct that
 * is not defined, or something that is indexed and is not an array.
 */
static bool wasm_expression_fail(Wasm_Builder *builder, Ast_Node_Index definition,
                                 Ast_Node_Index expression) {
    assert(expression < builder->node_count);

    Ast_Node const *node = &builder->nodes[expression];
    if (node->node_type == AST_NODE_TYPE_CALL) {
        // A built-in procedure has no signature, and its arguments say what is wrong, such as a
        // type that `make` does not make, or else it is one that gives nothing, such as `destroy`.
        if (wasm_call_is_built_in(builder, expression)) {
            if (not wasm_build_code_section_body_call(builder, expression, false)) {
                return false;
            }
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_RESULT_MISSING,
                             node->payload.call.name);
        }
        if (wasm_call_signature(builder, expression) == AST_NODE_INDEX_NONE) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_TARGET_NOT_PROCEDURE,
                             node->payload.call.name);
        }
        return wasm_fail(builder, WASM_BUILD_STATUS_CALL_RESULT_MISSING, node->payload.call.name);
    }
    if (node->node_type == AST_NODE_TYPE_IDENTIFIER) {
        return wasm_fail(builder, WASM_BUILD_STATUS_IDENTIFIER_NOT_VALUE,
                         node->payload.identifier.name);
    }
    if (node->node_type == AST_NODE_TYPE_TYPE_INFO_OF) {
        return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_INFO_MISPLACED,
                         wasm_type_subject(builder, node->first_child));
    }
    if (wasm_type_info_access_is(builder, expression)) {
        // The type or the field is wrong, which this reports, or else the expression has a type.
        if (not wasm_type_info_check(builder, expression)) {
            return false;
        }
    }
    if (node->node_type == AST_NODE_TYPE_FIELD_ACCESS) {
        Wasm_Field_Path path = wasm_field_path(builder, expression);
        if (path.status != WASM_BUILD_STATUS_OK) {
            return wasm_fail(builder, path.status, path.subject);
        }
    }
    if (node->node_type == AST_NODE_TYPE_STRUCT_LITERAL &&
        node->payload.struct_literal.name.bytes != NULL) {
        return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                         node->payload.struct_literal.name);
    }
    if (node->node_type == AST_NODE_TYPE_SUBSCRIPT || node->node_type == AST_NODE_TYPE_SLICE) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                         wasm_expression_subject(builder, definition, expression));
    }
    if (node->node_type == AST_NODE_TYPE_DEREFERENCE) {
        return wasm_fail(builder, WASM_BUILD_STATUS_POINTER_EXPECTED,
                         wasm_expression_subject(builder, definition, expression));
    }
    if (node->node_type == AST_NODE_TYPE_ADDRESS_OF) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ADDRESS_INVALID,
                         wasm_expression_subject(builder, definition, expression));
    }

    return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                     wasm_expression_subject(builder, definition, expression));
}

/**
 * Writes the locals of the variables of `procedure`, which come after the parameters: a count of
 * groups, and for each variable the number of locals it takes and their type, where neighbors of
 * one type are one group. The variables of the blocks are included, in the order of the source: a
 * variable has its own local, also when another variable in another block has the same name. The
 * types must have been checked by `wasm_variables_check`. A procedure that uses arrays has the
 * locals of `Wasm_Scratch` after the variables.
 */
static void wasm_variables_write_locals(Wasm_Builder *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);

    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);

    bool uses_arrays = wasm_procedure_uses_arrays(builder, procedure);
    size_t group_count = 0;
    for (Ast_Node_Index statement = procedure + 1; statement < end; statement += 1) {
        if (wasm_variable_is_in_memory(builder, statement)) {
            // A variable in the frame is in memory, and has no locals.
            continue;
        }
        if (builder->nodes[statement].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION) {
            group_count += wasm_type_group_count(builder, wasm_variable_type(builder, statement));
        } else if (builder->nodes[statement].node_type == AST_NODE_TYPE_FOR_STATEMENT) {
            if (wasm_for_is_each(builder, statement)) {
                // The iterator, and then the address of the next element and the address after
                // the last one.
                Wasm_Type element = wasm_variable_type(builder, statement);
                group_count += wasm_type_group_count(builder, element) + 1;
            } else {
                group_count += 1;
            }
        } else if (builder->nodes[statement].node_type == AST_NODE_TYPE_MATCH_STATEMENT) {
            // The four more locals of a `Str` are a group of their own.
            Wasm_Type subject = wasm_match_subject_type(builder, statement);
            group_count += wasm_type_group_count(builder, subject);
            if (subject.kind == WASM_VALUE_TYPE_STR) {
                group_count += 1;
            }
        }
    }
    if (uses_arrays) {
        group_count += 4;
    }
    wasm_write_unsigned(&builder->writer, group_count);

    for (Ast_Node_Index statement = procedure + 1; statement < end; statement += 1) {
        if (wasm_variable_is_in_memory(builder, statement)) {
            continue;
        }
        if (builder->nodes[statement].node_type == AST_NODE_TYPE_FOR_STATEMENT) {
            if (wasm_for_is_each(builder, statement)) {
                wasm_write_type_groups(builder, wasm_variable_type(builder, statement));
                wasm_write_unsigned(&builder->writer, 2);
                wasm_write_byte(&builder->writer, WASM_TYPE_I32);
            } else {
                // The iterator and the end of the range, which are both `Int`.
                wasm_write_unsigned(&builder->writer, 2);
                wasm_write_byte(&builder->writer, WASM_TYPE_I64);
            }
        } else if (builder->nodes[statement].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION) {
            wasm_write_type_groups(builder, wasm_variable_type(builder, statement));
        } else if (builder->nodes[statement].node_type == AST_NODE_TYPE_MATCH_STATEMENT) {
            Wasm_Type subject = wasm_match_subject_type(builder, statement);
            wasm_write_type_groups(builder, subject);
            if (subject.kind == WASM_VALUE_TYPE_STR) {
                wasm_write_unsigned(&builder->writer, 4);
                wasm_write_byte(&builder->writer, WASM_TYPE_I32);
            }
        }
    }

    // The order of `Wasm_Scratch`: three 64-bit locals, seven 32-bit ones, a 32-bit float and a
    // 64-bit float.
    if (uses_arrays) {
        wasm_write_unsigned(&builder->writer, 3);
        wasm_write_byte(&builder->writer, WASM_TYPE_I64);
        wasm_write_unsigned(&builder->writer, 7);
        wasm_write_byte(&builder->writer, WASM_TYPE_I32);
        wasm_write_unsigned(&builder->writer, 1);
        wasm_write_byte(&builder->writer, WASM_TYPE_F32);
        wasm_write_unsigned(&builder->writer, 1);
        wasm_write_byte(&builder->writer, WASM_TYPE_F64);
    }
}

/**
 * Returns the type of `variable`: the one its definition gives, or else the type of its value. A
 * name as the value has the type of what it stands for, so the search follows a chain of variables
 * that were defined from each other, which ends because a variable can only use the ones above
 * it. The iterator of a for statement is an `Int`, or an element of what the statement goes
 * through. Returns a type of the kind `WASM_VALUE_TYPE_NONE` when the type is not one that the
 * target has, or the value is a procedure.
 */
static Wasm_Type wasm_variable_type(Wasm_Builder const *builder, Ast_Node_Index variable) {
    assert(variable < builder->node_count);
    assert(builder->nodes[variable].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION ||
           builder->nodes[variable].node_type == AST_NODE_TYPE_FOR_STATEMENT);

    Ast_Node_Index current = variable;
    // Each step goes to a variable above, so there are fewer steps than nodes.
    for (size_t i = 0; i < builder->node_count; i += 1) {
        Ast_Node const *current_node = &builder->nodes[current];
        if (current_node->node_type == AST_NODE_TYPE_FOR_STATEMENT) {
            Ast_Node_Index first = current_node->first_child;
            if (builder->nodes[first].node_type == AST_NODE_TYPE_RANGE) {
                // The iterator counts numbers.
                return wasm_type_make(WASM_VALUE_TYPE_INT);
            }
            Wasm_Type sequence = wasm_expression_type(builder, first);
            // A string is gone through by the character, which is a `Rune`.
            if (sequence.kind == WASM_VALUE_TYPE_STR) {
                return wasm_type_make(WASM_VALUE_TYPE_RUNE);
            }
            if (not wasm_type_is_sequence(sequence)) {
                return wasm_type_make(WASM_VALUE_TYPE_NONE);
            }
            return wasm_type_element(sequence);
        }
        // A name of the definition of several gets the type of the value of the call at its place.
        if (current_node->result_count > 0 || current_node->result_index > 0) {
            Ast_Node_Index leader = current;
            if (current_node->result_index > 0) {
                leader = ast_variable_leader(builder->nodes, current);
            }
            return wasm_call_result_type(builder, builder->nodes[leader].last_child,
                                         current_node->result_index);
        }
        if (wasm_node_is_type(builder, current_node->first_child)) {
            return wasm_type_of_node(builder, current_node->first_child);
        }

        Ast_Node_Index value = current_node->last_child;
        Ast_Node const *value_node = &builder->nodes[value];
        if (value_node->node_type != AST_NODE_TYPE_IDENTIFIER) {
            return wasm_expression_type(builder, value);
        }

        Semantic_Binding binding = builder->bindings[value];
        if (binding.kind != SEMANTIC_BINDING_KIND_VARIABLE) {
            return wasm_binding_value_type(builder, binding);
        }
        current = binding.target;
    }

    // Unreachable: a chain of variables is shorter than the number of nodes.
    assert(false);
    return wasm_type_make(WASM_VALUE_TYPE_NONE);
}

/**
 * Returns the index of the first local that holds `variable`. The locals of a function are its
 * parameters, then its variables, in the order of the source, so that is the number of locals of
 * the parameters and of the variables above it, also the ones in blocks. The types of the
 * parameters and variables must be known.
 */
static size_t wasm_variable_local_index(Wasm_Builder const *builder, Ast_Node_Index procedure,
                                        Ast_Node_Index variable) {
    assert(procedure < builder->node_count);
    assert(variable < builder->node_count);
    assert(variable > procedure);

    size_t local_index = wasm_parameter_slot_count(builder, procedure);
    for (Ast_Node_Index statement = procedure + 1; statement < variable; statement += 1) {
        if (wasm_node_has_locals(builder->nodes[statement].node_type)) {
            local_index += wasm_variable_slot_count(builder, statement);
        }
    }

    assert(wasm_node_has_locals(builder->nodes[variable].node_type));
    // A variable in the frame has no local.
    assert(not wasm_variable_is_in_memory(builder, variable));
    return local_index;
}

/**
 * Returns the type of the value of `expression`. The expression must have been written already,
 * so that every name in it is known to have a value. Only the root matters: an arithmetic
 * operation is an `Int` and a comparison or a logical operation is a `Bool`, because their operands
 * were checked, as they were written. The type has the kind `WASM_VALUE_TYPE_NONE` when the
 * expression has no value, such as a call of a procedure that returns nothing, a name that is a
 * procedure, a field that the struct does not have or a struct literal of a struct that is not
 * defined. A struct literal that has no name gets its type from the field that it is the value of,
 * so it has none here.
 */
static Wasm_Type wasm_expression_type(Wasm_Builder const *builder, Ast_Node_Index expression) {
    assert(expression < builder->node_count);

    // A constant is of its own type, and an untyped one of the type that it has where nothing else
    // says. Where something else is wanted, `wasm_value_is_accepted` decides whether it fits.
    if (wasm_is_constant(builder, expression)) {
        return wasm_constant_type(builder->constants[expression].type);
    }

    Ast_Node const *node = &builder->nodes[expression];
    switch (node->node_type) {
    case AST_NODE_TYPE_ADDITION:
    case AST_NODE_TYPE_DIVISION:
    case AST_NODE_TYPE_MODULO:
    case AST_NODE_TYPE_REMAINDER:
    case AST_NODE_TYPE_MULTIPLICATION:
    case AST_NODE_TYPE_SUBTRACTION:
        return wasm_arithmetic_type(builder, expression);
    case AST_NODE_TYPE_BITWISE_XOR:
    case AST_NODE_TYPE_BITWISE_AND:
    case AST_NODE_TYPE_BITWISE_AND_NOT:
    case AST_NODE_TYPE_BITWISE_OR:
        return wasm_bitwise_type(builder, expression);
    case AST_NODE_TYPE_SHIFT_LEFT:
    case AST_NODE_TYPE_SHIFT_RIGHT:
        return wasm_shift_type(builder, expression);
    case AST_NODE_TYPE_FLOAT_LITERAL:
        return wasm_type_make(WASM_VALUE_TYPE_F64);
    case AST_NODE_TYPE_RUNE_LITERAL:
        return wasm_type_make(WASM_VALUE_TYPE_RUNE);
    case AST_NODE_TYPE_INTEGER_LITERAL:
        return wasm_type_make(WASM_VALUE_TYPE_INT);
    case AST_NODE_TYPE_IDENTIFIER:
        return wasm_binding_value_type(builder, builder->bindings[expression]);
    case AST_NODE_TYPE_CAST:
    case AST_NODE_TYPE_TRANSMUTE:
        // The type that is cast to. A type that is not allowed is an error when the cast is
        // written, see `wasm_cast_is_valid`, and when the operands of a transmute are checked.
        return wasm_cast_target(builder, expression);
    case AST_NODE_TYPE_AND:
    case AST_NODE_TYPE_BOOL_LITERAL:
    case AST_NODE_TYPE_COMPARISON:
    case AST_NODE_TYPE_NOT:
    case AST_NODE_TYPE_OR:
        return wasm_type_make(WASM_VALUE_TYPE_BOOL);
    case AST_NODE_TYPE_CALL: {
        // A built-in procedure returns an `Int`, the length of an array, except `int_to_i32`,
        // which returns an `I32`, and `str_to_c_str`, which returns a `C_Str`.
        if (wasm_call_is_built_in(builder, expression)) {
            if (str_equals(builder->nodes[expression].payload.call.name,
                           STR("last_element_of"))) {
                if (node->first_child == AST_NODE_INDEX_NONE) {
                    return wasm_type_make(WASM_VALUE_TYPE_NONE);
                }
                Wasm_Type sequence = wasm_expression_type(builder, node->first_child);
                if (not wasm_type_is_sequence(sequence)) {
                    return wasm_type_make(WASM_VALUE_TYPE_NONE);
                }
                return wasm_type_element(sequence);
            }
            if (str_equals(builder->nodes[expression].payload.call.name, STR("bytes_to_str"))) {
                return wasm_type_make(WASM_VALUE_TYPE_STR);
            }
            Constant_Type converted = CONSTANT_TYPE_INT;
            if (constant_int_conversion_find(builder->nodes[expression].payload.call.name,
                                             &converted)) {
                return wasm_converted_type(converted);
            }
            if (str_equals(builder->nodes[expression].payload.call.name, STR("str_to_c_str"))) {
                return wasm_type_make(WASM_VALUE_TYPE_C_STR);
            }
            // `try_str_to_int` and its like give two values, so one is not a value of one type, as
            // a procedure that returns two is not, and the definition of two names reads its types,
            // see `wasm_call_result_type`.
            if (wasm_call_gives_built_in_pair(builder, expression)) {
                return wasm_type_make(WASM_VALUE_TYPE_NONE);
            }
            // `make` gives an array slice of the type that it is given, which must be one, and
            // `destroy` gives nothing.
            if (wasm_call_is_make(builder, expression)) {
                if (node->first_child == AST_NODE_INDEX_NONE) {
                    return wasm_type_make(WASM_VALUE_TYPE_NONE);
                }
                Wasm_Type made = wasm_type_of_node(builder, node->first_child);
                if (made.kind != WASM_VALUE_TYPE_SLICE && made.kind != WASM_VALUE_TYPE_DYNAMIC) {
                    return wasm_type_make(WASM_VALUE_TYPE_NONE);
                }
                return made;
            }
            if (wasm_call_is_destroy(builder, expression)) {
                return wasm_type_make(WASM_VALUE_TYPE_NONE);
            }
            return wasm_type_make(WASM_VALUE_TYPE_INT);
        }
        // The type of what the procedure returns, which is none for a procedure without a result,
        // and for a name that is not a pointer to a procedure, which is an error found later.
        Ast_Node_Index callee = wasm_call_signature(builder, expression);
        if (callee == AST_NODE_INDEX_NONE) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
        // A call that returns several values is not a value of one type, so it is not one where
        // a value is wanted. The definition of several names reads its types, see
        // `wasm_call_result_type`.
        if (ast_procedure_return_count(&builder->nodes[callee]) != 1) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
        return wasm_signature_return_type(builder, callee, 0);
    }
    case AST_NODE_TYPE_CONCATENATION:
    case AST_NODE_TYPE_STRING_LITERAL:
        return wasm_type_make(WASM_VALUE_TYPE_STR);
    case AST_NODE_TYPE_NIL_LITERAL:
        return wasm_type_make(WASM_VALUE_TYPE_NIL);
    case AST_NODE_TYPE_ADDRESS_OF:
        // A pointer to the operand, if the operand is something that can be pointed to.
        return wasm_type_pointer_to(wasm_expression_type(builder, node->first_child));
    case AST_NODE_TYPE_ARRAY_LITERAL:
        return wasm_type_of_node(builder, node->first_child);
    case AST_NODE_TYPE_DEREFERENCE: {
        Wasm_Type pointer = wasm_expression_type(builder, node->first_child);
        if (pointer.kind != WASM_VALUE_TYPE_POINTER) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
        return wasm_type_pointee(pointer);
    }
    case AST_NODE_TYPE_FIELD_ACCESS: {
        if (wasm_type_info_access_is(builder, expression)) {
            return wasm_type_info_type(builder, expression);
        }
        // `Color.RED` is a member of an enum, and any other access is a field.
        Ast_Node_Index enum_node = wasm_enum_of_access(builder, expression);
        if (enum_node != AST_NODE_INDEX_NONE) {
            Wasm_Type member = wasm_type_make(WASM_VALUE_TYPE_ENUM);
            member.definition = enum_node;
            return member;
        }
        return wasm_field_path(builder, expression).type;
    }
    case AST_NODE_TYPE_ENUM_LITERAL:
        return wasm_type_make(WASM_VALUE_TYPE_ENUM_LITERAL);
    case AST_NODE_TYPE_SLICE: {
        Wasm_Type slice = wasm_expression_type(builder, node->first_child);
        // A slice of a string is a string.
        if (slice.kind == WASM_VALUE_TYPE_STR) {
            return slice;
        }
        if (not wasm_type_is_sequence(slice)) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
        slice.kind = WASM_VALUE_TYPE_SLICE;
        return slice;
    }
    case AST_NODE_TYPE_STRUCT_LITERAL: {
        if (node->payload.struct_literal.name.bytes == NULL) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
        return wasm_type_of_name(builder, node->payload.struct_literal.name);
    }
    case AST_NODE_TYPE_SUBSCRIPT: {
        Wasm_Type sequence = wasm_expression_type(builder, node->first_child);
        // A string is subscripted by the character, which is a `Rune`.
        if (sequence.kind == WASM_VALUE_TYPE_STR) {
            return wasm_type_make(WASM_VALUE_TYPE_RUNE);
        }
        if (not wasm_type_is_sequence(sequence)) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
        return wasm_type_element(sequence);
    }
    case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
    case AST_NODE_TYPE_ARRAY_TYPE:
    case AST_NODE_TYPE_ASSIGNMENT:
    case AST_NODE_TYPE_ATTRIBUTE:
    case AST_NODE_TYPE_ATTRIBUTE_TYPE:
    case AST_NODE_TYPE_ATTRIBUTE_USE:
    case AST_NODE_TYPE_BLOCK:
    case AST_NODE_TYPE_CALL_STATEMENT:
    case AST_NODE_TYPE_CONSTANT_DEFINITION:
    case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
    case AST_NODE_TYPE_ENUM_MEMBER:
    case AST_NODE_TYPE_ENUM_TYPE:
    case AST_NODE_TYPE_BREAK_STATEMENT:
    case AST_NODE_TYPE_CONTINUE_STATEMENT:
    case AST_NODE_TYPE_DEFER_STATEMENT:
    case AST_NODE_TYPE_FIELD:
    case AST_NODE_TYPE_FIELD_INITIALIZER:
    case AST_NODE_TYPE_FOR_STATEMENT:
    case AST_NODE_TYPE_FOREIGN_BODY:
    case AST_NODE_TYPE_FOREIGN_IMPORT:
    case AST_NODE_TYPE_LINK_NAME:
    case AST_NODE_TYPE_IMPORT:
    case AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION:
    case AST_NODE_TYPE_IF_STATEMENT:
    case AST_NODE_TYPE_LABEL:
    case AST_NODE_TYPE_LABELED_STATEMENT:
    case AST_NODE_TYPE_LOOP_STATEMENT:
    case AST_NODE_TYPE_MATCH_CASE:
    case AST_NODE_TYPE_MATCH_STATEMENT:
    case AST_NODE_TYPE_MODULE:
    case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
    case AST_NODE_TYPE_NAMED_ARGUMENT:
    case AST_NODE_TYPE_PARAMETER:
    case AST_NODE_TYPE_POINTER_TYPE:
    case AST_NODE_TYPE_PROCEDURE:
    case AST_NODE_TYPE_PROCEDURE_GROUP:
    case AST_NODE_TYPE_PROCEDURE_TYPE:
    case AST_NODE_TYPE_RANGE:
    case AST_NODE_TYPE_RETURN_STATEMENT:
    case AST_NODE_TYPE_SCOPE_STATEMENT:
    case AST_NODE_TYPE_STRUCT_TYPE:
    case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
    case AST_NODE_TYPE_TYPE_NAME:
    case AST_NODE_TYPE_MEMBER_ACCESS:
    case AST_NODE_TYPE_TYPE_OF:
    case AST_NODE_TYPE_UNION_CASE:
    case AST_NODE_TYPE_UNION_MATCH:
    case AST_NODE_TYPE_VARIABLE_DEFINITION:
        // None of these is part of an expression.
        assert(false);
        break;
    case AST_NODE_TYPE_TYPE_INFO_OF:
        // The information is a struct object that only exists at compile time, so it has no type
        // that a variable can have. Its fields are the values, see `wasm_type_info_type`.
        break;
    }

    return wasm_type_make(WASM_VALUE_TYPE_NONE);
}

/**
 * Returns the type of the arithmetic `operation`, `+`, `-`, `*` or `/`, which is the type of its
 * operands: a float type when an operand is one, and `Int` otherwise, which the check of the
 * operands then finds wrong when they are not. An untyped operand is of the type of the other
 * one, so the type is the one of the left operand unless that is a constant and the right operand
 * is not.
 */
static Wasm_Type wasm_arithmetic_type(Wasm_Builder const *builder, Ast_Node_Index operation) {
    assert(operation < builder->node_count);

    Ast_Node_Index left = builder->nodes[operation].first_child;
    Ast_Node_Index right = builder->nodes[operation].last_child;
    if (wasm_is_constant(builder, left) && not wasm_is_constant(builder, right)) {
        Wasm_Type right_type = wasm_expression_type(builder, right);
        if (wasm_type_is_float(right_type) || right_type.kind == WASM_VALUE_TYPE_I32 ||
            right_type.kind == WASM_VALUE_TYPE_I64 || right_type.kind == WASM_VALUE_TYPE_U32 ||
            right_type.kind == WASM_VALUE_TYPE_U64) {
            return right_type;
        }
    }
    Wasm_Type left_type = wasm_expression_type(builder, left);
    if (wasm_type_is_float(left_type) || left_type.kind == WASM_VALUE_TYPE_I32 ||
        left_type.kind == WASM_VALUE_TYPE_I64 || left_type.kind == WASM_VALUE_TYPE_U32 ||
        left_type.kind == WASM_VALUE_TYPE_U64) {
        return left_type;
    }
    return wasm_type_make(WASM_VALUE_TYPE_INT);
}

/**
 * Returns the type of the bitwise `operation`, which is the type of its operands: an integer or an
 * enum, and `Int` otherwise, which the check of the operands then finds wrong when they are not.
 * An untyped operand and a member of an enum that is written with a dot only take the type of the
 * other one, so the type is the one of the left operand unless that is one of them and the right
 * operand is not a constant.
 */
static Wasm_Type wasm_bitwise_type(Wasm_Builder const *builder, Ast_Node_Index operation) {
    assert(operation < builder->node_count);

    Ast_Node_Index left = builder->nodes[operation].first_child;
    Ast_Node_Index right = builder->nodes[operation].last_child;
    Ast_Node_Index typed = left;
    bool is_left_untyped = wasm_is_constant(builder, left) ||
                           builder->nodes[left].node_type == AST_NODE_TYPE_ENUM_LITERAL;
    if (is_left_untyped && not wasm_is_constant(builder, right)) {
        typed = right;
    }
    Wasm_Type type = wasm_expression_type(builder, typed);
    if (type.kind == WASM_VALUE_TYPE_BYTE || type.kind == WASM_VALUE_TYPE_ENUM ||
        type.kind == WASM_VALUE_TYPE_I32 || type.kind == WASM_VALUE_TYPE_I64 ||
        type.kind == WASM_VALUE_TYPE_U32 || type.kind == WASM_VALUE_TYPE_U64) {
        return type;
    }
    return wasm_type_make(WASM_VALUE_TYPE_INT);
}

/**
 * Returns the type of the shift `operation`, which is the type of the number that is shifted: an
 * integer, and `Int` otherwise, which the check of the operands then finds wrong when it is not.
 */
static Wasm_Type wasm_shift_type(Wasm_Builder const *builder, Ast_Node_Index operation) {
    assert(operation < builder->node_count);

    Wasm_Type type = wasm_expression_type(builder, builder->nodes[operation].first_child);
    if (wasm_type_is_integer(type)) {
        return type;
    }
    return wasm_type_make(WASM_VALUE_TYPE_INT);
}

/**
 * Returns whether `type` is one of the integers, `Int`, `I32`, `I64`, `U32`, `U64` or `Byte`.
 */
static bool wasm_type_is_integer(Wasm_Type type) {
    return type.kind == WASM_VALUE_TYPE_INT || type.kind == WASM_VALUE_TYPE_I32 ||
           type.kind == WASM_VALUE_TYPE_I64 || type.kind == WASM_VALUE_TYPE_U32 ||
           type.kind == WASM_VALUE_TYPE_U64 || type.kind == WASM_VALUE_TYPE_BYTE;
}

/**
 * Returns whether `type` is a float type, `F32` or `F64`.
 */
static bool wasm_type_is_float(Wasm_Type type) {
    return type.kind == WASM_VALUE_TYPE_F32 || type.kind == WASM_VALUE_TYPE_F64;
}

/**
 * Returns the float type that the comparison of the operands `left` and `right` is of, or a type of
 * the kind `WASM_VALUE_TYPE_NONE` when neither is a float. The operand that is not a constant says
 * which, and an untyped float is of that type, so `x < 0.5` is a comparison of `F32` values for an
 * `F32` named `x`. The operands that are constants have the default type, `F64`.
 */
static Wasm_Type wasm_comparison_float_type(Wasm_Builder const *builder, Ast_Node_Index left,
                                            Ast_Node_Index right) {
    Wasm_Type left_type = wasm_expression_type(builder, left);
    Wasm_Type right_type = wasm_expression_type(builder, right);
    // A `C_Int` and a `C_UInt` take an untyped float with no fraction, so a comparison with one is
    // of integers.
    bool is_left_c_integer = left_type.is_c && (left_type.kind == WASM_VALUE_TYPE_I32 ||
                                                left_type.kind == WASM_VALUE_TYPE_U32);
    bool is_right_c_integer = right_type.is_c && (right_type.kind == WASM_VALUE_TYPE_I32 ||
                                                  right_type.kind == WASM_VALUE_TYPE_U32);
    if (is_left_c_integer || is_right_c_integer) {
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }
    if (wasm_type_is_float(left_type) && not wasm_is_constant(builder, left)) {
        return left_type;
    }
    if (wasm_type_is_float(right_type) && not wasm_is_constant(builder, right)) {
        return right_type;
    }
    if (wasm_type_is_float(left_type)) {
        return left_type;
    }
    if (wasm_type_is_float(right_type)) {
        return right_type;
    }
    return wasm_type_make(WASM_VALUE_TYPE_NONE);
}

/**
 * Returns the text in the source that an error about `expression` points at: the first name or
 * string in it, which is the leftmost leaf of its tree, or the name of a call. An expression that
 * starts with a number or with `true` or `false` has no such text, so the name of the definition is
 * the closest place that the tree knows.
 */
static Str wasm_expression_subject(Wasm_Builder const *builder, Ast_Node_Index definition,
                                   Ast_Node_Index expression) {
    assert(expression < builder->node_count);
    assert(definition < builder->node_count);

    Ast_Node_Index current = expression;
    // Each step goes down one level, so there are fewer steps than nodes.
    for (size_t i = 0; i < builder->node_count; i += 1) {
        // The operand of `@` is written by the code of the operator, so it is not what
        // `wasm_expression_child_first` answers, but the text of an error is still the operand.
        if (builder->nodes[current].node_type == AST_NODE_TYPE_ADDRESS_OF) {
            current = builder->nodes[current].first_child;
            continue;
        }

        Ast_Node_Index child = wasm_expression_child_first(builder, current);
        if (child == AST_NODE_INDEX_NONE ||
            builder->nodes[current].node_type == AST_NODE_TYPE_CALL) {
            break;
        }
        current = child;
    }

    Ast_Node const *leaf = &builder->nodes[current];
    if (leaf->node_type == AST_NODE_TYPE_CALL) {
        return leaf->payload.call.name;
    }
    if (leaf->node_type == AST_NODE_TYPE_IDENTIFIER) {
        return leaf->payload.identifier.name;
    }
    if (leaf->node_type == AST_NODE_TYPE_STRING_LITERAL) {
        return leaf->payload.string_literal.text;
    }
    if (leaf->node_type == AST_NODE_TYPE_FIELD_ACCESS) {
        return leaf->payload.field_access.name;
    }
    if (leaf->node_type == AST_NODE_TYPE_STRUCT_LITERAL &&
        leaf->payload.struct_literal.name.bytes != NULL) {
        return leaf->payload.struct_literal.name;
    }
    return builder->nodes[definition].payload.constant_definition.name;
}

/**
 * Returns whether every value of `source` is a number of `target`, an integer of 32 bits or fewer:
 * a `Bool`, a `Byte`, a `Rune` or an integer, whose lowest and highest numbers are in the range of
 * the target.
 */
/**
 * Returns whether every member of the enum `source` has a number that fits the integer type
 * `target`. The members are numbered from 0 in order, so the largest number is the count of the
 * members less one, and the smallest is 0. A number of an enum is an `I64`, so a cast to `Int`,
 * `I64` or `U64` keeps it, and a cast to a type of 32 bits or fewer wraps it, which is exact when
 * the number fits.
 */
static bool wasm_enum_cast_fits(Wasm_Builder const *builder, Wasm_Type source, Wasm_Type target) {
    assert(source.kind == WASM_VALUE_TYPE_ENUM);

    int64_t highest = (int64_t)ast_enum_member_count(builder->nodes, source.definition) - 1;
    int64_t target_lowest = 0;
    int64_t target_highest = 0;
    if (target.kind == WASM_VALUE_TYPE_INT || target.kind == WASM_VALUE_TYPE_I64 ||
        target.kind == WASM_VALUE_TYPE_U64) {
        return true;
    }
    if (target.kind == WASM_VALUE_TYPE_BYTE) {
        target_highest = UINT8_MAX;
    } else if (target.kind == WASM_VALUE_TYPE_I32 || target.kind == WASM_VALUE_TYPE_U32) {
        (void)constant_type_range(wasm_integer_constant_type(target), &target_lowest,
                                  &target_highest);
    } else {
        return false;
    }
    return highest <= target_highest && 0 >= target_lowest;
}

static bool wasm_cast_fits(Wasm_Type source, Wasm_Type target) {
    int64_t lowest = 0;
    int64_t highest = 0;
    if (source.kind == WASM_VALUE_TYPE_BOOL) {
        highest = 1;
    } else if (source.kind == WASM_VALUE_TYPE_BYTE) {
        highest = UINT8_MAX;
    } else if (source.kind == WASM_VALUE_TYPE_RUNE) {
        highest = WASM_RUNE_MAX;
    } else if (source.kind == WASM_VALUE_TYPE_I32 || source.kind == WASM_VALUE_TYPE_U32) {
        (void)constant_type_range(wasm_integer_constant_type(source), &lowest, &highest);
    } else {
        return false;
    }

    int64_t target_lowest = 0;
    int64_t target_highest = 0;
    (void)constant_type_range(wasm_integer_constant_type(target), &target_lowest, &target_highest);
    return lowest >= target_lowest && highest <= target_highest;
}

/**
 * Returns whether a value of type `source` can be cast to `target`: a `Byte`, a `Bool`, an `Int`
 * or a `Rune` is cast to an `Int`, and so is a float, which drops its fraction. A `Byte` is cast to
 * a `Rune`, and a `Rune` to the array of 4 bytes of its UTF-8 encoding. A `Byte`, an `Int` or a float
 * is cast to a float, which rounds an `Int` that has more digits than the float has, and a number
 * of an `F64` that has more digits than an `F32` has.
 */
static bool wasm_cast_is_valid(Wasm_Type target, Wasm_Type source) {
    // A `Bool` and a `C_Bool` are cast to each other, and to nothing else that is a truth value.
    if (target.kind == WASM_VALUE_TYPE_BOOL) {
        return source.kind == WASM_VALUE_TYPE_BOOL && target.is_c != source.is_c;
    }
    // A `U64` is made of every integer and of a `Rune`, and not of a float.
    if (target.kind == WASM_VALUE_TYPE_U64) {
        return source.kind == WASM_VALUE_TYPE_BYTE || source.kind == WASM_VALUE_TYPE_BOOL ||
               source.kind == WASM_VALUE_TYPE_I32 || source.kind == WASM_VALUE_TYPE_I64 ||
               source.kind == WASM_VALUE_TYPE_INT || source.kind == WASM_VALUE_TYPE_RUNE ||
               source.kind == WASM_VALUE_TYPE_U32 || source.kind == WASM_VALUE_TYPE_U64;
    }
    // An integer of 32 bits or fewer holds the number of a type whose every number is one of its
    // own, and nothing else is cast to one, because it may not fit, see `int_to_i32`. A `Byte` is
    // made of a `U8` the same way.
    if (target.kind == WASM_VALUE_TYPE_I32 || target.kind == WASM_VALUE_TYPE_U32) {
        return wasm_cast_fits(source, target);
    }
    if (target.kind == WASM_VALUE_TYPE_BYTE) {
        return source.kind == WASM_VALUE_TYPE_U32 && source.narrow_bytes == 1;
    }
    // An `I64` is the same number as an `Int`, so each is cast to the other, and every integer, a
    // `Rune` and a float are cast to either.
    if (target.kind == WASM_VALUE_TYPE_INT || target.kind == WASM_VALUE_TYPE_I64) {
        return source.kind == WASM_VALUE_TYPE_BYTE || source.kind == WASM_VALUE_TYPE_BOOL ||
               source.kind == WASM_VALUE_TYPE_I32 || source.kind == WASM_VALUE_TYPE_I64 ||
               source.kind == WASM_VALUE_TYPE_INT || source.kind == WASM_VALUE_TYPE_RUNE ||
               source.kind == WASM_VALUE_TYPE_U32 || source.kind == WASM_VALUE_TYPE_U64 ||
               wasm_type_is_float(source);
    }
    // Every byte is a character of the first 256, which is a rune, and a rune is a rune.
    if (target.kind == WASM_VALUE_TYPE_RUNE) {
        return source.kind == WASM_VALUE_TYPE_BYTE || source.kind == WASM_VALUE_TYPE_RUNE;
    }
    // The 4 bytes of the UTF-8 encoding of a rune, which is as many as any rune takes.
    if (target.kind == WASM_VALUE_TYPE_ARRAY) {
        return source.kind == WASM_VALUE_TYPE_RUNE;
    }
    return wasm_type_is_float(target) &&
           (source.kind == WASM_VALUE_TYPE_BYTE || source.kind == WASM_VALUE_TYPE_I32 ||
            source.kind == WASM_VALUE_TYPE_I64 || source.kind == WASM_VALUE_TYPE_INT ||
            source.kind == WASM_VALUE_TYPE_U32 || wasm_type_is_float(source));
}

/**
 * Checks the operands of the arithmetic operation, comparison or logical operation `operation`,
 * which were written already. `and`, `or` and `not` take `Bool` values only. Arithmetic is defined
 * for `Int` and for the float types. A comparison takes two `Int` values or two floats of one type
 * with any operator, or two `Bool` values with `==` and `not=`, because a `Bool` has no order.
 * Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_operands(Wasm_Builder *builder, Ast_Node_Index definition,
                                                  Ast_Node_Index operation) {
    assert(operation < builder->node_count);

    Ast_Node const *node = &builder->nodes[operation];
    Ast_Node_Index left = node->first_child;
    Ast_Node_Index right = node->last_child;
    assert(left != AST_NODE_INDEX_NONE);

    if (node->node_type == AST_NODE_TYPE_TRANSMUTE) {
        assert(right == left);
        // A `Str` is transmuted to an array slice of `Byte`, and a pointer to a pointer of another
        // type. The values that are on the stack are the value already, the address and the number
        // of bytes or the address, so nothing is written: the result views the same memory.
        Wasm_Type target = wasm_cast_target(builder, operation);
        Wasm_Type source = wasm_expression_type(builder, left);
        bool is_bytes = source.kind == WASM_VALUE_TYPE_STR &&
                        target.kind == WASM_VALUE_TYPE_SLICE &&
                        target.element_kind == WASM_VALUE_TYPE_BYTE;
        bool is_pointer = source.kind == WASM_VALUE_TYPE_POINTER &&
                          target.kind == WASM_VALUE_TYPE_POINTER;
        if (not is_bytes && not is_pointer) {
            return wasm_fail(builder, WASM_BUILD_STATUS_TRANSMUTE_INVALID,
                             node->payload.cast.type_name);
        }
        return true;
    }
    if (node->node_type == AST_NODE_TYPE_CAST) {
        assert(right == left);
        Wasm_Type target = wasm_cast_target(builder, operation);
        Wasm_Type source = wasm_expression_type(builder, left);
        bool is_valid = source.kind == WASM_VALUE_TYPE_ENUM
                            ? wasm_enum_cast_fits(builder, source, target)
                            : wasm_cast_is_valid(target, source);
        if (not is_valid) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CAST_INVALID,
                             node->payload.cast.type_name);
        }
        return true;
    }
    if (node->node_type == AST_NODE_TYPE_NOT) {
        assert(right == left);
        if (wasm_expression_type(builder, left).kind != WASM_VALUE_TYPE_BOOL) {
            return wasm_fail(builder, WASM_BUILD_STATUS_LOGICAL_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, left));
        }
        return true;
    }
    assert(right != left);

    Wasm_Type left_type = wasm_expression_type(builder, left);
    Wasm_Type right_type = wasm_expression_type(builder, right);

    if (node->node_type == AST_NODE_TYPE_AND || node->node_type == AST_NODE_TYPE_OR) {
        if (left_type.kind != WASM_VALUE_TYPE_BOOL) {
            return wasm_fail(builder, WASM_BUILD_STATUS_LOGICAL_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, left));
        }
        if (right_type.kind != WASM_VALUE_TYPE_BOOL) {
            return wasm_fail(builder, WASM_BUILD_STATUS_LOGICAL_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    if (ast_node_type_is_shift(node->node_type)) {
        // The number is an integer of the type of the shift, and the count an integer of any type.
        if (not wasm_value_is_accepted(builder, wasm_shift_type(builder, operation), left)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_BITWISE_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_type_is_integer(wasm_expression_type(builder, right))) {
            return wasm_fail(builder, WASM_BUILD_STATUS_BITWISE_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }
    if (ast_node_type_is_bitwise(node->node_type)) {
        // Both operands are integers of the type of the operation, or members of its enum.
        Wasm_Type bits_type = wasm_bitwise_type(builder, operation);
        if (not wasm_value_is_accepted(builder, bits_type, left)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_BITWISE_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_value_is_accepted(builder, bits_type, right)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_BITWISE_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    if (node->node_type != AST_NODE_TYPE_COMPARISON) {
        // Both operands are of the type of the operation, which is `Int` or a float type. A
        // constant is accepted when it fits in it, so `x + 1.5` is an `F32` and `n + 1.5` is an
        // error.
        Wasm_Type operation_type = wasm_arithmetic_type(builder, operation);
        // A modulo and a remainder are of integers only, so floats are not what they take.
        if (not wasm_value_is_accepted(builder, operation_type, left) ||
            (ast_node_type_is_remainder(node->node_type) && wasm_type_is_float(operation_type))) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_value_is_accepted(builder, operation_type, right)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    // Floats have an order, like numbers do. The other operand is a float of the same type, or an
    // untyped float, which is one of that type there, and not an `F32` and an `F64`. A comparison
    // with not a number is false, except `not=`, as in every language that has floats.
    Wasm_Type float_type = wasm_comparison_float_type(builder, left, right);
    if (float_type.kind != WASM_VALUE_TYPE_NONE) {
        if (not wasm_value_is_accepted(builder, float_type, left)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_value_is_accepted(builder, float_type, right)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    // Runes have an order too, the one of their code points. The other operand is a `Rune`, and
    // there is no untyped number that is one. A `Byte` is compared with one that is in the ASCII
    // range below.
    bool is_byte_and_rune_constant =
        (left_type.kind == WASM_VALUE_TYPE_BYTE &&
         (wasm_is_byte_literal(builder, right) || wasm_is_typed_ascii_rune(builder, right))) ||
        (right_type.kind == WASM_VALUE_TYPE_BYTE &&
         (wasm_is_byte_literal(builder, left) || wasm_is_typed_ascii_rune(builder, left)));
    if (not is_byte_and_rune_constant &&
        (left_type.kind == WASM_VALUE_TYPE_RUNE || right_type.kind == WASM_VALUE_TYPE_RUNE)) {
        Wasm_Type rune_type = wasm_type_make(WASM_VALUE_TYPE_RUNE);
        if (not wasm_value_is_accepted(builder, rune_type, left)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_value_is_accepted(builder, rune_type, right)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    // A `U32` has an order, the unsigned one, and a `U64` one too. The other operand is of the same
    // type, or an untyped integer that fits in it, which is one there.
    if (left_type.kind == WASM_VALUE_TYPE_U32 || right_type.kind == WASM_VALUE_TYPE_U32 ||
        left_type.kind == WASM_VALUE_TYPE_U64 || right_type.kind == WASM_VALUE_TYPE_U64) {
        Wasm_Type unsigned_type = left_type;
        if (not (left_type.kind == WASM_VALUE_TYPE_U32 || left_type.kind == WASM_VALUE_TYPE_U64)) {
            unsigned_type = right_type;
        }
        if (not wasm_value_is_accepted(builder, unsigned_type, left)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_value_is_accepted(builder, unsigned_type, right)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    // An `I64` has an order, like an `Int`. The other operand is an `I64` too, or an untyped integer,
    // which is one there.
    if (left_type.kind == WASM_VALUE_TYPE_I64 || right_type.kind == WASM_VALUE_TYPE_I64) {
        Wasm_Type i64_type = wasm_type_make(WASM_VALUE_TYPE_I64);
        if (not wasm_value_is_accepted(builder, i64_type, left)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_value_is_accepted(builder, i64_type, right)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    // An `I32` has an order, the signed one. The other operand is an `I32` too, or an untyped
    // integer that fits in 32 bits, which is one there.
    // A `C_Int` is compared the same way, with its own type.
    if (left_type.kind == WASM_VALUE_TYPE_I32 || right_type.kind == WASM_VALUE_TYPE_I32) {
        Wasm_Type i32_type = left_type;
        if (left_type.kind != WASM_VALUE_TYPE_I32) {
            i32_type = right_type;
        }
        if (not wasm_value_is_accepted(builder, i32_type, left)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_value_is_accepted(builder, i32_type, right)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    // Bytes have an order, like numbers. The other operand is a `Byte` too, or an untyped integer
    // from 0 to 255, which is a `Byte` there. With `==` and `not=` it can also be a rune that is
    // known when the program is compiled and is in the ASCII range, which is one byte in UTF-8, so
    // it is the byte that has its number.
    if (left_type.kind == WASM_VALUE_TYPE_BYTE || right_type.kind == WASM_VALUE_TYPE_BYTE) {
        bool is_equality_here =
            node->payload.comparison.operator == AST_COMPARISON_OPERATOR_EQUAL ||
            node->payload.comparison.operator == AST_COMPARISON_OPERATOR_NOT_EQUAL;
        if (left_type.kind != WASM_VALUE_TYPE_BYTE &&
            not wasm_is_byte_literal(builder, left) &&
            not(is_equality_here && wasm_is_typed_ascii_rune(builder, left))) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        if (right_type.kind != WASM_VALUE_TYPE_BYTE &&
            not wasm_is_byte_literal(builder, right) &&
            not(is_equality_here && wasm_is_typed_ascii_rune(builder, right))) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    Ast_Comparison_Operator operator = node->payload.comparison.operator;
    bool is_equality = operator == AST_COMPARISON_OPERATOR_EQUAL ||
                       operator == AST_COMPARISON_OPERATOR_NOT_EQUAL;

    // Two arrays, two dynamic arrays or two array slices of one type of elements are the same when
    // they have the same number of elements and the same elements, so they are compared with `==`
    // and `not=`, and have no order.
    if (wasm_type_is_sequence(left_type) && wasm_type_is_sequence(right_type) &&
        left_type.kind != right_type.kind) {
        // An array, a dynamic array and an array slice are compared with their own kind only,
        // whatever their elements are.
        wasm_fail(builder, WASM_BUILD_STATUS_COMPARISON_ARRAY_KIND_MISMATCH,
                  wasm_expression_subject(builder, definition, left));
        builder->type_expected = wasm_comparison_type_text(builder, left_type);
        builder->type_found = wasm_comparison_type_text(builder, right_type);
        return false;
    }
    // A sequence of bytes is compared with a string that is known when the program is compiled and
    // is ASCII, which has one byte for each character: the two are the same when they have the same
    // bytes, and have no order. Any other string is not compared with bytes, which is the error of
    // an operand that is not a string, below.
    bool is_string_left =
        wasm_type_is_byte_sequence(right_type) && wasm_is_ascii_string_constant(builder, left);
    bool is_string_right =
        wasm_type_is_byte_sequence(left_type) && wasm_is_ascii_string_constant(builder, right);
    if (is_string_left || is_string_right) {
        if (not is_equality) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        Ast_Node_Index sequence = is_string_right ? left : right;
        Ast_Node_Index string = is_string_right ? right : left;
        Wasm_Type sequence_type = is_string_right ? left_type : right_type;
        // The length of an array is known, so one that is not the length of the string is never
        // the same as it, which is a mistake.
        if (sequence_type.kind != WASM_VALUE_TYPE_ARRAY) {
            return true;
        }
        Ast_Node_Index literal = builder->constants[string].string;
        size_t string_length = builder->nodes[literal].payload.string_literal.text.length;
        size_t array_length = wasm_array_length(builder, sequence);
        if (array_length != string_length) {
            wasm_fail(builder, WASM_BUILD_STATUS_COMPARISON_STRING_LENGTH_MISMATCH,
                      wasm_expression_subject(builder, definition, sequence));
            builder->length_first = (int64_t)array_length;
            builder->length_second = (int64_t)string_length;
            builder->value_offset = builder->nodes[string].source_offset;
            return false;
        }
        return true;
    }
    // Two arrays are compared when they have the same length, which is known when the program is
    // compiled.
    if (left_type.kind == WASM_VALUE_TYPE_ARRAY && right_type.kind == WASM_VALUE_TYPE_ARRAY &&
        wasm_array_length(builder, left) != wasm_array_length(builder, right)) {
        wasm_fail(builder, WASM_BUILD_STATUS_COMPARISON_ARRAY_LENGTH_MISMATCH,
                  wasm_expression_subject(builder, definition, left));
        builder->length_first = (int64_t)wasm_array_length(builder, left);
        builder->length_second = (int64_t)wasm_array_length(builder, right);
        builder->value_offset = builder->nodes[right].source_offset;
        return false;
    }
    if (wasm_comparison_is_of_sequences(builder, operation)) {
        if (not is_equality) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        return true;
    }

    // Strings are the same when they have the same bytes, so they are compared with `==` and
    // `not=`, and have no order. The other operand is a `Str` too, or an untyped string, which is
    // one there. A `C_Str` has no length, so it is not compared.
    if (left_type.kind == WASM_VALUE_TYPE_STR || right_type.kind == WASM_VALUE_TYPE_STR) {
        Wasm_Type string_type = wasm_type_make(WASM_VALUE_TYPE_STR);
        if (not is_equality || not wasm_value_is_accepted(builder, string_type, left)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, left));
        }
        if (not wasm_value_is_accepted(builder, string_type, right)) {
            return wasm_comparison_fail(builder, left_type, right_type,
                             wasm_expression_subject(builder, definition, right));
        }
        return true;
    }

    // Pointers have no order either, and are the same when they hold the same address. `nil` is
    // compared with a pointer of any type.
    // The members of an enum are compared like addresses: they are the same when the numbers are,
    // and have no order.
    bool is_address = left_type.kind == WASM_VALUE_TYPE_POINTER ||
                      left_type.kind == WASM_VALUE_TYPE_PROCEDURE ||
                      left_type.kind == WASM_VALUE_TYPE_ENUM ||
                      left_type.kind == WASM_VALUE_TYPE_ENUM_LITERAL ||
                      left_type.kind == WASM_VALUE_TYPE_NIL;
    bool is_left_comparable = left_type.kind == WASM_VALUE_TYPE_INT ||
                              ((left_type.kind == WASM_VALUE_TYPE_BOOL || is_address) &&
                               is_equality);
    if (not is_left_comparable) {
        return wasm_comparison_fail(builder, left_type, right_type,
                         wasm_expression_subject(builder, definition, left));
    }
    if (is_address && not wasm_type_equals(left_type, right_type)) {
        return wasm_comparison_fail(builder, left_type, right_type,
                         wasm_expression_subject(builder, definition, right));
    }
    // An untyped `true` or `false` is a `C_Bool` where the other operand is one.
    bool is_untyped_truth = left_type.kind == WASM_VALUE_TYPE_BOOL &&
                            right_type.kind == WASM_VALUE_TYPE_BOOL &&
                            ((left_type.is_c && wasm_value_is_accepted(builder, left_type, right)) ||
                             (right_type.is_c && wasm_value_is_accepted(builder, right_type, left)));
    if (not is_address && not is_untyped_truth &&
        (right_type.kind != left_type.kind || right_type.is_c != left_type.is_c)) {
        return wasm_comparison_fail(builder, left_type, right_type,
                         wasm_expression_subject(builder, definition, right));
    }
    return true;
}

/**
 * Returns how a message about a comparison names `type`: an array, a dynamic array or an array
 * slice is named with its elements when they are of a type with a name that is a word, such as
 * `an array of Int`, and the others by `wasm_type_text`. The text is a literal, so it lives on.
 */
static Str wasm_comparison_type_text(Wasm_Builder const *builder, Wasm_Type type) {
    if (type.kind != WASM_VALUE_TYPE_ARRAY && type.kind != WASM_VALUE_TYPE_DYNAMIC && type.kind != WASM_VALUE_TYPE_SLICE) {
        return wasm_type_text(builder, type);
    }
    if (type.element_is_c && type.element_kind != WASM_VALUE_TYPE_POINTER) {
        int shape = 3;
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            shape = 1;
        } else if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            shape = 2;
        }
        return wasm_c_type_text(type.element_kind, shape);
    }
    if (type.element_narrow_bytes != 0) {
        return wasm_type_text(builder, type);
    }
    switch (type.element_kind) {
    case WASM_VALUE_TYPE_BOOL:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of Bool");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of Bool");
        }
        return STR("an array slice of Bool");
    case WASM_VALUE_TYPE_BYTE:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of Byte");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of Byte");
        }
        return STR("an array slice of Byte");
    case WASM_VALUE_TYPE_C_STR:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of C_Str");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of C_Str");
        }
        return STR("an array slice of C_Str");
    case WASM_VALUE_TYPE_F32:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of F32");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of F32");
        }
        return STR("an array slice of F32");
    case WASM_VALUE_TYPE_F64:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of F64");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of F64");
        }
        return STR("an array slice of F64");
    case WASM_VALUE_TYPE_I32:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of I32");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of I32");
        }
        return STR("an array slice of I32");
    case WASM_VALUE_TYPE_I64:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of I64");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of I64");
        }
        return STR("an array slice of I64");
    case WASM_VALUE_TYPE_INT:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of Int");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of Int");
        }
        return STR("an array slice of Int");
    case WASM_VALUE_TYPE_RUNE:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of Rune");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of Rune");
        }
        return STR("an array slice of Rune");
    case WASM_VALUE_TYPE_STR:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of Str");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of Str");
        }
        return STR("an array slice of Str");
    case WASM_VALUE_TYPE_U32:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of U32");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of U32");
        }
        return STR("an array slice of U32");
    case WASM_VALUE_TYPE_U64:
        if (type.kind == WASM_VALUE_TYPE_ARRAY) {
            return STR("an array of U64");
        }
        if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
            return STR("a dynamic array of U64");
        }
        return STR("an array slice of U64");
    default:
        break;
    }
    return wasm_type_text(builder, type);
}

/**
 * Records the error that the operands of a comparison cannot be compared, which says the type of
 * the left one and the type of the right one, as a message names them, and fails with `subject`.
 * Returns false, so that a caller can return it.
 */
static bool wasm_comparison_fail(Wasm_Builder *builder, Wasm_Type left_type, Wasm_Type right_type,
                                 Str subject) {
    wasm_fail(builder, WASM_BUILD_STATUS_COMPARISON_OPERAND_TYPE_INVALID, subject);
    builder->type_expected = wasm_comparison_type_text(builder, left_type);
    builder->type_found = wasm_comparison_type_text(builder, right_type);
    return false;
}

/**
 * Returns whether the comparison `comparison` is of two strings, which is when an operand is a
 * `Str`, or both are untyped strings.
 */
static bool wasm_comparison_is_of_strings(Wasm_Builder const *builder, Ast_Node_Index comparison) {
    assert(builder->nodes[comparison].node_type == AST_NODE_TYPE_COMPARISON);

    return wasm_expression_type(builder, builder->nodes[comparison].first_child).kind ==
               WASM_VALUE_TYPE_STR ||
           wasm_expression_type(builder, builder->nodes[comparison].last_child).kind ==
               WASM_VALUE_TYPE_STR;
}

/**
 * Returns whether the comparison `comparison` is of two arrays, dynamic arrays or array slices, of
 * the same type of elements, which `==` compares: a `Byte`, an `Int`, an `I32`, an
 * `I64`, a `U32`, a `U64`, a `Bool`, a `Rune`, a member of an enum, a pointer or a pointer to a
 * procedure. The elements of other types, floats, strings and structs, are not compared this way.
 */
static bool wasm_comparison_is_of_sequences(Wasm_Builder const *builder,
                                            Ast_Node_Index comparison) {
    assert(builder->nodes[comparison].node_type == AST_NODE_TYPE_COMPARISON);

    Wasm_Type left = wasm_expression_type(builder, builder->nodes[comparison].first_child);
    Wasm_Type right = wasm_expression_type(builder, builder->nodes[comparison].last_child);
    if (not wasm_type_is_sequence(left) || not wasm_type_is_sequence(right) ||
        not wasm_type_elements_equal(left, right)) {
        return false;
    }
    switch (wasm_type_element(left).kind) {
    case WASM_VALUE_TYPE_BOOL:
    case WASM_VALUE_TYPE_BYTE:
    case WASM_VALUE_TYPE_ENUM:
    case WASM_VALUE_TYPE_I32:
    case WASM_VALUE_TYPE_I64:
    case WASM_VALUE_TYPE_INT:
    case WASM_VALUE_TYPE_POINTER:
    case WASM_VALUE_TYPE_PROCEDURE:
    case WASM_VALUE_TYPE_RUNE:
    case WASM_VALUE_TYPE_U32:
    case WASM_VALUE_TYPE_U64:
        return true;
    default:
        break;
    }
    return false;
}

/**
 * Writes the instructions that compare two strings with `==` or `not=`, whose address and length
 * are on the stack, the first string and then the second, and leave a 32-bit integer that is 1 when
 * the comparison holds and 0 when it does not. The strings are the same when their lengths are and
 * every byte is. The addresses are kept in two scratch locals, which move along the strings, and
 * the end of the first one in a third, and a fourth says whether the strings are the same so far. A
 * loop goes over the bytes until the end of the first string, and leaves at the first byte that
 * differs, or when the lengths differ, because then there is nothing to compare.
 */
static void wasm_build_code_section_body_string_comparison(Wasm_Builder *builder,
                                                           Ast_Node_Index procedure,
                                                           Wasm_Type element,
                                                           Ast_Comparison_Operator operator) {
    assert(operator == AST_COMPARISON_OPERATOR_EQUAL ||
           operator == AST_COMPARISON_OPERATOR_NOT_EQUAL);

    Wasm_Writer *writer = &builder->writer;
    size_t first = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
    size_t second = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
    size_t end = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
    size_t is_same = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_STRING);

    // The second string is taken off the stack, its length first, and then the first one, which
    // leaves its length in `end` for now.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_same);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, second);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, first);

    // The strings are the same so far when their lengths are, and then `end` is the address after
    // the last byte of the first one.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_same);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQ);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_same);
    // The end is the first address plus the length times the size of an element, which is a byte
    // for a string and the bytes of the element for the elements that are not bytes.
    size_t stride = 1;
    byte load = WASM_OPCODE_I32_LOAD8_U;
    byte not_equal = WASM_OPCODE_I32_NE;
    if (element.kind != WASM_VALUE_TYPE_BYTE) {
        stride = wasm_type_stride_bytes(builder, element);
        load = wasm_type_load_opcode(builder, element, 0);
        if (wasm_type_slot_kind(builder, element, 0) == WASM_TYPE_I64) {
            not_equal = WASM_OPCODE_I64_NE;
        }
    }
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    if (stride != 1) {
        wasm_write_i32_const(writer, (int64_t)stride);
        wasm_write_byte(writer, WASM_OPCODE_I32_MUL);
    }
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, first);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);

    // Label 0 is the loop and label 1 the block around it.
    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_same);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, first);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, first);
    wasm_write_memory_instruction(writer, load, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, second);
    wasm_write_memory_instruction(writer, load, 0);
    wasm_write_byte(writer, not_equal);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_same);
    wasm_write_byte(writer, WASM_OPCODE_END);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, first);
    wasm_write_i32_const(writer, (int64_t)stride);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, first);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, second);
    wasm_write_i32_const(writer, (int64_t)stride);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, second);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);

    // The loop and the block.
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_same);
    if (operator == AST_COMPARISON_OPERATOR_NOT_EQUAL) {
        wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    }
}

/**
 * Returns the instruction that compares two `Int` values with `operator`, and leaves a 32-bit
 * integer on the stack that is 1 when the comparison holds and 0 when it does not. The comparison
 * is signed, like the division.
 */
static byte wasm_comparison_opcode(Ast_Comparison_Operator operator) {
    switch (operator) {
    case AST_COMPARISON_OPERATOR_EQUAL:
        return WASM_OPCODE_I64_EQ;
    case AST_COMPARISON_OPERATOR_GREATER:
        return WASM_OPCODE_I64_GT_S;
    case AST_COMPARISON_OPERATOR_GREATER_EQUAL:
        return WASM_OPCODE_I64_GE_S;
    case AST_COMPARISON_OPERATOR_LESS:
        return WASM_OPCODE_I64_LT_S;
    case AST_COMPARISON_OPERATOR_LESS_EQUAL:
        return WASM_OPCODE_I64_LE_S;
    case AST_COMPARISON_OPERATOR_NOT_EQUAL:
        return WASM_OPCODE_I64_NE;
    }

    // Unreachable: every operator is handled above.
    assert(false);
    return WASM_OPCODE_I64_EQ;
}

/**
 * Returns whether `expression` is known when the program is compiled to be a string whose characters
 * are all in the ASCII range, so that it has one byte for each character.
 */
static bool wasm_is_ascii_string_constant(Wasm_Builder const *builder, Ast_Node_Index expression) {
    return wasm_is_constant(builder, expression) &&
           constant_is_ascii_string(builder->nodes, builder->constants[expression]);
}

/**
 * Returns whether `type` is an array, a dynamic array or an array slice of bytes.
 */
static bool wasm_type_is_byte_sequence(Wasm_Type type) {
    return wasm_type_is_sequence(type) && wasm_type_element(type).kind == WASM_VALUE_TYPE_BYTE;
}

/**
 * Returns whether `expression` is a constant that has the type `Rune` and is in the ASCII range,
 * from 0 to 127, which is the same number as the byte that is its UTF-8 encoding. Such a constant
 * is a `Byte` only where it is compared with `==` or `not=`, is an argument or is a pattern of a
 * match. An untyped rune of the range is a `Byte` wherever one is wanted, see `constant_is_byte`.
 */
static bool wasm_is_typed_ascii_rune(Wasm_Builder const *builder, Ast_Node_Index expression) {
    return wasm_is_constant(builder, expression) &&
           builder->constants[expression].type == CONSTANT_TYPE_RUNE &&
           builder->constants[expression].integer >= 0 &&
           builder->constants[expression].integer <= 0x7F;
}

/**
 * Returns the instruction that compares two `U64` values with `operator`, which are 64-bit
 * integers without a sign, so the comparison is unsigned.
 */
static byte wasm_comparison_opcode_u64(Ast_Comparison_Operator operator) {
    switch (operator) {
    case AST_COMPARISON_OPERATOR_EQUAL:
        return WASM_OPCODE_I64_EQ;
    case AST_COMPARISON_OPERATOR_GREATER:
        return WASM_OPCODE_I64_GT_U;
    case AST_COMPARISON_OPERATOR_GREATER_EQUAL:
        return WASM_OPCODE_I64_GE_U;
    case AST_COMPARISON_OPERATOR_LESS:
        return WASM_OPCODE_I64_LT_U;
    case AST_COMPARISON_OPERATOR_LESS_EQUAL:
        return WASM_OPCODE_I64_LE_U;
    case AST_COMPARISON_OPERATOR_NOT_EQUAL:
        return WASM_OPCODE_I64_NE;
    }

    // Unreachable: every operator is handled above.
    assert(false);
    return WASM_OPCODE_I64_EQ;
}

/**
 * Returns the instruction that compares two `I32` values with `operator`, which are 32-bit integers
 * with a sign, so the comparison is signed.
 */
static byte wasm_comparison_opcode_i32(Ast_Comparison_Operator operator) {
    switch (operator) {
    case AST_COMPARISON_OPERATOR_EQUAL:
        return WASM_OPCODE_I32_EQ;
    case AST_COMPARISON_OPERATOR_GREATER:
        return WASM_OPCODE_I32_GT_S;
    case AST_COMPARISON_OPERATOR_GREATER_EQUAL:
        return WASM_OPCODE_I32_GE_S;
    case AST_COMPARISON_OPERATOR_LESS:
        return WASM_OPCODE_I32_LT_S;
    case AST_COMPARISON_OPERATOR_LESS_EQUAL:
        return WASM_OPCODE_I32_LE_S;
    case AST_COMPARISON_OPERATOR_NOT_EQUAL:
        return WASM_OPCODE_I32_NE;
    }

    // Unreachable: every operator is handled above.
    assert(false);
    return WASM_OPCODE_I32_EQ;
}

/**
 * Returns the instruction that compares two `Byte` values with `operator`, which are 32-bit
 * integers from 0 to 255, so the comparison is unsigned.
 */
static byte wasm_comparison_opcode_byte(Ast_Comparison_Operator operator) {
    switch (operator) {
    case AST_COMPARISON_OPERATOR_EQUAL:
        return WASM_OPCODE_I32_EQ;
    case AST_COMPARISON_OPERATOR_GREATER:
        return WASM_OPCODE_I32_GT_U;
    case AST_COMPARISON_OPERATOR_GREATER_EQUAL:
        return WASM_OPCODE_I32_GE_U;
    case AST_COMPARISON_OPERATOR_LESS:
        return WASM_OPCODE_I32_LT_U;
    case AST_COMPARISON_OPERATOR_LESS_EQUAL:
        return WASM_OPCODE_I32_LE_U;
    case AST_COMPARISON_OPERATOR_NOT_EQUAL:
        return WASM_OPCODE_I32_NE;
    }

    // Unreachable: every operator is handled above.
    assert(false);
    return WASM_OPCODE_I32_EQ;
}

/**
 * Returns the instruction that compares two floats of `type` with `operator`, and leaves a 32-bit
 * integer on the stack that is 1 when the comparison holds and 0 when it does not. Every comparison
 * but `!=` is false when an operand is not a number, and `!=` is true, which is how the
 * instructions work.
 */
static byte wasm_comparison_opcode_float(Ast_Comparison_Operator operator, Wasm_Type type) {
    assert(wasm_type_is_float(type));

    bool is_double = type.kind == WASM_VALUE_TYPE_F64;
    switch (operator) {
    case AST_COMPARISON_OPERATOR_EQUAL:
        return is_double ? WASM_OPCODE_F64_EQ : WASM_OPCODE_F32_EQ;
    case AST_COMPARISON_OPERATOR_GREATER:
        return is_double ? WASM_OPCODE_F64_GT : WASM_OPCODE_F32_GT;
    case AST_COMPARISON_OPERATOR_GREATER_EQUAL:
        return is_double ? WASM_OPCODE_F64_GE : WASM_OPCODE_F32_GE;
    case AST_COMPARISON_OPERATOR_LESS:
        return is_double ? WASM_OPCODE_F64_LT : WASM_OPCODE_F32_LT;
    case AST_COMPARISON_OPERATOR_LESS_EQUAL:
        return is_double ? WASM_OPCODE_F64_LE : WASM_OPCODE_F32_LE;
    case AST_COMPARISON_OPERATOR_NOT_EQUAL:
        return is_double ? WASM_OPCODE_F64_NE : WASM_OPCODE_F32_NE;
    }

    // Unreachable: every operator is handled above.
    assert(false);
    return WASM_OPCODE_F32_EQ;
}

/**
 * Returns the instruction that applies the arithmetic operator `node_type`, `+`, `-`, `*` or `/`
 * or the operator of the compound assignment that has it, to two floats of `type`.
 */
static byte wasm_float_operation_opcode(Ast_Node_Type node_type, Wasm_Type type) {
    assert(wasm_type_is_float(type));

    bool is_double = type.kind == WASM_VALUE_TYPE_F64;
    switch (node_type) {
    case AST_NODE_TYPE_ADDITION:
    case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
        return is_double ? WASM_OPCODE_F64_ADD : WASM_OPCODE_F32_ADD;
    case AST_NODE_TYPE_DIVISION:
    case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
        return is_double ? WASM_OPCODE_F64_DIV : WASM_OPCODE_F32_DIV;
    case AST_NODE_TYPE_MULTIPLICATION:
    case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
        return is_double ? WASM_OPCODE_F64_MUL : WASM_OPCODE_F32_MUL;
    case AST_NODE_TYPE_SUBTRACTION:
    case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
        return is_double ? WASM_OPCODE_F64_SUB : WASM_OPCODE_F32_SUB;
    default:
        break;
    }

    // Unreachable: the callers pass an arithmetic operator.
    assert(false);
    return WASM_OPCODE_F32_ADD;
}

/**
 * Returns the type that the cast `cast` converts to: the type that the name says, or an array of
 * bytes for `[4]Byte`, which has no name of a type.
 */
static Wasm_Type wasm_cast_target(Wasm_Builder const *builder, Ast_Node_Index cast) {
    assert(builder->nodes[cast].node_type == AST_NODE_TYPE_CAST ||
           builder->nodes[cast].node_type == AST_NODE_TYPE_TRANSMUTE);

    Str type_name = builder->nodes[cast].payload.cast.type_name;
    if (ast_cast_type_is_byte_array(type_name)) {
        Wasm_Type array = wasm_type_make(WASM_VALUE_TYPE_ARRAY);
        array.element_kind = WASM_VALUE_TYPE_BYTE;
        return array;
    }
    return wasm_type_of_name(builder, type_name);
}

/**
 * Returns whether `node` is a cast to an array of bytes, which makes the array in the frame of its
 * procedure as an array literal does.
 */
static bool wasm_cast_is_array(Wasm_Builder const *builder, Ast_Node_Index node) {
    return builder->nodes[node].node_type == AST_NODE_TYPE_CAST &&
           ast_cast_type_is_byte_array(builder->nodes[node].payload.cast.type_name);
}

/**
 * Writes the instructions of the cast `cast` of a `Rune` to `[4]Byte`, whose operand is on the
 * stack: the UTF-8 encoding of the character, in one to four bytes, with zeros after them, in the
 * 8 bytes of the frame that are the array of the cast, and then the address of the array. The rune
 * is kept in a scratch local while the bytes are computed. A rune below 0x80 is one byte, below
 * 0x800 two, below 0x10000 three, and the others four. The first byte has the marker of the length
 * and the highest bits, and each byte after it has `10` and 6 more bits.
 */
static void wasm_cast_array_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                                  Ast_Node_Index cast) {
    Wasm_Writer *writer = &builder->writer;
    size_t frame = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME);
    size_t rune = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
    size_t offset_bytes = wasm_frame_literal_offset(builder, procedure, cast);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, rune);
    // The bytes that the encoding does not take are zero.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_i32_const(writer, 0);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE, offset_bytes);

    // The limits of the lengths, and the markers of the first byte of each length.
    static int64_t const LIMITS[3] = {0x80, 0x800, 0x10000};
    static int64_t const MARKERS[4] = {0x00, 0xC0, 0xE0, 0xF0};
    for (size_t length = 1; length <= 4; length += 1) {
        if (length < 4) {
            wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, rune);
            wasm_write_i32_const(writer, LIMITS[length - 1]);
            wasm_write_byte(writer, WASM_OPCODE_I32_LT_U);
            wasm_structured_begin(builder, WASM_OPCODE_IF);
        }
        for (size_t index = 0; index < length; index += 1) {
            // The byte at `index` has the bits of the rune from `shift` up, the lowest 6 of them
            // unless it is the first, which has all that are left and the marker.
            size_t shift = 6 * (length - 1 - index);
            wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
            wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, rune);
            if (shift > 0) {
                wasm_write_i32_const(writer, (int64_t)shift);
                wasm_write_byte(writer, WASM_OPCODE_I32_SHR_U);
            }
            if (index > 0) {
                wasm_write_i32_const(writer, 0x3F);
                wasm_write_byte(writer, WASM_OPCODE_I32_AND);
            }
            int64_t marker = 0x80;
            if (index == 0) {
                marker = MARKERS[length - 1];
            }
            if (marker != 0) {
                wasm_write_i32_const(writer, marker);
                wasm_write_byte(writer, WASM_OPCODE_I32_OR);
            }
            wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE8, offset_bytes + index);
        }
        if (length < 4) {
            wasm_write_byte(writer, WASM_OPCODE_ELSE);
        }
    }
    // The four `end`s of the three `if`s and... the three `if`s are closed here, innermost first.
    for (size_t length = 1; length < 4; length += 1) {
        wasm_write_byte(writer, WASM_OPCODE_END);
    }

    // The value of the cast is the address of the array, as the value of an array literal is.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_i32_const(writer, (int64_t)offset_bytes);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
}

/**
 * Writes the instruction that converts the operand of the cast `cast`, which is on the stack, to
 * the type that is cast to. A `Byte` and a `Bool` are 32-bit integers, from 0 to 255 and from 0 to
 * 1, and an `Int` is a 64-bit one, so they are widened without a sign to an `Int`. An `Int` is the
 * type already. A float becomes an `Int` with its fraction dropped, which is a trap for a number
 * that is not in the range of an `Int` and for not a number. An `Int` is a float that is nearest to
 * it, a `Byte` is one exactly, and a float is the type already, or the nearest float of the type
 * that is cast to: an `F32` is an `F64` exactly, and an `F64` is rounded to an `F32`.
 */
static void wasm_cast_write(Wasm_Builder *builder, Ast_Node_Index cast) {
    assert(builder->nodes[cast].node_type == AST_NODE_TYPE_CAST);

    Wasm_Type target = wasm_cast_target(builder, cast);
    Wasm_Type source = wasm_expression_type(builder, builder->nodes[cast].first_child);
    if (target.kind == WASM_VALUE_TYPE_ARRAY) {
        return;
    }
    if (target.kind == WASM_VALUE_TYPE_RUNE || target.kind == WASM_VALUE_TYPE_I32 ||
        target.kind == WASM_VALUE_TYPE_U32 || target.kind == WASM_VALUE_TYPE_BOOL ||
        target.kind == WASM_VALUE_TYPE_BYTE) {
        // A `Byte`, a `Bool`, a `Rune`, an `I32` and a `U32` are 32-bit integers, and the number of
        // a byte is the same in an `I32`, as in a `Rune`. A `Bool` and a `C_Bool` are 0 or 1 in the
        // same way. An enum is an `I64`, whose number fits the type, see `wasm_enum_cast_fits`.
        if (source.kind == WASM_VALUE_TYPE_ENUM) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_I32_WRAP_I64);
        }
        return;
    }
    if (target.kind == WASM_VALUE_TYPE_INT || target.kind == WASM_VALUE_TYPE_I64 ||
        target.kind == WASM_VALUE_TYPE_U64) {
        if (source.kind == WASM_VALUE_TYPE_I32) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_EXTEND_I32_S);
        } else if (source.kind == WASM_VALUE_TYPE_F32) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_TRUNC_F32_S);
        } else if (source.kind == WASM_VALUE_TYPE_F64) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_TRUNC_F64_S);
        } else if (source.kind != WASM_VALUE_TYPE_INT && source.kind != WASM_VALUE_TYPE_I64 &&
                   source.kind != WASM_VALUE_TYPE_U64 && source.kind != WASM_VALUE_TYPE_ENUM) {
            // A `Byte`, a `Bool`, a `Rune` and a `U32` are 32-bit integers that are not negative.
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_EXTEND_I32_U);
        }
        return;
    }

    assert(wasm_type_is_float(target));
    bool is_double = target.kind == WASM_VALUE_TYPE_F64;
    if (source.kind == WASM_VALUE_TYPE_INT || source.kind == WASM_VALUE_TYPE_I64) {
        wasm_write_byte(&builder->writer,
                        is_double ? WASM_OPCODE_F64_CONVERT_I64_S : WASM_OPCODE_F32_CONVERT_I64_S);
    } else if (source.kind == WASM_VALUE_TYPE_I32) {
        wasm_write_byte(&builder->writer,
                        is_double ? WASM_OPCODE_F64_CONVERT_I32_S : WASM_OPCODE_F32_CONVERT_I32_S);
    } else if (source.kind == WASM_VALUE_TYPE_BYTE || source.kind == WASM_VALUE_TYPE_U32) {
        wasm_write_byte(&builder->writer,
                        is_double ? WASM_OPCODE_F64_CONVERT_I32_U : WASM_OPCODE_F32_CONVERT_I32_U);
    } else if (target.kind == WASM_VALUE_TYPE_F64 && source.kind == WASM_VALUE_TYPE_F32) {
        wasm_write_byte(&builder->writer, WASM_OPCODE_F64_PROMOTE_F32);
    } else if (target.kind == WASM_VALUE_TYPE_F32 && source.kind == WASM_VALUE_TYPE_F64) {
        wasm_write_byte(&builder->writer, WASM_OPCODE_F32_DEMOTE_F64);
    }
}

/**
 * Writes the instructions of the expression below `expression`, which leave its value on the stack.
 * A call of a procedure that returns nothing leaves no value, so it is accepted only as the whole
 * expression, and only when `is_result_unused` says that the caller does not need a value.
 * WebAssembly is a stack machine, so an operator comes after its operands: the nodes are written
 * depth first, each node after all of its children. The walk keeps the path from the root of the
 * expression in an array instead of calling itself.
 */
static bool wasm_build_code_section_body_expression(Wasm_Builder *builder,
                                                    Ast_Node_Index definition,
                                                    Ast_Node_Index expression,
                                                    bool is_result_unused) {
    assert(expression < builder->node_count);
    assert(definition < builder->node_count);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);

    // The nodes on the path from the root to the current node, excluding the current node.
    Ast_Node_Index path[WASM_EXPRESSION_DEPTH_MAX] = {0};
    size_t path_count = 0;

    Ast_Node_Index current = expression;
    // False once the children of `current` have been written.
    bool is_descending = true;
    // Every node is entered once and left once, so twice the number of nodes steps are enough.
    for (size_t step = 0; step < builder->node_count * 2; step += 1) {
        Ast_Node const *node = &builder->nodes[current];

        if (is_descending) {
            // An element of an array literal is stored where the literal is in the frame, so the
            // address goes on the stack before the value of the element does, and the store comes
            // after it, see `wasm_build_code_section_body_child`.
            if (path_count > 0 &&
                builder->nodes[path[path_count - 1]].node_type == AST_NODE_TYPE_ARRAY_LITERAL &&
                not builder->nodes[path[path_count - 1]].payload.array_literal.is_fill &&
                wasm_type_of_node(builder, builder->nodes[path[path_count - 1]].first_child)
                        .element_kind == WASM_VALUE_TYPE_INT) {
                wasm_write_local_instruction(
                    &builder->writer, WASM_OPCODE_LOCAL_GET,
                    wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME));
            }

            Ast_Node_Index first_child = AST_NODE_INDEX_NONE;
            if (not wasm_is_constant(builder, current)) {
                first_child = wasm_expression_child_first(builder, current);
            }
            if (first_child != AST_NODE_INDEX_NONE) {
                if (path_count == WASM_EXPRESSION_DEPTH_MAX) {
                    // The tree has no source positions, so the definition is the closest place.
                    Str name = builder->nodes[definition].payload.constant_definition.name;
                    return wasm_fail(builder, WASM_BUILD_STATUS_EXPRESSION_TOO_DEEP, name);
                }
                path[path_count] = current;
                path_count += 1;
                current = first_child;
                continue;
            }
        }

        // A constant is the instruction that pushes its value, as a value of the type that its
        // place wants, and its operands, which are constants too, are not written. Anything else
        // is written by what it is.
        if (wasm_is_constant(builder, current)) {
            Ast_Node_Index parent = AST_NODE_INDEX_NONE;
            if (path_count > 0) {
                parent = path[path_count - 1];
            }
            wasm_constant_write(builder, builder->constants[current],
                                wasm_constant_target_type(builder, definition, current, parent));
        } else if (not wasm_build_code_section_body_node(
                       builder, definition, procedure, current,
                       is_result_unused && current == expression)) {
            return false;
        }

        // What the parent needs of its children, which is not part of the child itself.
        if (path_count > 0 &&
            not wasm_build_code_section_body_child(builder, definition, path[path_count - 1],
                                               current)) {
            return false;
        }

        if (path_count == 0) {
            assert(current == expression);
            return true;
        }

        // Go on with the next sibling, or finish the parent when there is none.
        if (node->next_sibling != AST_NODE_INDEX_NONE) {
            current = node->next_sibling;
            is_descending = true;
        } else {
            path_count -= 1;
            current = path[path_count];
            is_descending = false;
        }
    }

    // Unreachable: the step budget covers every node twice.
    assert(false);
    return false;
}

/**
 * Writes the node `current` of an expression that is not a constant, whose operands were written
 * already: the operator after its operands, the call after its arguments, or the value of a name.
 * `is_result_unused` is set when the node is a call whose value the caller does not need.
 * `procedure` is the procedure of `definition`, which the expression is in. Returns false after it
 * recorded an error.
 */
static bool wasm_build_code_section_body_node(Wasm_Builder *builder, Ast_Node_Index definition,
                                              Ast_Node_Index procedure, Ast_Node_Index current,
                                              bool is_result_unused) {
    assert(current < builder->node_count);
    assert(not wasm_is_constant(builder, current));

    Ast_Node const *node = &builder->nodes[current];

    // The operands of an operator have been written when the operator is reached, so their
    // types are known and are checked here.
    switch (node->node_type) {
    case AST_NODE_TYPE_ADDITION:
    case AST_NODE_TYPE_BITWISE_XOR:
    case AST_NODE_TYPE_BITWISE_AND:
    case AST_NODE_TYPE_BITWISE_AND_NOT:
    case AST_NODE_TYPE_SHIFT_LEFT:
    case AST_NODE_TYPE_SHIFT_RIGHT:
    case AST_NODE_TYPE_BITWISE_OR:
    case AST_NODE_TYPE_DIVISION:
    case AST_NODE_TYPE_MODULO:
    case AST_NODE_TYPE_REMAINDER:
    case AST_NODE_TYPE_MULTIPLICATION:
    case AST_NODE_TYPE_SUBTRACTION:
    case AST_NODE_TYPE_COMPARISON:
    case AST_NODE_TYPE_AND:
    case AST_NODE_TYPE_CAST:
    case AST_NODE_TYPE_TRANSMUTE:
    case AST_NODE_TYPE_NOT:
    case AST_NODE_TYPE_OR:
        if (not wasm_build_code_section_body_operands(builder, definition, current)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_CALL:
        // The value of a call that is an operand is always needed. The call that is the whole
        // expression is the only one that can go without.
        if (not wasm_build_code_section_body_call(
                builder, current, is_result_unused)) {
            return false;
        }
        break;
    default:
        break;
    }

    switch (node->node_type) {
    case AST_NODE_TYPE_ADDITION:
        if (wasm_type_is_float(wasm_arithmetic_type(builder, current))) {
            wasm_write_byte(&builder->writer,
                            wasm_float_operation_opcode(AST_NODE_TYPE_ADDITION,
                                                        wasm_arithmetic_type(builder, current)));
            break;
        }
        wasm_write_byte(&builder->writer,
                        wasm_type_is_32_bit_integer(wasm_arithmetic_type(builder, current))
                            ? WASM_OPCODE_I32_ADD
                            : WASM_OPCODE_I64_ADD);
        wasm_wrap_write(builder, procedure, wasm_arithmetic_type(builder, current), false);
        break;
    case AST_NODE_TYPE_BITWISE_XOR:
    case AST_NODE_TYPE_BITWISE_AND:
    case AST_NODE_TYPE_BITWISE_AND_NOT:
    case AST_NODE_TYPE_BITWISE_OR:
        wasm_bitwise_write(builder, current);
        break;
    case AST_NODE_TYPE_SHIFT_LEFT:
    case AST_NODE_TYPE_SHIFT_RIGHT:
        wasm_shift_write(builder, procedure, current);
        wasm_wrap_write(builder, procedure, wasm_shift_type(builder, current), false);
        break;
    case AST_NODE_TYPE_AND:
    case AST_NODE_TYPE_OR:
        // The value is on the stack already: it is what the `if` that comes after the left
        // operand leaves, see `wasm_short_circuit_write`.
        break;
    case AST_NODE_TYPE_CAST:
        if (wasm_cast_is_array(builder, current)) {
            wasm_cast_array_write(builder, procedure, current);
        } else {
            wasm_cast_write(builder, current);
        }
        break;
    case AST_NODE_TYPE_TRANSMUTE:
        // Nothing is written, see `wasm_build_code_section_body_operands`.
        break;
    case AST_NODE_TYPE_NOT:
        // 1 for a 0 and 0 for a 1.
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_EQZ);
        break;
    case AST_NODE_TYPE_CALL: {
        Semantic_Binding callee_binding = builder->bindings[current];
        if (callee_binding.kind == SEMANTIC_BINDING_KIND_NONE &&
            str_equals(node->payload.call.name, STR("str_to_c_str"))) {
            // The address of the literal is on the stack already, see the string literal.
            break;
        }
        if (callee_binding.kind == SEMANTIC_BINDING_KIND_NONE &&
            str_equals(node->payload.call.name, STR("bytes_to_str"))) {
            // The address and the length of the slice are on the stack, and are the string.
            break;
        }
        Constant_C_Conversion const *conversion = wasm_call_c_conversion(builder, current);
        if (conversion != NULL) {
            wasm_build_code_section_body_c_conversion(builder, procedure, conversion);
            break;
        }
        if (wasm_call_is_make(builder, current)) {
            wasm_build_code_section_body_make(builder, procedure, current);
            break;
        }
        if (wasm_call_is_destroy(builder, current)) {
            // The address and the length of the slice are on the stack, and `free` takes the
            // address.
            wasm_write_byte(&builder->writer, WASM_OPCODE_DROP);
            wasm_write_byte(&builder->writer, WASM_OPCODE_CALL);
            wasm_write_unsigned(&builder->writer,
                                wasm_heap_function_index(builder, WASM_HEAP_FUNCTION_FREE));
            break;
        }
        if (callee_binding.kind == SEMANTIC_BINDING_KIND_NONE &&
            str_equals(node->payload.call.name, STR("try_str_to_int"))) {
            wasm_build_code_section_body_try_str_to_int(builder, procedure);
            break;
        }
        Constant_Type converted = CONSTANT_TYPE_INT;
        if (callee_binding.kind == SEMANTIC_BINDING_KIND_NONE &&
            constant_int_conversion_find(node->payload.call.name, &converted)) {
            // The program stops for a number that is below the lowest or above the highest of the
            // type, and the others are the low 32 bits of the number.
            int64_t lowest = 0;
            int64_t highest = 0;
            (void)constant_type_range(converted, &lowest, &highest);
            size_t number = wasm_scratch_local_index(builder, procedure,
                                                     WASM_SCRATCH_TEMPORARY_64);
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_TEE, number);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
            wasm_write_signed(&builder->writer, lowest);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_LT_S);
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, number);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
            wasm_write_signed(&builder->writer, highest);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_GT_S);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I32_OR);
            wasm_structured_trap(builder);
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, number);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I32_WRAP_I64);
            break;
        }
        if (callee_binding.kind == SEMANTIC_BINDING_KIND_NONE &&
            str_equals(node->payload.call.name, STR("try_int_to_byte"))) {
            wasm_build_code_section_body_try_int_to_byte(builder, procedure);
            break;
        }
        if (callee_binding.kind == SEMANTIC_BINDING_KIND_NONE &&
            str_equals(node->payload.call.name, STR("last_element_of"))) {
            wasm_build_code_section_body_last_element_of(
                builder, procedure, wasm_expression_type(builder, node->first_child));
            break;
        }
        if (callee_binding.kind == SEMANTIC_BINDING_KIND_NONE) {
            // `length_of` of a string counts its characters.
            if (wasm_expression_type(builder, node->first_child).kind == WASM_VALUE_TYPE_STR) {
                wasm_string_length_write(builder, procedure);
                break;
            }
            // `length_of`: the address and the length of the slice are on the stack, and
            // only the length stays, as a 64-bit `Int`. The address is below it, so the length
            // is kept aside while the address is dropped.
            size_t length = wasm_scratch_local_index(builder, procedure,
                                                     WASM_SCRATCH_TEMPORARY_64);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_EXTEND_I32_U);
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, length);
            wasm_write_byte(&builder->writer, WASM_OPCODE_DROP);
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, length);
            // `last_index_of` is one less than the length.
            if (str_equals(node->payload.call.name, STR("last_index_of"))) {
                wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
                wasm_write_signed(&builder->writer, 1);
                wasm_write_byte(&builder->writer, WASM_OPCODE_I64_SUB);
            }
            break;
        }
        if (callee_binding.kind == SEMANTIC_BINDING_KIND_CONSTANT) {
            // The function index of a procedure is not the position of its definition,
            // because the foreign procedures are imported, and so come first.
            wasm_write_byte(&builder->writer, WASM_OPCODE_CALL);
            wasm_write_unsigned(&builder->writer,
                                wasm_function_index(builder, callee_binding.target));
            // The result of a foreign procedure is whatever number JavaScript returns.
            wasm_wrap_write(builder, procedure, wasm_expression_type(builder, current), false);
            break;
        }
        // The procedure that is called is what the name holds, which is pushed after the
        // arguments, because `call_indirect` takes it from the top of the stack. It checks
        // that the type of the function it finds is the type that is written here, which
        // is the type that the pointer was made for, and traps for the null pointer.
        wasm_build_code_section_body_identifier(builder, procedure, callee_binding);
        wasm_write_byte(&builder->writer, WASM_OPCODE_CALL_INDIRECT);
        wasm_write_unsigned(
            &builder->writer,
            wasm_signature_type_index(builder, wasm_call_signature(builder, current)));
        wasm_write_unsigned(&builder->writer, 0);
        wasm_wrap_write(builder, procedure, wasm_expression_type(builder, current), false);
        break;
    }
    case AST_NODE_TYPE_BOOL_LITERAL:
    case AST_NODE_TYPE_FLOAT_LITERAL:
    case AST_NODE_TYPE_INTEGER_LITERAL:
    case AST_NODE_TYPE_RUNE_LITERAL:
    case AST_NODE_TYPE_STRING_LITERAL:
        // A literal is a constant, which is written by `wasm_constant_write`.
        assert(false);
        break;
    case AST_NODE_TYPE_CONCATENATION:
        // The analysis made sure that it is a constant too, so it is written like a literal.
        assert(false);
        break;
    case AST_NODE_TYPE_COMPARISON:
        // Strings are compared by their bytes, with the operands on the stack as their addresses
        // and lengths.
        if (wasm_comparison_is_of_strings(builder, current) ||
            wasm_comparison_is_of_sequences(builder, current)) {
            Wasm_Type operand = wasm_expression_type(builder, node->first_child);
            Wasm_Type element = wasm_type_make(WASM_VALUE_TYPE_BYTE);
            if (wasm_type_is_sequence(operand)) {
                element = wasm_type_element(operand);
            }
            wasm_build_code_section_body_string_comparison(
                builder, procedure, element, node->payload.comparison.operator);
            break;
        }
        // Floats are compared as floats, of the type of the operand that is not an untyped literal.
        if (wasm_comparison_float_type(builder, node->first_child, node->last_child).kind !=
            WASM_VALUE_TYPE_NONE) {
            wasm_write_byte(&builder->writer,
                            wasm_comparison_opcode_float(
                                node->payload.comparison.operator,
                                wasm_comparison_float_type(builder, node->first_child,
                                                           node->last_child)));
            break;
        }
        // A `U32` is compared as the unsigned 32-bit integer that it is, and a `U64` as the unsigned
        // 64-bit one.
        if (wasm_expression_type(builder, node->first_child).kind == WASM_VALUE_TYPE_U32 ||
            wasm_expression_type(builder, node->last_child).kind == WASM_VALUE_TYPE_U32) {
            wasm_write_byte(&builder->writer,
                            wasm_comparison_opcode_byte(node->payload.comparison.operator));
            break;
        }
        if (wasm_expression_type(builder, node->first_child).kind == WASM_VALUE_TYPE_U64 ||
            wasm_expression_type(builder, node->last_child).kind == WASM_VALUE_TYPE_U64) {
            wasm_write_byte(&builder->writer,
                            wasm_comparison_opcode_u64(node->payload.comparison.operator));
            break;
        }
        // An `I32` is compared as the signed 32-bit integer that it is.
        if (wasm_expression_type(builder, node->first_child).kind == WASM_VALUE_TYPE_I32 ||
            wasm_expression_type(builder, node->last_child).kind == WASM_VALUE_TYPE_I32) {
            wasm_write_byte(&builder->writer,
                            wasm_comparison_opcode_i32(node->payload.comparison.operator));
            break;
        }
        // Bytes and runes are compared as the unsigned 32-bit integers that they are.
        if (wasm_expression_type(builder, node->first_child).kind == WASM_VALUE_TYPE_BYTE ||
            wasm_expression_type(builder, node->last_child).kind == WASM_VALUE_TYPE_BYTE ||
            wasm_expression_type(builder, node->first_child).kind == WASM_VALUE_TYPE_RUNE ||
            wasm_expression_type(builder, node->last_child).kind == WASM_VALUE_TYPE_RUNE) {
            wasm_write_byte(&builder->writer,
                            wasm_comparison_opcode_byte(node->payload.comparison.operator));
            break;
        }
        // `Bool` values and addresses are compared as the 32-bit integers that they are.
        if (wasm_expression_type(builder, node->first_child).kind == WASM_VALUE_TYPE_BOOL ||
            wasm_expression_type(builder, node->first_child).kind == WASM_VALUE_TYPE_NIL ||
            wasm_expression_type(builder, node->first_child).kind ==
                WASM_VALUE_TYPE_PROCEDURE ||
            wasm_expression_type(builder, node->first_child).kind ==
                WASM_VALUE_TYPE_POINTER) {
            if (node->payload.comparison.operator == AST_COMPARISON_OPERATOR_EQUAL) {
                wasm_write_byte(&builder->writer, WASM_OPCODE_I32_EQ);
            } else {
                wasm_write_byte(&builder->writer, WASM_OPCODE_I32_NE);
            }
        } else {
            wasm_write_byte(&builder->writer,
                            wasm_comparison_opcode(node->payload.comparison.operator));
        }
        break;
    case AST_NODE_TYPE_DIVISION:
        if (wasm_type_is_float(wasm_arithmetic_type(builder, current))) {
            wasm_write_byte(&builder->writer,
                            wasm_float_operation_opcode(AST_NODE_TYPE_DIVISION,
                                                        wasm_arithmetic_type(builder, current)));
            break;
        }
        wasm_write_byte(&builder->writer,
                        wasm_division_opcode(wasm_arithmetic_type(builder, current)));
        wasm_wrap_write(builder, procedure, wasm_arithmetic_type(builder, current), true);
        break;
    case AST_NODE_TYPE_MODULO:
        wasm_write_byte(&builder->writer,
                        wasm_modulo_opcode(wasm_arithmetic_type(builder, current)));
        break;
    case AST_NODE_TYPE_REMAINDER:
        wasm_remainder_write(builder, procedure, current);
        break;
    case AST_NODE_TYPE_MULTIPLICATION:
        if (wasm_type_is_float(wasm_arithmetic_type(builder, current))) {
            wasm_write_byte(&builder->writer,
                            wasm_float_operation_opcode(AST_NODE_TYPE_MULTIPLICATION,
                                                        wasm_arithmetic_type(builder, current)));
            break;
        }
        wasm_write_byte(&builder->writer,
                        wasm_type_is_32_bit_integer(wasm_arithmetic_type(builder, current))
                            ? WASM_OPCODE_I32_MUL
                            : WASM_OPCODE_I64_MUL);
        wasm_wrap_write(builder, procedure, wasm_arithmetic_type(builder, current), false);
        break;
    case AST_NODE_TYPE_SUBTRACTION:
        if (wasm_type_is_float(wasm_arithmetic_type(builder, current))) {
            wasm_write_byte(&builder->writer,
                            wasm_float_operation_opcode(AST_NODE_TYPE_SUBTRACTION,
                                                        wasm_arithmetic_type(builder, current)));
            break;
        }
        wasm_write_byte(&builder->writer,
                        wasm_type_is_32_bit_integer(wasm_arithmetic_type(builder, current))
                            ? WASM_OPCODE_I32_SUB
                            : WASM_OPCODE_I64_SUB);
        wasm_wrap_write(builder, procedure, wasm_arithmetic_type(builder, current), false);
        break;
    case AST_NODE_TYPE_CONSTANT_DEFINITION:
        // The parser only makes operators, literals and names in an expression.
        assert(false);
        break;
    case AST_NODE_TYPE_IDENTIFIER: {
        Str name = node->payload.identifier.name;
        Semantic_Binding binding = builder->bindings[current];
        Wasm_Type value_type = wasm_binding_value_type(builder, binding);
        if (value_type.kind == WASM_VALUE_TYPE_NONE) {
            return wasm_fail(builder, WASM_BUILD_STATUS_IDENTIFIER_NOT_VALUE, name);
        }

        // A constant that is a value, such as a string, is a constant expression, which is
        // written by `wasm_constant_write`, so a name here is anything else.
        wasm_build_code_section_body_identifier(builder, procedure, binding);
        break;
    }
    case AST_NODE_TYPE_NIL_LITERAL:
        // The null pointer is the address 0, which is not the address of anything.
        wasm_write_i32_const(&builder->writer, 0);
        break;
    case AST_NODE_TYPE_ENUM_LITERAL:
        // The number of the member depends on the enum, which the place of the literal says.
        if (not wasm_enum_member_write(
                builder, wasm_enum_literal_expected(builder, definition, current),
                node->payload.enum_literal.name)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_ARRAY_LITERAL:
        if (not wasm_build_code_section_body_array_literal(builder, definition, current)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_SLICE:
        if (not wasm_build_code_section_body_slice(builder, definition, current)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_TYPE_INFO_OF:
        // Only the fields of the information are values, see `wasm_type_info_check`.
        return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_INFO_MISPLACED,
                         wasm_type_subject(builder, node->first_child));
    case AST_NODE_TYPE_FIELD_ACCESS: {
        if (wasm_type_info_access_is(builder, current)) {
            if (not wasm_type_info_check(builder, current)) {
                return false;
            }
            wasm_type_info_field_write(builder, current);
            break;
        }
        Ast_Node_Index access_enum = wasm_enum_of_access(builder, current);
        if (access_enum != AST_NODE_INDEX_NONE) {
            if (not wasm_enum_member_write(builder, access_enum,
                                       node->payload.field_access.name)) {
                return false;
            }
            break;
        }
        if (not wasm_build_code_section_body_field_access(builder, definition, current)) {
            return false;
        }
        break;
    }
    case AST_NODE_TYPE_STRUCT_LITERAL:
        if (not wasm_build_code_section_body_struct_literal(builder, definition, current,
                                                        AST_NODE_INDEX_NONE)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_SUBSCRIPT:
        if (not wasm_build_code_section_body_subscript(builder, definition, current)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_ADDRESS_OF:
        if (not wasm_build_code_section_body_address_of(builder, definition, current)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_DEREFERENCE:
        if (not wasm_build_code_section_body_dereference(builder, definition, current)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
    case AST_NODE_TYPE_ARRAY_TYPE:
    case AST_NODE_TYPE_ASSIGNMENT:
    case AST_NODE_TYPE_ATTRIBUTE:
    case AST_NODE_TYPE_ATTRIBUTE_TYPE:
    case AST_NODE_TYPE_ATTRIBUTE_USE:
    case AST_NODE_TYPE_BLOCK:
    case AST_NODE_TYPE_CALL_STATEMENT:
    case AST_NODE_TYPE_ENUM_MEMBER:
    case AST_NODE_TYPE_ENUM_TYPE:
    case AST_NODE_TYPE_FIELD:
    case AST_NODE_TYPE_FIELD_INITIALIZER:
    case AST_NODE_TYPE_STRUCT_TYPE:
    case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
    case AST_NODE_TYPE_BREAK_STATEMENT:
    case AST_NODE_TYPE_CONTINUE_STATEMENT:
    case AST_NODE_TYPE_DEFER_STATEMENT:
    case AST_NODE_TYPE_FOR_STATEMENT:
    case AST_NODE_TYPE_FOREIGN_BODY:
    case AST_NODE_TYPE_FOREIGN_IMPORT:
    case AST_NODE_TYPE_LINK_NAME:
    case AST_NODE_TYPE_IMPORT:
    case AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION:
    case AST_NODE_TYPE_IF_STATEMENT:
    case AST_NODE_TYPE_LABEL:
    case AST_NODE_TYPE_LABELED_STATEMENT:
    case AST_NODE_TYPE_LOOP_STATEMENT:
    case AST_NODE_TYPE_MATCH_CASE:
    case AST_NODE_TYPE_MATCH_STATEMENT:
    case AST_NODE_TYPE_MODULE:
    case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
    case AST_NODE_TYPE_NAMED_ARGUMENT:
    case AST_NODE_TYPE_PARAMETER:
    case AST_NODE_TYPE_POINTER_TYPE:
    case AST_NODE_TYPE_PROCEDURE:
    case AST_NODE_TYPE_PROCEDURE_GROUP:
    case AST_NODE_TYPE_PROCEDURE_TYPE:
    case AST_NODE_TYPE_RANGE:
    case AST_NODE_TYPE_RETURN_STATEMENT:
    case AST_NODE_TYPE_SCOPE_STATEMENT:
    case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
    case AST_NODE_TYPE_TYPE_NAME:
    case AST_NODE_TYPE_MEMBER_ACCESS:
    case AST_NODE_TYPE_TYPE_OF:
    case AST_NODE_TYPE_UNION_CASE:
    case AST_NODE_TYPE_UNION_MATCH:
    case AST_NODE_TYPE_VARIABLE_DEFINITION:
        // Same as above: none of these is part of an expression.
        assert(false);
        break;
    }

    return true;
}

/**
 * Returns the type that the place of the constant `expression` wants, so that it is written as a
 * value of that type: the type of the variable, the parameter, the element or the other operand of
 * the comparison, see `wasm_literal_expected_type`. The argument of `str_to_c_str` is a `C_Str`,
 * whose address is the address of the literal, though the procedure takes a `Str` like any
 * other. A place that does not say gives a type of the kind `WASM_VALUE_TYPE_NONE`. `parent` is the
 * node that `expression` is a child of, which the walk of an expression knows, or
 * `AST_NODE_INDEX_NONE` for the root of an expression, whose parent is a statement, which is then
 * searched for.
 */
static Wasm_Type wasm_constant_target_type(Wasm_Builder const *builder, Ast_Node_Index definition,
                                           Ast_Node_Index expression, Ast_Node_Index parent) {
    assert(wasm_is_constant(builder, expression));

    if (parent == AST_NODE_INDEX_NONE) {
        parent = wasm_parent_find(builder, expression);
    }
    if (parent != AST_NODE_INDEX_NONE && builder->nodes[parent].node_type == AST_NODE_TYPE_CALL &&
        wasm_call_is_built_in(builder, parent) &&
        str_equals(builder->nodes[parent].payload.call.name, STR("str_to_c_str"))) {
        return wasm_type_make(WASM_VALUE_TYPE_C_STR);
    }
    return wasm_literal_expected_type_in(builder, definition, parent, expression);
}

/**
 * Writes the instructions that push the value that a name stands for. A parameter is already in
 * locals of the function, a variable is in locals or, when its address is taken, in the frame, and
 * a constant string is the result of a function of its own, which is called. The constant is the
 * definition `binding.target`, and its function is found by `wasm_function_index`.
 */
static void wasm_build_code_section_body_identifier(Wasm_Builder *builder,
                                                    Ast_Node_Index procedure,
                                                    Semantic_Binding binding) {
    assert(procedure < builder->node_count);

    Wasm_Type value_type = wasm_binding_value_type(builder, binding);
    assert(value_type.kind != WASM_VALUE_TYPE_NONE);

    switch (binding.kind) {
    case SEMANTIC_BINDING_KIND_CONSTANT:
        // The name of a procedure is the pointer to it, and the name of a string is a call.
        if (value_type.kind == WASM_VALUE_TYPE_PROCEDURE) {
            wasm_write_i32_const(&builder->writer,
                                 (int64_t)wasm_procedure_table_index(builder, binding.target));
            break;
        }
        wasm_write_byte(&builder->writer, WASM_OPCODE_CALL);
        wasm_write_unsigned(&builder->writer, wasm_function_index(builder, binding.target));
        break;
    case SEMANTIC_BINDING_KIND_GLOBAL: {
        // Every global of the value is pushed, which is two for a `Str`.
        size_t global_index = wasm_global_slot_index(builder, binding.target);
        size_t slot_count = wasm_type_slot_count(builder, value_type);
        for (size_t slot = 0; slot < slot_count; slot += 1) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_GLOBAL_GET);
            wasm_write_unsigned(&builder->writer, global_index + slot);
        }
        break;
    }
    case SEMANTIC_BINDING_KIND_JUMP_TARGET:
    case SEMANTIC_BINDING_KIND_NONE:
        // A name that is used was bound by the analysis, and is not a jump.
        assert(false);
        break;
    case SEMANTIC_BINDING_KIND_PARAMETER: {
        // Every local of the value is pushed, which is two for a `Str`.
        size_t local_index = wasm_parameter_local_index(builder, procedure, binding.position);
        size_t slot_count = wasm_type_slot_count(builder, value_type);
        for (size_t slot = 0; slot < slot_count; slot += 1) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_GET);
            wasm_write_unsigned(&builder->writer, local_index + slot);
        }
        break;
    }
    case SEMANTIC_BINDING_KIND_VARIABLE: {
        // A variable whose address is taken is in the frame, and its slots are loaded from there.
        if (wasm_variable_is_in_memory(builder, binding.target)) {
            wasm_slots_load(builder, value_type,
                            wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME),
                            wasm_variable_frame_offset(builder, procedure, binding.target));
            break;
        }
        size_t local_index = wasm_variable_local_index(builder, procedure, binding.target);
        size_t slot_count = wasm_type_slot_count(builder, value_type);
        for (size_t slot = 0; slot < slot_count; slot += 1) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_LOCAL_GET);
            wasm_write_unsigned(&builder->writer, local_index + slot);
        }
        break;
    }
    }
}

/**
 * Returns the type of the value that `binding` stands for, or a type of the kind
 * `WASM_VALUE_TYPE_NONE` when the target cannot use it as a value, which is the case for a struct.
 * The types of the parameters must be known.
 */
static Wasm_Type wasm_binding_value_type(Wasm_Builder const *builder, Semantic_Binding binding) {
    assert(binding.target < builder->node_count);

    switch (binding.kind) {
    case SEMANTIC_BINDING_KIND_CONSTANT: {
        Ast_Node_Index value = builder->nodes[binding.target].first_child;
        if (constant_definition_is_value(builder->nodes, binding.target)) {
            assert(builder->constants[binding.target].status == CONSTANT_STATUS_OK);
            return wasm_constant_type(builder->constants[binding.target].type);
        }
        // The member of an enum is the enum.
        if (builder->nodes[value].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
            Wasm_Type member = wasm_type_make(WASM_VALUE_TYPE_ENUM);
            member.definition = wasm_enum_of_access(builder, value);
            return member;
        }
        // A procedure is the pointer to it, and a struct and an enum are types.
        if (builder->nodes[value].node_type == AST_NODE_TYPE_PROCEDURE) {
            Wasm_Type pointer = wasm_type_make(WASM_VALUE_TYPE_PROCEDURE);
            pointer.definition = wasm_signature_canonical(builder, value);
            return pointer;
        }
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }
    case SEMANTIC_BINDING_KIND_GLOBAL:
        return wasm_global_type(builder, binding.target);
    case SEMANTIC_BINDING_KIND_JUMP_TARGET:
    case SEMANTIC_BINDING_KIND_NONE:
        assert(false);
        break;
    case SEMANTIC_BINDING_KIND_PARAMETER: {
        Ast_Node_Index type = builder->nodes[binding.target].first_child;
        return wasm_type_of_node(builder, type);
    }
    case SEMANTIC_BINDING_KIND_VARIABLE:
        return wasm_variable_type(builder, binding.target);
    }

    return wasm_type_make(WASM_VALUE_TYPE_NONE);
}

/**
 * Returns the procedure that `definition` binds to its name. The definition must not be of a
 * string, which has no procedure.
 */
static Ast_Node_Index wasm_procedure_of(Wasm_Builder const *builder, Ast_Node_Index definition) {
    assert(definition < builder->node_count);
    assert(builder->nodes[definition].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION);

    Ast_Node_Index procedure = builder->nodes[definition].first_child;
    assert(procedure < builder->node_count);
    assert(builder->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);
    return procedure;
}

/**
 * Returns the number of children of `parent`, which for a procedure includes its statements.
 */
static size_t wasm_children_count(Wasm_Builder const *builder, Ast_Node_Index parent) {
    assert(parent < builder->node_count);

    size_t count = 0;
    Ast_Node_Index child = builder->nodes[parent].first_child;
    // Every child is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && child != AST_NODE_INDEX_NONE; i += 1) {
        count += 1;
        child = builder->nodes[child].next_sibling;
    }

    assert(child == AST_NODE_INDEX_NONE);
    return count;
}

/**
 * Returns the number of parameters of `procedure`. They are its first children, before the
 * statements of the body.
 */
static size_t wasm_parameter_count(Wasm_Builder const *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);
    assert(builder->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    size_t count = 0;
    Ast_Node_Index child = builder->nodes[procedure].first_child;
    for (size_t i = 0; i < builder->node_count && child != AST_NODE_INDEX_NONE; i += 1) {
        if (builder->nodes[child].node_type != AST_NODE_TYPE_PARAMETER) {
            break;
        }
        count += 1;
        child = builder->nodes[child].next_sibling;
    }

    return count;
}

/**
 * Returns the number of WebAssembly values that the parameters of `procedure` take together,
 * which is more than the number of parameters when one is a `Str`. The types of the parameters
 * must be known.
 */
static size_t wasm_parameter_slot_count(Wasm_Builder const *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);
    assert(builder->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    size_t parameter_count = wasm_parameter_count(builder, procedure);
    size_t slot_count = 0;
    Ast_Node_Index parameter = builder->nodes[procedure].first_child;
    for (size_t i = 0; i < parameter_count; i += 1) {
        assert(parameter != AST_NODE_INDEX_NONE);
        Ast_Node const *parameter_node = &builder->nodes[parameter];

        slot_count += wasm_type_slot_count(builder, 
            wasm_type_of_node(builder, parameter_node->first_child));
        parameter = parameter_node->next_sibling;
    }

    return slot_count;
}

/**
 * Returns the index of the first local that holds the parameter at `position` of `procedure`. The
 * locals of a function are its parameters, in order, so that is the number of locals of the
 * parameters before it, which is not `position`, because a `Str` takes two locals. The types of
 * the parameters must be known.
 */
static size_t wasm_parameter_local_index(Wasm_Builder const *builder, Ast_Node_Index procedure,
                                         size_t position) {
    assert(procedure < builder->node_count);
    assert(position < wasm_parameter_count(builder, procedure));

    size_t local_index = 0;
    Ast_Node_Index parameter = builder->nodes[procedure].first_child;
    for (size_t i = 0; i < position; i += 1) {
        assert(parameter != AST_NODE_INDEX_NONE);
        Ast_Node const *parameter_node = &builder->nodes[parameter];

        local_index += wasm_type_slot_count(builder, 
            wasm_type_of_node(builder, parameter_node->first_child));
        parameter = parameter_node->next_sibling;
    }

    return local_index;
}

/**
 * Returns whether `node` is a type: the name of one, such as `Int`, a pointer type, such as `^Int`,
 * or an array type, such as `[3]Int`.
 */
static bool wasm_node_is_type(Wasm_Builder const *builder, Ast_Node_Index node) {
    assert(node < builder->node_count);

    return builder->nodes[node].node_type == AST_NODE_TYPE_TYPE_NAME ||
           builder->nodes[node].node_type == AST_NODE_TYPE_ARRAY_TYPE ||
           builder->nodes[node].node_type == AST_NODE_TYPE_POINTER_TYPE ||
           builder->nodes[node].node_type == AST_NODE_TYPE_PROCEDURE_TYPE ||
           builder->nodes[node].node_type == AST_NODE_TYPE_STRUCT_TYPE;
}

/**
 * Returns the text in the source that an error about the type `type` points at: the name of the
 * type, or the name of the type of the elements for an array type, or the name that the carets of
 * a pointer type are before. For a pointer to a procedure that is the name of the type of the first
 * parameter that the target does not have, the return type, or the keyword `proc`.
 */
static Str wasm_type_subject(Wasm_Builder const *builder, Ast_Node_Index type) {
    assert(wasm_node_is_type(builder, type));

    // An array type has the type of its elements as its child, which can be a pointer type, and a
    // pointer type has the rest of the type, so the name is at the bottom. Each step goes down one
    // level, so there are fewer steps than nodes.
    Ast_Node_Index current = type;
    for (size_t i = 0; i < builder->node_count &&
                       (builder->nodes[current].node_type == AST_NODE_TYPE_ARRAY_TYPE ||
                        builder->nodes[current].node_type == AST_NODE_TYPE_POINTER_TYPE);
         i += 1) {
        current = builder->nodes[current].first_child;
    }
    // A struct that is the type of a field has no name, so its first field stands for it.
    if (builder->nodes[current].node_type == AST_NODE_TYPE_STRUCT_TYPE) {
        return builder->nodes[builder->nodes[current].first_child].payload.field.name;
    }
    // A procedure type has no name either: the type of the first parameter or of the result that
    // the target does not have stands for it, and else the keyword or the result.
    if (builder->nodes[current].node_type == AST_NODE_TYPE_PROCEDURE_TYPE) {
        size_t parameter_count = wasm_signature_parameter_count(builder, current);
        for (size_t i = 0; i < parameter_count; i += 1) {
            Ast_Node_Index parameter = wasm_signature_parameter_type(builder, current, i);
            // The type of a parameter is a name or a pointer, which this function does not
            // recurse on any further.
            if (wasm_type_of_node(builder, parameter).kind == WASM_VALUE_TYPE_NONE) {
                return wasm_type_subject(builder, parameter);
            }
        }
        return builder->nodes[current].payload.procedure.return_type;
    }
    return builder->nodes[current].payload.type_name.name;
}

/**
 * Returns whether the for statement `statement` goes through the elements of an array or an array
 * slice, instead of through the numbers of a range.
 */
static bool wasm_for_is_each(Wasm_Builder const *builder, Ast_Node_Index statement) {
    assert(statement < builder->node_count);
    assert(builder->nodes[statement].node_type == AST_NODE_TYPE_FOR_STATEMENT);

    Ast_Node_Index first = builder->nodes[statement].first_child;
    return builder->nodes[first].node_type != AST_NODE_TYPE_RANGE;
}

/**
 * Returns whether `type` is an `I32` or a `U32`, the integers that are 32 bits in WebAssembly.
 */
static bool wasm_type_is_32_bit_integer(Wasm_Type type) {
    return type.kind == WASM_VALUE_TYPE_I32 || type.kind == WASM_VALUE_TYPE_U32;
}

/**
 * Writes the instructions of the bitwise operator `operation`, whose operands are on the stack. A
 * `Byte`, an `I32` and a `U32` are 32-bit integers, and the other types are 64-bit ones. The
 * result of two numbers of a type is a number of it, so nothing is done after the operator.
 */
static void wasm_bitwise_write(Wasm_Builder *builder, Ast_Node_Index operation) {
    assert(ast_node_type_is_bitwise(builder->nodes[operation].node_type));

    Wasm_Type type = wasm_bitwise_type(builder, operation);
    bool is_32 = type.kind == WASM_VALUE_TYPE_BYTE || wasm_type_is_32_bit_integer(type);
    switch (builder->nodes[operation].node_type) {
    case AST_NODE_TYPE_BITWISE_AND:
        wasm_write_byte(&builder->writer, is_32 ? WASM_OPCODE_I32_AND : WASM_OPCODE_I64_AND);
        break;
    case AST_NODE_TYPE_BITWISE_AND_NOT:
        // The bits of the second operand, which is on top, are flipped with an xor of -1, whose
        // bits are all set, and then the two are an and.
        if (is_32) {
            wasm_write_i32_const(&builder->writer, -1);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I32_XOR);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I32_AND);
        } else {
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
            wasm_write_signed(&builder->writer, -1);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_XOR);
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_AND);
        }
        break;
    case AST_NODE_TYPE_BITWISE_OR:
        wasm_write_byte(&builder->writer, is_32 ? WASM_OPCODE_I32_OR : WASM_OPCODE_I64_OR);
        break;
    case AST_NODE_TYPE_BITWISE_XOR:
        wasm_write_byte(&builder->writer, is_32 ? WASM_OPCODE_I32_XOR : WASM_OPCODE_I64_XOR);
        break;
    default:
        assert(false);
        break;
    }
}

/**
 * Writes the instructions of the shift `operation` of `procedure`, whose number and count are on
 * the stack. A `Byte`, an `I32` and a `U32` are 32-bit integers, and the others 64-bit ones, and
 * the count is any integer, which is kept in a local as a 64-bit one. A count below zero traps.
 * The shifts of WebAssembly take a count modulo the width, so a left shift and a right shift of an
 * unsigned number by as much as the width or more, which moves every bit out, choose 0 instead of
 * their result with `select`, and a right shift of a signed number takes the width less one
 * instead of such a count, which leaves its sign.
 */
static void wasm_shift_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                             Ast_Node_Index operation) {
    assert(ast_node_type_is_shift(builder->nodes[operation].node_type));

    Wasm_Writer *writer = &builder->writer;
    Wasm_Type type = wasm_shift_type(builder, operation);
    bool is_32 = type.kind == WASM_VALUE_TYPE_BYTE || wasm_type_is_32_bit_integer(type);
    Wasm_Type count_type =
        wasm_expression_type(builder, builder->nodes[operation].last_child);
    bool is_signed_count = count_type.kind == WASM_VALUE_TYPE_INT ||
                           count_type.kind == WASM_VALUE_TYPE_I32 ||
                           count_type.kind == WASM_VALUE_TYPE_I64;
    if (count_type.kind == WASM_VALUE_TYPE_I32) {
        wasm_write_byte(writer, WASM_OPCODE_I64_EXTEND_I32_S);
    } else if (count_type.kind == WASM_VALUE_TYPE_U32 ||
               count_type.kind == WASM_VALUE_TYPE_BYTE) {
        wasm_write_byte(writer, WASM_OPCODE_I64_EXTEND_I32_U);
    }
    size_t count = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_64);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, count);
    if (is_signed_count) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
        wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(writer, 0);
        wasm_write_byte(writer, WASM_OPCODE_I64_LT_S);
        wasm_structured_trap(builder);
    }

    int64_t width = is_32 ? 32 : 64;
    bool is_signed = type.kind == WASM_VALUE_TYPE_INT || type.kind == WASM_VALUE_TYPE_I32 ||
                     type.kind == WASM_VALUE_TYPE_I64;
    if (builder->nodes[operation].node_type == AST_NODE_TYPE_SHIFT_RIGHT && is_signed) {
        // The count when it is below the width, and the width less one otherwise.
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
        wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(writer, width - 1);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
        wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(writer, width);
        wasm_write_byte(writer, WASM_OPCODE_I64_LT_U);
        wasm_write_byte(writer, WASM_OPCODE_SELECT);
        if (is_32) {
            wasm_write_byte(writer, WASM_OPCODE_I32_WRAP_I64);
            wasm_write_byte(writer, WASM_OPCODE_I32_SHR_S);
        } else {
            wasm_write_byte(writer, WASM_OPCODE_I64_SHR_S);
        }
        return;
    }

    // The number is on the stack, and the count is put on it again, as wide as the number.
    bool is_left = builder->nodes[operation].node_type == AST_NODE_TYPE_SHIFT_LEFT;
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
    if (is_32) {
        wasm_write_byte(writer, WASM_OPCODE_I32_WRAP_I64);
        wasm_write_byte(writer, is_left ? WASM_OPCODE_I32_SHL : WASM_OPCODE_I32_SHR_U);
        wasm_write_i32_const(writer, 0);
    } else {
        wasm_write_byte(writer, is_left ? WASM_OPCODE_I64_SHL : WASM_OPCODE_I64_SHR_U);
        wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(writer, 0);
    }
    // The result is chosen when the count is below the width, which a count is as an unsigned
    // number, so that a huge `U64` is above it.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, width);
    wasm_write_byte(writer, WASM_OPCODE_I64_LT_U);
    wasm_write_byte(writer, WASM_OPCODE_SELECT);
    if (type.kind == WASM_VALUE_TYPE_BYTE) {
        wasm_write_i32_const(writer, UINT8_MAX);
        wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    }
}

/**
 * Returns the instruction that divides two integers of `type`: signed for the types with a sign,
 * and unsigned for a `U32` and a `U64`.
 */
static byte wasm_division_opcode(Wasm_Type type) {
    switch (type.kind) {
    case WASM_VALUE_TYPE_I32:
        return WASM_OPCODE_I32_DIV_S;
    case WASM_VALUE_TYPE_U32:
        return WASM_OPCODE_I32_DIV_U;
    case WASM_VALUE_TYPE_U64:
        return WASM_OPCODE_I64_DIV_U;
    default:
        return WASM_OPCODE_I64_DIV_S;
    }
}

/**
 * Returns the instruction that gives the modulo of two integers of `type`, what is left of the
 * division that truncates: signed for the types with a sign, and unsigned for a `U32` and a `U64`.
 * It traps for a division by zero, and the smallest number modulo -1 is 0.
 */
static byte wasm_modulo_opcode(Wasm_Type type) {
    switch (type.kind) {
    case WASM_VALUE_TYPE_I32:
        return WASM_OPCODE_I32_REM_S;
    case WASM_VALUE_TYPE_U32:
        return WASM_OPCODE_I32_REM_U;
    case WASM_VALUE_TYPE_U64:
        return WASM_OPCODE_I64_REM_U;
    default:
        return WASM_OPCODE_I64_REM_S;
    }
}

/**
 * Writes the instructions of the remainder `operation` of `procedure`, whose operands are on the
 * stack: what is left of the division that rounds down. For the unsigned types it is the modulo.
 * For a signed one the divisor and the modulo are kept in locals, and `select` takes their sum
 * when the modulo is not zero and the sign of the two differs, and the modulo otherwise.
 */
static void wasm_remainder_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                                 Ast_Node_Index operation) {
    assert(builder->nodes[operation].node_type == AST_NODE_TYPE_REMAINDER);

    Wasm_Writer *writer = &builder->writer;
    Wasm_Type type = wasm_arithmetic_type(builder, operation);
    byte modulo = wasm_modulo_opcode(type);
    if (type.kind == WASM_VALUE_TYPE_U32 || type.kind == WASM_VALUE_TYPE_U64) {
        wasm_write_byte(writer, modulo);
        return;
    }

    bool is_32 = type.kind == WASM_VALUE_TYPE_I32;
    size_t divisor = wasm_scratch_local_index(builder, procedure,
                                              is_32 ? WASM_SCRATCH_FIRST : WASM_SCRATCH_LOW);
    size_t left = wasm_scratch_local_index(builder, procedure,
                                           is_32 ? WASM_SCRATCH_SECOND : WASM_SCRATCH_HIGH);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, divisor);
    wasm_write_byte(writer, modulo);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, left);
    // The two values that `select` chooses from: the sum, and the modulo.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, left);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, divisor);
    wasm_write_byte(writer, is_32 ? WASM_OPCODE_I32_ADD : WASM_OPCODE_I64_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, left);
    // The condition: the modulo is not zero, and an xor of it and the divisor is below zero,
    // which it is when their signs differ.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, left);
    if (is_32) {
        wasm_write_i32_const(writer, 0);
        wasm_write_byte(writer, WASM_OPCODE_I32_NE);
    } else {
        wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(writer, 0);
        wasm_write_byte(writer, WASM_OPCODE_I64_NE);
    }
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, left);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, divisor);
    if (is_32) {
        wasm_write_byte(writer, WASM_OPCODE_I32_XOR);
        wasm_write_i32_const(writer, 0);
        wasm_write_byte(writer, WASM_OPCODE_I32_LT_S);
    } else {
        wasm_write_byte(writer, WASM_OPCODE_I64_XOR);
        wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(writer, 0);
        wasm_write_byte(writer, WASM_OPCODE_I64_LT_S);
    }
    wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    wasm_write_byte(writer, WASM_OPCODE_SELECT);
}

/**
 * Returns the instruction that applies the operator of the assignment `node_type`, such as `-=`, to
 * two values of `type`, which is `Int` or a float type.
 */
static byte wasm_assignment_opcode(Ast_Node_Type node_type, Wasm_Type type) {
    assert(node_type != AST_NODE_TYPE_ASSIGNMENT);
    assert(type.kind == WASM_VALUE_TYPE_INT || type.kind == WASM_VALUE_TYPE_I32 ||
           type.kind == WASM_VALUE_TYPE_I64 || type.kind == WASM_VALUE_TYPE_U32 ||
           type.kind == WASM_VALUE_TYPE_U64 || wasm_type_is_float(type));

    if (wasm_type_is_float(type)) {
        return wasm_float_operation_opcode(node_type, type);
    }
    // An `I32` is a 32-bit integer, whose operations wrap around in 32 bits, as those of an `Int`
    // do in 64. A division of the smallest number by -1 traps, as it does for an `Int`.
    bool is_32 = wasm_type_is_32_bit_integer(type);
    if (node_type == AST_NODE_TYPE_DIVISION_ASSIGNMENT) {
        return wasm_division_opcode(type);
    }
    if (node_type == AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT) {
        return is_32 ? WASM_OPCODE_I32_MUL : WASM_OPCODE_I64_MUL;
    }
    if (node_type == AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT) {
        return is_32 ? WASM_OPCODE_I32_SUB : WASM_OPCODE_I64_SUB;
    }
    assert(node_type == AST_NODE_TYPE_ADDITION_ASSIGNMENT);
    return is_32 ? WASM_OPCODE_I32_ADD : WASM_OPCODE_I64_ADD;
}

/**
 * Writes an instruction with a local as its immediate, such as `local.get`.
 */
static void wasm_write_local_instruction(Wasm_Writer *writer, byte opcode, size_t local_index) {
    assert(opcode == WASM_OPCODE_LOCAL_GET || opcode == WASM_OPCODE_LOCAL_SET ||
           opcode == WASM_OPCODE_LOCAL_TEE);

    wasm_write_byte(writer, opcode);
    wasm_write_unsigned(writer, local_index);
}

/**
 * Writes `i32.const` and its number.
 */
static void wasm_write_i32_const(Wasm_Writer *writer, int64_t number) {
    assert(number >= INT32_MIN);
    assert(number <= INT32_MAX);

    wasm_write_byte(writer, WASM_OPCODE_I32_CONST);
    wasm_write_signed(writer, number);
}

/**
 * Writes `f32.const` and its number, as the 4 bytes of the float, least significant first. The
 * number is rounded to the nearest float, which is no change for the value of a constant of type
 * `F32`, see `constant_is_f32`.
 */
static void wasm_write_f32_const(Wasm_Writer *writer, double number) {
    float single = (float)number;
    uint32_t bits = 0;
    memcpy(&bits, &single, sizeof(bits));

    wasm_write_byte(writer, WASM_OPCODE_F32_CONST);
    for (size_t i = 0; i < sizeof(bits); i += 1) {
        wasm_write_byte(writer, (byte)(bits >> (8 * i)));
    }
}

/**
 * Writes `f64.const` and its number, as the 8 bytes of the float, least significant first.
 */
static void wasm_write_f64_const(Wasm_Writer *writer, double number) {
    uint64_t bits = 0;
    memcpy(&bits, &number, sizeof(bits));

    wasm_write_byte(writer, WASM_OPCODE_F64_CONST);
    for (size_t i = 0; i < sizeof(bits); i += 1) {
        wasm_write_byte(writer, (byte)(bits >> (8 * i)));
    }
}

/**
 * Writes `f32.const` or `f64.const` of `number`, as the float type `type` says.
 */
static void wasm_write_float_const(Wasm_Writer *writer, Wasm_Type type, double number) {
    assert(wasm_type_is_float(type));

    if (type.kind == WASM_VALUE_TYPE_F64) {
        wasm_write_f64_const(writer, number);
    } else {
        wasm_write_f32_const(writer, number);
    }
}

/**
 * Writes the load or the store of an `Int`, of a float or of a 32-bit value at the address on the
 * stack plus `offset_bytes`. The alignment is the size of the value, which is as high as the
 * instruction allows, because the stack and the elements are aligned.
 */
static void wasm_write_memory_instruction(Wasm_Writer *writer, byte opcode,
                                          uint64_t offset_bytes) {
    assert(opcode == WASM_OPCODE_I64_LOAD || opcode == WASM_OPCODE_I64_STORE ||
           opcode == WASM_OPCODE_I32_LOAD || opcode == WASM_OPCODE_I32_STORE ||
           opcode == WASM_OPCODE_F32_LOAD || opcode == WASM_OPCODE_F32_STORE ||
           opcode == WASM_OPCODE_F64_LOAD || opcode == WASM_OPCODE_F64_STORE ||
           opcode == WASM_OPCODE_I32_LOAD8_U || opcode == WASM_OPCODE_I32_STORE8 ||
           opcode == WASM_OPCODE_I32_LOAD8_S || opcode == WASM_OPCODE_I32_LOAD16_S ||
           opcode == WASM_OPCODE_I32_LOAD16_U || opcode == WASM_OPCODE_I32_STORE16);

    wasm_write_byte(writer, opcode);
    if (opcode == WASM_OPCODE_I32_LOAD8_U || opcode == WASM_OPCODE_I32_STORE8 ||
        opcode == WASM_OPCODE_I32_LOAD8_S) {
        wasm_write_unsigned(writer, 0);
    } else if (opcode == WASM_OPCODE_I32_LOAD16_S || opcode == WASM_OPCODE_I32_LOAD16_U ||
               opcode == WASM_OPCODE_I32_STORE16) {
        wasm_write_unsigned(writer, 1);
    } else if (opcode == WASM_OPCODE_I32_LOAD || opcode == WASM_OPCODE_I32_STORE ||
               opcode == WASM_OPCODE_F32_LOAD || opcode == WASM_OPCODE_F32_STORE) {
        wasm_write_unsigned(writer, 2);
    } else {
        wasm_write_unsigned(writer, WASM_ELEMENT_SIZE_SHIFT);
    }
    wasm_write_unsigned(writer, offset_bytes);
}

/**
 * Writes an `if` that traps, so that the instructions before it, which leave a 32-bit integer
 * that is not zero when something is wrong, stop the program instead of going on.
 */
static void wasm_structured_trap(Wasm_Builder *builder) {
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_byte(&builder->writer, WASM_OPCODE_UNREACHABLE);
    wasm_write_byte(&builder->writer, WASM_OPCODE_END);
}

/**
 * Returns the first child of `expression` that is part of its value, which is its first child
 * unless it is an array literal. The first child of an array literal is its type, which is
 * not code.
 */
static Ast_Node_Index wasm_expression_child_first(Wasm_Builder const *builder,
                                                  Ast_Node_Index expression) {
    assert(expression < builder->node_count);

    Ast_Node const *node = &builder->nodes[expression];
    if (node->node_type == AST_NODE_TYPE_ARRAY_LITERAL) {
        assert(node->first_child != AST_NODE_INDEX_NONE);
        return builder->nodes[node->first_child].next_sibling;
    }
    // The first child of `make` is the type of what it makes, which is not code.
    if (wasm_call_is_make(builder, expression)) {
        if (node->first_child == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        return builder->nodes[node->first_child].next_sibling;
    }
    // A field access, a struct literal and the address of something are written as a whole by their
    // own functions, which write their children as they need them, and not in the order of the
    // tree: the operand of `@` is a place, and is not loaded.
    // The child of `type_info_of` is a type, which is not code.
    if (node->node_type == AST_NODE_TYPE_ADDRESS_OF ||
        node->node_type == AST_NODE_TYPE_FIELD_ACCESS ||
        node->node_type == AST_NODE_TYPE_STRUCT_LITERAL ||
        node->node_type == AST_NODE_TYPE_TYPE_INFO_OF) {
        return AST_NODE_INDEX_NONE;
    }
    return node->first_child;
}

/**
 * Returns whether the procedure has anything that uses the locals of `Wasm_Scratch`: an array
 * literal, a subscript, a slice, a for statement over the elements of an array, or a pointer that
 * is followed, also by a field access, or whose address is taken, which are loads and stores of
 * memory like the others, and need the frame for the variables that have an address.
 */
static bool wasm_procedure_uses_arrays(Wasm_Builder const *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);

    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    for (Ast_Node_Index node = procedure + 1; node < end; node += 1) {
        Ast_Node_Type node_type = builder->nodes[node].node_type;
        if (node_type == AST_NODE_TYPE_ARRAY_LITERAL || node_type == AST_NODE_TYPE_SLICE ||
            node_type == AST_NODE_TYPE_SUBSCRIPT || node_type == AST_NODE_TYPE_ADDRESS_OF ||
            node_type == AST_NODE_TYPE_DEREFERENCE || wasm_cast_is_array(builder, node)) {
            return true;
        }
        // A shift keeps its count in a scratch local, a remainder its divisor, and a division of
        // small signed integers its result.
        if (ast_node_type_is_shift(node_type) || node_type == AST_NODE_TYPE_REMAINDER ||
            node_type == AST_NODE_TYPE_DIVISION ||
            node_type == AST_NODE_TYPE_DIVISION_ASSIGNMENT) {
            return true;
        }
        // `length_of` keeps the length of its argument in a scratch local.
        if (node_type == AST_NODE_TYPE_CALL && wasm_call_is_built_in(builder, node)) {
            return true;
        }
        // The comparison of two strings keeps where it is in them in scratch locals.
        if (node_type == AST_NODE_TYPE_COMPARISON &&
            (wasm_comparison_is_of_strings(builder, node) ||
             wasm_comparison_is_of_sequences(builder, node))) {
            return true;
        }
        // A field of a pointer to a struct is in memory, though no `^` is written.
        if (node_type == AST_NODE_TYPE_FIELD_ACCESS &&
            not wasm_type_info_access_is(builder, node) &&
            wasm_field_path(builder, node).is_through_pointer) {
            return true;
        }
        if (node_type == AST_NODE_TYPE_FOR_STATEMENT && wasm_for_is_each(builder, node)) {
            return true;
        }
        // A dynamic array that is kept whole is in memory, and one that is returned from a field
        // is read at the address of the field.
        if (wasm_variable_is_in_memory(builder, node) ||
            (node_type == AST_NODE_TYPE_RETURN_STATEMENT &&
             wasm_signature_returns_dynamic(builder, procedure))) {
            return true;
        }
    }

    return false;
}

/**
 * Returns the number of locals that the parameters and the variables of `procedure` take, which
 * is the index of the first local after them. The types of both must be known.
 */
static size_t wasm_variable_locals_end(Wasm_Builder const *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);

    size_t local_index = wasm_parameter_slot_count(builder, procedure);
    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    for (Ast_Node_Index statement = procedure + 1; statement < end; statement += 1) {
        if (wasm_node_has_locals(builder->nodes[statement].node_type)) {
            local_index += wasm_variable_slot_count(builder, statement);
        }
    }

    return local_index;
}

/**
 * Returns whether nodes of `node_type` have locals of their own, after the parameters, in the
 * order of the source: a variable definition, a for statement for its iterator, and a match
 * statement for its subject, see `wasm_variable_slot_count`.
 */
static bool wasm_node_has_locals(Ast_Node_Type node_type) {
    return node_type == AST_NODE_TYPE_FOR_STATEMENT ||
           node_type == AST_NODE_TYPE_MATCH_STATEMENT ||
           node_type == AST_NODE_TYPE_VARIABLE_DEFINITION;
}

/**
 * Returns the index of the local `scratch` of `procedure`, which comes after its parameters and
 * its variables. The procedure must use arrays.
 */
static size_t wasm_scratch_local_index(Wasm_Builder const *builder, Ast_Node_Index procedure,
                                       Wasm_Scratch scratch) {
    assert(wasm_procedure_uses_arrays(builder, procedure));

    return wasm_variable_locals_end(builder, procedure) + (size_t)scratch;
}

/**
 * Returns whether the procedure needs a frame: it has an array literal, or a variable whose address
 * is taken, because both are in memory.
 */
static bool wasm_frame_is_needed(Wasm_Builder const *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);

    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    for (Ast_Node_Index node = procedure + 1; node < end; node += 1) {
        if (builder->nodes[node].node_type == AST_NODE_TYPE_ARRAY_LITERAL ||
            wasm_cast_is_array(builder, node) || wasm_variable_is_in_memory(builder, node)) {
            return true;
        }
    }

    return false;
}

/**
 * Returns the size in bytes of the frame of `procedure`: the elements of its array literals
 * together, and then the variables whose address is taken. Each literal has room for its elements,
 * whether it is a variable or only a value that is used once, and a literal that is evaluated
 * again, for example in a loop, is put in the same place again. Each variable has a place of its
 * own, also when it is in a block, see `wasm_variable_frame_offset`.
 */
static size_t wasm_frame_size_bytes(Wasm_Builder const *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);

    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    return wasm_variable_frame_offset(builder, procedure, end);
}

/**
 * Returns whether a field of `variable` is destroyed, as in `destroy(list.items)`, which empties the
 * dynamic array at its address.
 */
static bool wasm_variable_field_is_destroyed(Wasm_Builder const *builder, Ast_Node_Index variable) {
    // The statements that can name the variable are after it, before the next constant.
    for (Ast_Node_Index node = variable + 1;
         node < builder->node_count &&
         builder->nodes[node].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION;
         node += 1) {
        if (builder->nodes[node].node_type != AST_NODE_TYPE_CALL ||
            not wasm_call_is_destroy(builder, node)) {
            continue;
        }
        Ast_Node_Index target = builder->nodes[node].first_child;
        if (target == AST_NODE_INDEX_NONE ||
            builder->nodes[target].node_type != AST_NODE_TYPE_FIELD_ACCESS) {
            continue;
        }
        // Every step goes to a child, which is after its parent, so the walk ends.
        while (builder->nodes[target].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
            target = builder->nodes[target].first_child;
        }
        if (builder->nodes[target].node_type == AST_NODE_TYPE_IDENTIFIER &&
            builder->bindings[target].kind == SEMANTIC_BINDING_KIND_VARIABLE &&
            builder->bindings[target].target == variable) {
            return true;
        }
    }
    return false;
}

/**
 * Returns whether `variable` is kept in the frame of its procedure and not in locals, which it is
 * when it is a variable definition whose address is taken, as in `@x`. The analysis found out, see
 * `Semantic_Binding`. A WebAssembly local has no address, so such a variable is in memory like the
 * elements of an array. The iterator of a for statement is never, because it cannot be assigned
 * to, and so its address is not taken.
 */
static bool wasm_variable_is_in_memory(Wasm_Builder const *builder, Ast_Node_Index variable) {
    assert(variable < builder->node_count);

    // A dynamic array that `make` made, or that a call returned, is kept whole, with the values
    // that `destroy` needs.
    if (builder->nodes[variable].node_type != AST_NODE_TYPE_VARIABLE_DEFINITION) {
        return false;
    }
    if (builder->bindings[variable].is_address_taken || wasm_variable_is_made(builder, variable) ||
        wasm_variable_field_is_destroyed(builder, variable)) {
        return true;
    }
    // A struct that has an array holds its elements, which are bytes in memory, so it is kept
    // there too, and its array value is the address of them.
    Wasm_Type type = wasm_variable_type(builder, variable);
    return type.kind == WASM_VALUE_TYPE_STRUCT && wasm_type_has_array(builder, type, 0);
}

/**
 * Returns whether a value of `type` is a struct that has a field that is an array of a length that
 * is written, or has a struct that does, at any depth that `WASM_STRUCT_DEPTH_MAX` allows. Such a
 * struct has its elements in it, which no WebAssembly value can hold, so a value of it is the
 * address of each of its arrays together with its other values, and the struct itself is kept in
 * memory, where it is copied byte by byte.
 */
static bool wasm_type_has_array(Wasm_Builder const *builder, Wasm_Type type, size_t depth) {
    if (type.kind != WASM_VALUE_TYPE_STRUCT || depth >= WASM_STRUCT_DEPTH_MAX) {
        return false;
    }
    Ast_Node_Index field = builder->nodes[type.definition].first_child;
    // Every field is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && field != AST_NODE_INDEX_NONE; i += 1) {
        Wasm_Type field_type = wasm_type_of_node(builder, builder->nodes[field].first_child);
        if (field_type.kind == WASM_VALUE_TYPE_ARRAY ||
            wasm_type_has_array(builder, field_type, depth + 1)) {
            return true;
        }
        field = builder->nodes[field].next_sibling;
    }
    return false;
}

/**
 * Returns `bytes` rounded up to a multiple of the size of a slot, so that whatever comes after
 * it in the frame is aligned, also after an array of bytes.
 */
static size_t wasm_frame_round_up(size_t bytes) {
    return (bytes + WASM_ELEMENT_SIZE_BYTES - 1) / WASM_ELEMENT_SIZE_BYTES *
           WASM_ELEMENT_SIZE_BYTES;
}

/**
 * Returns the offset from the start of the frame of `procedure` of the variable `variable`, which
 * must be kept in the frame, see `wasm_variable_is_in_memory`. The variables come after the
 * elements of the array literals, one after the other in the order of the source, also the ones in
 * blocks, and take as many bytes as `wasm_type_stride_bytes` says. `variable` can be the end of
 * the procedure, which is the size of the frame.
 */
static size_t wasm_variable_frame_offset(Wasm_Builder const *builder, Ast_Node_Index procedure,
                                         Ast_Node_Index variable) {
    assert(procedure < builder->node_count);
    assert(variable > procedure);
    assert(variable <= builder->node_count);

    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    assert(variable <= end);

    size_t offset_bytes = wasm_frame_literal_offset(builder, procedure, end);
    for (Ast_Node_Index node = procedure + 1; node < variable; node += 1) {
        if (not wasm_variable_is_in_memory(builder, node)) {
            continue;
        }
        // A type that the target does not have takes none, since it is rejected when it is written.
        Wasm_Type type = wasm_variable_type(builder, node);
        if (type.kind == WASM_VALUE_TYPE_NONE) {
            continue;
        }
        offset_bytes += wasm_frame_round_up(wasm_type_stride_bytes(builder, type));
    }

    return offset_bytes;
}

/**
 * Writes the instructions that push the address of the variable `variable` of `procedure`, which is
 * kept in the frame, plus `offset_bytes`: the frame, and the offset of the variable in it.
 */
static void wasm_variable_address_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                                        Ast_Node_Index variable, size_t offset_bytes) {
    assert(procedure < builder->node_count);
    assert(wasm_variable_is_in_memory(builder, variable));
    assert(offset_bytes <= WASM_STACK_SIZE_BYTES);

    size_t total_bytes = wasm_variable_frame_offset(builder, procedure, variable) + offset_bytes;
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET,
                                 wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME));
    if (total_bytes > 0) {
        wasm_write_i32_const(&builder->writer, (int64_t)total_bytes);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
    }
}

/**
 * Writes the instructions that trap when the pointer on top of the stack is null, which is zero and
 * the value of a pointer that was not given one, and leave it on the stack otherwise. The address
 * zero is where the strings start, so without the check a null pointer would read them instead of
 * stopping the program. The pointer is held in a scratch local for the test, between instructions
 * that follow each other only.
 */
static void wasm_pointer_check_write(Wasm_Builder *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);
    assert(wasm_procedure_uses_arrays(builder, procedure));

    size_t held = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);

    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_TEE, held);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_EQZ);
    wasm_structured_trap(builder);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, held);
}

/**
 * Returns the offset from the start of the frame of `procedure` of the elements of the array
 * literal `literal`, which is the size of the array literals before it. `literal` can be the end of
 * the procedure, which is the size of all of them. An array literal takes room for each of its
 * elements, and an element takes as many bytes as `wasm_type_stride_bytes` says. A literal with an
 * element type that the target does not have takes none, since it is rejected when it is written.
 */
static size_t wasm_frame_literal_offset(Wasm_Builder const *builder, Ast_Node_Index procedure,
                                        Ast_Node_Index literal) {
    assert(procedure < builder->node_count);
    assert(literal > procedure);
    assert(literal <= builder->node_count);

    size_t offset_bytes = 0;
    for (Ast_Node_Index node = procedure + 1; node < literal; node += 1) {
        // The 4 bytes that a cast makes are rounded up like the elements of a literal.
        if (wasm_cast_is_array(builder, node)) {
            offset_bytes += wasm_frame_round_up(4);
            continue;
        }
        if (builder->nodes[node].node_type != AST_NODE_TYPE_ARRAY_LITERAL) {
            continue;
        }
        Wasm_Type array_type = wasm_type_of_node(builder, builder->nodes[node].first_child);
        if (array_type.kind == WASM_VALUE_TYPE_NONE) {
            continue;
        }

        size_t element_count = wasm_array_literal_count(builder, node);
        offset_bytes += wasm_frame_round_up(
            element_count * wasm_type_stride_bytes(builder, wasm_type_element(array_type)));
    }

    return offset_bytes;
}

/**
 * Writes the start of a procedure that has a frame: it makes room for the elements of all the array
 * literals and for the variables whose address is taken by moving the stack pointer down, and
 * keeps where they are in a local, so that the address of an array literal or of a variable is that
 * plus its offset. A recursion that goes too deep would move
 * the pointer into the data, so the new pointer is compared with the end of the stack, as a signed
 * number because a frame larger than the pointer gives a negative one, and traps if it is lower.
 * The pointer goes back when the procedure returns, see `wasm_frame_leave`. A procedure without
 * array literals and without variables whose address is taken writes nothing.
 */
static void wasm_frame_enter(Wasm_Builder *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);

    if (not wasm_frame_is_needed(builder, procedure)) {
        return;
    }
    assert(builder->has_stack);

    size_t frame_size_bytes = wasm_frame_size_bytes(builder, procedure);
    assert(frame_size_bytes <= WASM_STACK_SIZE_BYTES);
    size_t frame_local = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME);

    wasm_write_byte(&builder->writer, WASM_OPCODE_GLOBAL_GET);
    wasm_write_unsigned(&builder->writer, wasm_stack_global_index(builder));
    wasm_write_i32_const(&builder->writer, (int64_t)frame_size_bytes);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_SUB);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_TEE, frame_local);
    wasm_write_i32_const(&builder->writer, (int64_t)builder->stack_limit_bytes);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_LT_S);
    wasm_structured_trap(builder);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, frame_local);
    wasm_write_byte(&builder->writer, WASM_OPCODE_GLOBAL_SET);
    wasm_write_unsigned(&builder->writer, wasm_stack_global_index(builder));
}

/**
 * Writes the instructions that give the frame of `procedure` back, by moving the stack pointer up
 * to where it was. They leave the stack of values as it is, so they can come after the value of a
 * `return`. A procedure without a frame writes nothing.
 */
static void wasm_frame_leave(Wasm_Builder *builder, Ast_Node_Index procedure) {
    assert(procedure < builder->node_count);

    if (not wasm_frame_is_needed(builder, procedure)) {
        return;
    }
    assert(builder->has_stack);

    size_t frame_local = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, frame_local);
    wasm_write_i32_const(&builder->writer, (int64_t)wasm_frame_size_bytes(builder, procedure));
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
    wasm_write_byte(&builder->writer, WASM_OPCODE_GLOBAL_SET);
    wasm_write_unsigned(&builder->writer, wasm_stack_global_index(builder));
}

/**
 * Returns the number of elements of the array literal `literal`: the children after its type, or the
 * length of its type for `[3]Int { .. = 0 }`, whose one child is the value of all of them.
 */
static size_t wasm_array_literal_count(Wasm_Builder const *builder, Ast_Node_Index literal) {
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_ARRAY_LITERAL);

    if (builder->nodes[literal].payload.array_literal.is_fill) {
        Ast_Node_Index type = builder->nodes[literal].first_child;
        assert(builder->nodes[type].payload.array_type.length_kind == AST_ARRAY_LENGTH_FIXED);
        return (size_t)builder->nodes[type].payload.array_type.length;
    }
    // The first child is the type, which is not an element.
    return wasm_children_count(builder, literal) - 1;
}

/**
 * Returns the number of elements of the array that `expression` is, which is an array literal or a
 * name that stands for a variable that was given one. The length of an array is not part of its
 * value at run time, only of the program, so the code that needs it, for example for a bounds
 * check, writes it as a constant. The variable was checked by `wasm_variables_check`.
 */
static size_t wasm_array_length(Wasm_Builder const *builder, Ast_Node_Index expression) {
    assert(expression < builder->node_count);

    Ast_Node_Index current = expression;
    // Each step follows a name to the value of its variable, which is above it, so there are fewer
    // steps than nodes.
    for (size_t i = 0; i < builder->node_count; i += 1) {
        if (builder->nodes[current].node_type == AST_NODE_TYPE_ARRAY_LITERAL) {
            return wasm_array_literal_count(builder, current);
        }
        // The array that a cast makes of a rune has the 4 bytes of the encoding.
        if (wasm_cast_is_array(builder, current)) {
            return 4;
        }
        // The members of an enum are as many as the enum has.
        if (wasm_type_info_access_is(builder, current)) {
            return wasm_type_info_member_count(builder, current);
        }

        // An array that is a field of a struct has its length in its type.
        if (builder->nodes[current].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
            Wasm_Type field_type = wasm_expression_type(builder, current);
            assert(field_type.kind == WASM_VALUE_TYPE_ARRAY && field_type.length >= 0);
            return (size_t)field_type.length;
        }

        assert(builder->nodes[current].node_type == AST_NODE_TYPE_IDENTIFIER);
        Semantic_Binding binding = builder->bindings[current];
        // A global variable is given its array by `type_info_of`, which is its value.
        if (binding.kind == SEMANTIC_BINDING_KIND_GLOBAL) {
            current = wasm_global_value(builder, binding.target);
            continue;
        }
        assert(binding.kind == SEMANTIC_BINDING_KIND_VARIABLE);
        assert(builder->nodes[binding.target].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION);
        current = builder->nodes[binding.target].last_child;
    }

    // Unreachable: a chain of variables is shorter than the number of nodes.
    assert(false);
    return 0;
}

/**
 * Returns the number of elements of `expression`, an array or an array slice that was written
 * already, when it is known when the program is compiled, and -1 when it is not. It is known for an
 * array, for a slice whose bounds are constants, and for a slice without a high bound when the
 * length of what is sliced is known and the low bound is a constant. The length of a slice that a
 * variable holds is not followed. Bounds that are outside of what is sliced give -1 or a number
 * that is never used, because slicing traps when the program runs.
 */
static int64_t wasm_range_length_known(Wasm_Builder const *builder, Ast_Node_Index expression) {
    assert(expression < builder->node_count);

    // A bound is limited so that the sums of bounds cannot overflow, and no array is this long.
    int64_t const bound_max = INT32_MAX;

    Ast_Node_Index current = expression;
    int64_t skipped_count = 0;
    // Each step goes to what is sliced, so there are fewer steps than nodes.
    for (size_t i = 0; i < builder->node_count; i += 1) {
        Ast_Node const *node = &builder->nodes[current];
        if (node->node_type != AST_NODE_TYPE_SLICE) {
            if (wasm_expression_type(builder, current).kind != WASM_VALUE_TYPE_ARRAY) {
                return -1;
            }
            int64_t count = (int64_t)wasm_array_length(builder, current) - skipped_count;
            if (count < 0) {
                return -1;
            }
            return count;
        }

        Ast_Node_Index base = node->first_child;
        Ast_Node_Index low = builder->nodes[base].next_sibling;
        Constant_Value low_value = builder->constants[low];
        if (low_value.status != CONSTANT_STATUS_OK || low_value.integer < 0 ||
            low_value.integer > bound_max) {
            return -1;
        }
        if (not node->payload.slice.is_end_omitted) {
            Constant_Value end_value = builder->constants[node->last_child];
            if (end_value.status != CONSTANT_STATUS_OK || end_value.integer < 0 ||
                end_value.integer > bound_max) {
                return -1;
            }
            int64_t count = end_value.integer - low_value.integer - skipped_count;
            if (count < 0) {
                return -1;
            }
            return count;
        }
        skipped_count += low_value.integer;
        if (skipped_count > bound_max) {
            return -1;
        }
        current = base;
    }

    // Unreachable: a chain of slices is shorter than the number of nodes.
    assert(false);
    return -1;
}

/**
 * Writes the length of `expression` if it is an array, after its address, so that the two are an
 * array slice of all of its elements. Everything that works on the elements takes an array slice,
 * so an array is made into one where it is given to something that does.
 */
static void wasm_array_decay(Wasm_Builder *builder, Ast_Node_Index expression) {
    assert(expression < builder->node_count);

    if (wasm_expression_type(builder, expression).kind == WASM_VALUE_TYPE_ARRAY) {
        wasm_write_i32_const(&builder->writer, (int64_t)wasm_array_length(builder, expression));
    }
}

/**
 * Writes the instructions that move forward over `count` characters of a string, which is a number
 * of code points: the local `next` has the address of the next byte and `end` the address after the
 * last one, and `next` is moved to the first byte of the character that comes after them. A
 * character is its first byte, which does not have the bits 10 at the top, and the bytes after it
 * that do, so one step goes over a byte and then over the bytes that continue it. The program traps
 * when the string has fewer characters than that, but not for exactly as many, which leaves `next`
 * at the end. `count` is an `i64` local, which is counted as unsigned, so a negative number is a
 * very large one, and traps too. `count` is changed.
 */
static void wasm_utf8_skip_write(Wasm_Builder *builder, size_t next, size_t end, size_t count) {
    Wasm_Writer *writer = &builder->writer;

    // Label 0 is the loop and label 1 the block around it.
    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, 0);
    wasm_write_byte(writer, WASM_OPCODE_I64_EQ);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_structured_trap(builder);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    // The bytes that continue the character, which end the inner loop at the end of the string or
    // at the first byte that does not have the bits 10 at the top.
    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_i32_const(writer, 0xC0);
    wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    wasm_write_i32_const(writer, 0x80);
    wasm_write_byte(writer, WASM_OPCODE_I32_NE);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I64_SUB);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, count);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
}

/**
 * Writes the instructions that decode the character whose first byte is at the address in the local
 * `next`, which must be the start of a character in a string that is valid UTF-8: its code point is
 * put in the local `value`, and `next` is moved to the address after it. The first byte says how
 * many bytes continue it, which is none below 0xC0, one below 0xE0, two below 0xF0 and three above,
 * and which of its bits are the code point, which `mask` and `extra` hold for it. Each byte that
 * continues it gives its low 6 bits, which are put after the ones so far. All four are 32-bit
 * locals, and the last three are changed.
 */
static void wasm_utf8_decode_write(Wasm_Builder *builder, size_t next, size_t value, size_t mask,
                                   size_t extra) {
    Wasm_Writer *writer = &builder->writer;

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, value);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_i32_const(writer, 0x7F);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, mask);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, extra);
    int64_t limits[3] = {0xC0, 0xE0, 0xF0};
    int64_t masks[3] = {0x1F, 0x0F, 0x07};
    for (size_t i = 0; i < 3; i += 1) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
        wasm_write_i32_const(writer, limits[i]);
        wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
        wasm_structured_begin(builder, WASM_OPCODE_IF);
        wasm_write_i32_const(writer, masks[i]);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, mask);
        wasm_write_i32_const(writer, (int64_t)(i + 1));
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, extra);
        wasm_write_byte(writer, WASM_OPCODE_END);
    }
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, mask);
    wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, value);

    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, extra);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
    wasm_write_i32_const(writer, 6);
    wasm_write_byte(writer, WASM_OPCODE_I32_SHL);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_i32_const(writer, 0x3F);
    wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    wasm_write_byte(writer, WASM_OPCODE_I32_OR);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, value);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, extra);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, extra);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
}

/**
 * Writes the instructions for the subscript `s[i]` of a string, whose address, length and index
 * are on the stack: the `Rune` of the character at the index, which counts characters and not bytes,
 * so the bytes before it are walked over, see `wasm_utf8_skip_write`. The program traps for an
 * index that is negative or not below the number of characters.
 */
static void wasm_string_subscript_write(Wasm_Builder *builder, Ast_Node_Index procedure) {
    Wasm_Writer *writer = &builder->writer;
    size_t next = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
    size_t end = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
    size_t mask = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
    size_t extra = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_STRING);
    size_t count = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_LOW);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, count);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_utf8_skip_write(builder, next, end, count);

    // The character must be there, so the address is below the end. The end is not needed after
    // that, so its local holds the code point.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_structured_trap(builder);
    wasm_utf8_decode_write(builder, next, end, mask, extra);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
}

/**
 * Writes the instructions for the slice `s[low:high]` of a string, whose address, length and bounds
 * are on the stack, and leave the string of the characters from `low` up to, and not including,
 * `high`, which count characters and not bytes: the address of the character at `low` and the number
 * of bytes up to the one at `high`. The string is not copied, it views bytes of the string that it
 * is a slice of. The bounds are walked to from the start like the index of a subscript, see
 * `wasm_utf8_skip_write`, and it traps unless `low` is not above `high`, which is an unsigned
 * comparison, so that a negative bound traps too, and `high` is not above the number of characters.
 * With `is_end_omitted`, `s[low:]`, the stack has no `high`, and the slice goes to the end of the
 * string, so only `low` is walked to, which traps when it is above the number of characters.
 */
static void wasm_string_slice_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                                    bool is_end_omitted) {
    Wasm_Writer *writer = &builder->writer;
    size_t next = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
    size_t end = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
    size_t start = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
    size_t low = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_LOW);
    size_t high = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_HIGH);
    size_t count = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_64);

    if (is_end_omitted) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, low);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
        wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, low);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, count);
        wasm_utf8_skip_write(builder, next, end, count);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, start);
        // The address of the character at `low`, and the bytes from it to the end of the string.
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, start);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, start);
        wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
        return;
    }

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, high);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, low);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, low);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, high);
    wasm_write_byte(writer, WASM_OPCODE_I64_GT_U);
    wasm_structured_trap(builder);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, low);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, count);
    wasm_utf8_skip_write(builder, next, end, count);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, start);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, high);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, low);
    wasm_write_byte(writer, WASM_OPCODE_I64_SUB);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, count);
    wasm_utf8_skip_write(builder, next, end, count);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, start);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, start);
    wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
}

/**
 * Writes the instructions that count the characters of the string whose address and length are on
 * the stack, and leave the count as an `Int`: the bytes that are not the continuation of another,
 * which have the bits 10 at the top, are the first byte of a character.
 */
static void wasm_string_length_write(Wasm_Builder *builder, Ast_Node_Index procedure) {
    Wasm_Writer *writer = &builder->writer;
    size_t next = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
    size_t end = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
    size_t count = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_LOW);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, count);

    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_i32_const(writer, 0xC0);
    wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    wasm_write_i32_const(writer, 0x80);
    wasm_write_byte(writer, WASM_OPCODE_I32_NE);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I64_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, count);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
}

/**
 * Writes the instructions that leave the address of an element, from the array slice and the index
 * that are on the stack: the address of the first element, its length as a 32-bit integer, and
 * the index as a 64-bit one. An index that is not below the length, which is also any negative
 * index, traps. The comparison is unsigned and 64-bit, so that an index that does not fit in 32
 * bits is not cut down to one that does. The address is moved up by the index times
 * `stride_bytes`, the size of an element.
 */
static void wasm_element_address_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                                       size_t stride_bytes) {
    size_t low = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_LOW);

    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, low);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_EXTEND_I32_U);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, low);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_LE_U);
    wasm_structured_trap(builder);

    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, low);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_WRAP_I64);
    wasm_scale_write(builder, stride_bytes);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
}

/**
 * Writes the instructions that make a new array slice from the one and the two indexes that are
 * on the stack: the address of the first element, its length, the first index and the end index,
 * which is not included. The new one starts at the first index and ends before the end index.
 * It traps unless the first index is not above the end index, and the end index is not above the
 * length. Both comparisons are unsigned, which also makes a negative index too large. The
 * address moves up by the first index times `stride_bytes`, the size of an element.
 */
static void wasm_slice_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                             size_t stride_bytes) {
    size_t low = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_LOW);
    size_t high = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_HIGH);
    size_t length = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);

    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, high);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, low);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, length);

    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, low);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, high);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_GT_U);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, high);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, length);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_EXTEND_I32_U);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_GT_U);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_OR);
    wasm_structured_trap(builder);

    // The address moves up by the first index, and the length is the distance between the indexes.
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, low);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_WRAP_I64);
    wasm_scale_write(builder, stride_bytes);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, high);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, low);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_SUB);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_WRAP_I64);
}

/**
 * Writes the instructions for the array literal `literal`, whose elements were written already,
 * each stored at its place in the frame by `wasm_build_code_section_body_child`. What is left is
 * the address of the first element, which is the frame plus the offset of the literal. The number
 * of elements must be the length of the type when it gives one, and the type of the elements must
 * be one that the target has. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_array_literal(Wasm_Builder *builder,
                                                       Ast_Node_Index definition,
                                                       Ast_Node_Index literal) {
    assert(literal < builder->node_count);
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_ARRAY_LITERAL);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index type = builder->nodes[literal].first_child;
    assert(builder->nodes[type].node_type == AST_NODE_TYPE_ARRAY_TYPE);
    assert(builder->nodes[type].payload.array_type.length_kind != AST_ARRAY_LENGTH_OMITTED);

    if (wasm_type_of_node(builder, type).kind == WASM_VALUE_TYPE_NONE) {
        return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                         wasm_type_subject(builder, type));
    }
    if (builder->nodes[type].payload.array_type.length_kind == AST_ARRAY_LENGTH_DYNAMIC) {
        // An empty dynamic array is a value only where a variable is defined.
        return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                         wasm_type_subject(builder, type));
    }

    size_t element_count = wasm_array_literal_count(builder, literal);
    Ast_Array_Length_Kind length_kind = builder->nodes[type].payload.array_type.length_kind;
    if (length_kind == AST_ARRAY_LENGTH_FIXED &&
        (size_t)builder->nodes[type].payload.array_type.length != element_count) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_LENGTH_MISMATCH,
                         wasm_type_subject(builder, type));
    }

    size_t offset_bytes = wasm_frame_literal_offset(builder, procedure, literal);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET,
                                 wasm_scratch_local_index(builder, procedure,
                                                          WASM_SCRATCH_FRAME));
    wasm_write_i32_const(&builder->writer, (int64_t)offset_bytes);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
    return true;
}

/**
 * Writes what an `and` or an `or` needs after its operand `child`, which is on the stack as a
 * 0 or a 1, so that the right operand is only evaluated when the left one does not decide the
 * result: `a and b` is `a`, then `if (result i32)`, `b`, `else`, `i32.const 0`, `end`, and `a or b`
 * is `a`, then `if (result i32)`, `i32.const 1`, `else`, `b`, `end`. After the left operand the
 * `if` is opened and after the right one it is closed, so the result is the one value that both
 * branches leave.
 */
static void wasm_short_circuit_write(Wasm_Builder *builder, Ast_Node_Index parent,
                                     Ast_Node_Index child) {
    Ast_Node const *node = &builder->nodes[parent];
    assert(node->node_type == AST_NODE_TYPE_AND || node->node_type == AST_NODE_TYPE_OR);

    bool is_and = node->node_type == AST_NODE_TYPE_AND;
    Wasm_Writer *writer = &builder->writer;
    if (child == node->first_child) {
        wasm_write_byte(writer, WASM_OPCODE_IF);
        wasm_write_byte(writer, WASM_TYPE_I32);
        if (not is_and) {
            wasm_write_i32_const(writer, 1);
            wasm_write_byte(writer, WASM_OPCODE_ELSE);
        }
        return;
    }
    assert(child == node->last_child);
    if (is_and) {
        wasm_write_byte(writer, WASM_OPCODE_ELSE);
        wasm_write_i32_const(writer, 0);
    }
    wasm_write_byte(writer, WASM_OPCODE_END);
}

/**
 * Writes what the parent of an expression needs after the expression `child` was written. For an
 * array literal that is storing the element at its place in the frame. An `Int` element had the
 * address pushed before it, see `wasm_build_code_section_body_expression`, so it is one store, and
 * the other kinds of element are stored slot by slot. For the arguments of a call and the operands
 * of a subscript or a slice it is making an array into an array slice, see `wasm_array_decay`,
 * because those take array slices. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_child(Wasm_Builder *builder, Ast_Node_Index definition,
                                               Ast_Node_Index parent, Ast_Node_Index child) {
    assert(parent < builder->node_count);
    assert(child < builder->node_count);

    Ast_Node_Type parent_type = builder->nodes[parent].node_type;
    if (parent_type == AST_NODE_TYPE_AND || parent_type == AST_NODE_TYPE_OR) {
        wasm_short_circuit_write(builder, parent, child);
        return true;
    }
    if (parent_type == AST_NODE_TYPE_ARRAY_LITERAL) {
        Ast_Node_Index type = builder->nodes[parent].first_child;
        Wasm_Type array_type = wasm_type_of_node(builder, type);
        if (array_type.kind == WASM_VALUE_TYPE_NONE) {
            return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                             wasm_type_subject(builder, type));
        }
        Wasm_Type element = wasm_type_element(array_type);
        if (not wasm_value_is_accepted(builder, element, child)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_ELEMENT_TYPE_MISMATCH,
                             wasm_expression_subject(builder, definition, child));
        }

        // `[3]Int { .. = 0 }`: the value is stored in the first element, which is then copied to
        // each of the others, with `memory.copy`, one element at a time, by a loop. The value is
        // worked out once. An array of no elements has no place for it, so it is dropped.
        if (builder->nodes[parent].payload.array_literal.is_fill) {
            Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
            size_t count = wasm_array_literal_count(builder, parent);
            size_t stride = wasm_type_stride_bytes(builder, element);
            size_t offset_bytes = wasm_frame_literal_offset(builder, procedure, parent);
            size_t frame = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME);
            if (count == 0) {
                for (size_t slot = 0; slot < wasm_type_slot_count(builder, element); slot += 1) {
                    wasm_write_byte(&builder->writer, WASM_OPCODE_DROP);
                }
                return true;
            }
            wasm_slots_store(builder, procedure, element, frame, offset_bytes);
            if (count > 1) {
                size_t destination =
                    wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
                size_t left = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
                Wasm_Writer *writer = &builder->writer;
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
                wasm_write_i32_const(writer, (int64_t)(offset_bytes + stride));
                wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, destination);
                wasm_write_i32_const(writer, (int64_t)(count - 1));
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, left);
                // Label 0 is the loop and label 1 the block around it.
                wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
                wasm_structured_begin(builder, WASM_OPCODE_LOOP);
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, left);
                wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
                wasm_write_byte(writer, WASM_OPCODE_BR_IF);
                wasm_write_unsigned(writer, 1);
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, destination);
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
                wasm_write_i32_const(writer, (int64_t)offset_bytes);
                wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
                wasm_write_i32_const(writer, (int64_t)stride);
                wasm_write_byte(writer, WASM_OPCODE_PREFIX_MISC);
                wasm_write_unsigned(writer, WASM_OPCODE_MISC_MEMORY_COPY);
                wasm_write_byte(writer, 0x00);
                wasm_write_byte(writer, 0x00);
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, destination);
                wasm_write_i32_const(writer, (int64_t)stride);
                wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, destination);
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, left);
                wasm_write_i32_const(writer, 1);
                wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
                wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, left);
                wasm_write_byte(writer, WASM_OPCODE_BR);
                wasm_write_unsigned(writer, 0);
                wasm_write_byte(writer, WASM_OPCODE_END);
                wasm_write_byte(writer, WASM_OPCODE_END);
            }
            return true;
        }

        // The position among the children, where the first is the type.
        size_t position = 0;
        Ast_Node_Index sibling = builder->nodes[parent].first_child;
        for (size_t i = 0; i < builder->node_count && sibling != child; i += 1) {
            position += 1;
            sibling = builder->nodes[sibling].next_sibling;
        }
        assert(sibling == child);
        assert(position >= 1);

        Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
        size_t offset_bytes = wasm_frame_literal_offset(builder, procedure, parent) +
                              (position - 1) * wasm_type_stride_bytes(builder, element);
        if (element.kind == WASM_VALUE_TYPE_INT) {
            wasm_write_memory_instruction(&builder->writer, WASM_OPCODE_I64_STORE, offset_bytes);
        } else {
            wasm_slots_store(builder, procedure, element,
                             wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME),
                             offset_bytes);
        }
        return true;
    }

    // An array that is compared is made an array slice too, so that the length is on the stack.
    if (parent_type == AST_NODE_TYPE_CALL || parent_type == AST_NODE_TYPE_SLICE ||
        parent_type == AST_NODE_TYPE_SUBSCRIPT || parent_type == AST_NODE_TYPE_COMPARISON) {
        wasm_array_decay(builder, child);
    }
    return true;
}

/**
 * Writes the instructions for the subscript `subscript`, such as `a[i]`, whose array and index
 * were written already: the address of the element, and the load of its slots. Returns false after
 * it recorded an error.
 */
static bool wasm_build_code_section_body_subscript(Wasm_Builder *builder,
                                                   Ast_Node_Index definition,
                                                   Ast_Node_Index subscript) {
    assert(subscript < builder->node_count);
    assert(builder->nodes[subscript].node_type == AST_NODE_TYPE_SUBSCRIPT);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index base = builder->nodes[subscript].first_child;
    Ast_Node_Index index = builder->nodes[subscript].last_child;

    Wasm_Type base_type = wasm_expression_type(builder, base);
    if (base_type.kind == WASM_VALUE_TYPE_STR) {
        if (wasm_expression_type(builder, index).kind != WASM_VALUE_TYPE_INT) {
            return wasm_fail(builder, WASM_BUILD_STATUS_INDEX_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, index));
        }
        wasm_string_subscript_write(builder, procedure);
        return true;
    }
    if (not wasm_type_is_sequence(base_type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                         wasm_expression_subject(builder, definition, base));
    }
    if (wasm_expression_type(builder, index).kind != WASM_VALUE_TYPE_INT) {
        return wasm_fail(builder, WASM_BUILD_STATUS_INDEX_TYPE_INVALID,
                         wasm_expression_subject(builder, definition, index));
    }

    Wasm_Type element = wasm_type_element(base_type);
    wasm_element_address_write(builder, procedure, wasm_type_stride_bytes(builder, element));
    wasm_slots_load_from_stack(builder, procedure, element, 0);
    return true;
}

/**
 * Writes the instructions of the built-in procedure `last_element_of`, whose argument, a sequence of
 * the type `type`, was written already as the address of its first element and its length: the
 * address of the element at the length minus one, and the load of its slots. A sequence with no
 * elements has the index -1, which traps as any index outside of a sequence does.
 */
static void wasm_build_code_section_body_last_element_of(Wasm_Builder *builder,
                                                         Ast_Node_Index procedure,
                                                         Wasm_Type type) {
    assert(wasm_type_is_sequence(type));

    Wasm_Type element = wasm_type_element(type);
    size_t length = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);

    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_TEE, length);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, length);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_EXTEND_I32_U);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(&builder->writer, 1);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_SUB);
    wasm_element_address_write(builder, procedure, wasm_type_stride_bytes(builder, element));
    wasm_slots_load_from_stack(builder, procedure, element, 0);
}

/**
 * Writes the instructions that leave the address of the element that the subscript `subscript`
 * stands for, such as `a[i]`: the array and the index are written, and the address is computed from
 * them like the code of `wasm_build_code_section_body_subscript` does, with the same trap for an
 * index outside of the array, but nothing is loaded. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_element_address(Wasm_Builder *builder,
                                                         Ast_Node_Index definition,
                                                         Ast_Node_Index subscript) {
    assert(subscript < builder->node_count);
    assert(builder->nodes[subscript].node_type == AST_NODE_TYPE_SUBSCRIPT);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index base = builder->nodes[subscript].first_child;
    Ast_Node_Index index = builder->nodes[subscript].last_child;

    if (not wasm_build_code_section_body_expression(builder, definition, base, false)) {
        return false;
    }
    Wasm_Type base_type = wasm_expression_type(builder, base);
    if (not wasm_type_is_sequence(base_type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                         wasm_expression_subject(builder, definition, base));
    }
    wasm_array_decay(builder, base);

    if (not wasm_build_code_section_body_expression(builder, definition, index, false)) {
        return false;
    }
    if (wasm_expression_type(builder, index).kind != WASM_VALUE_TYPE_INT) {
        return wasm_fail(builder, WASM_BUILD_STATUS_INDEX_TYPE_INVALID,
                         wasm_expression_subject(builder, definition, index));
    }
    wasm_element_address_write(builder, procedure,
                               wasm_type_stride_bytes(builder, wasm_type_element(base_type)));
    return true;
}

/**
 * Writes the instructions that push the value of `pointer`, which must be a pointer. With
 * `is_checked` they trap when it is null, see `wasm_pointer_check_write`, which is what a pointer
 * that is followed needs, and not one that is only passed on, such as the operand of `@p^`. Returns
 * false after it recorded an error.
 */
static bool wasm_build_code_section_body_pointer(Wasm_Builder *builder, Ast_Node_Index definition,
                                                 Ast_Node_Index pointer, bool is_checked) {
    assert(pointer < builder->node_count);

    if (not wasm_build_code_section_body_expression(builder, definition, pointer, false)) {
        return false;
    }
    if (wasm_expression_type(builder, pointer).kind != WASM_VALUE_TYPE_POINTER) {
        return wasm_fail(builder, WASM_BUILD_STATUS_POINTER_EXPECTED,
                         wasm_expression_subject(builder, definition, pointer));
    }
    if (is_checked) {
        wasm_pointer_check_write(builder, wasm_procedure_of(builder, definition));
    }
    return true;
}

/**
 * Writes the instructions for the dereference `dereference`, such as `p^`, whose pointer was
 * written already: the null check, and the load of the slots of what it points to. Returns false
 * after it recorded an error.
 */
static bool wasm_build_code_section_body_dereference(Wasm_Builder *builder,
                                                     Ast_Node_Index definition,
                                                     Ast_Node_Index dereference) {
    assert(dereference < builder->node_count);
    assert(builder->nodes[dereference].node_type == AST_NODE_TYPE_DEREFERENCE);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index pointer = builder->nodes[dereference].first_child;

    Wasm_Type pointer_type = wasm_expression_type(builder, pointer);
    if (pointer_type.kind != WASM_VALUE_TYPE_POINTER) {
        return wasm_fail(builder, WASM_BUILD_STATUS_POINTER_EXPECTED,
                         wasm_expression_subject(builder, definition, pointer));
    }

    wasm_pointer_check_write(builder, procedure);
    wasm_slots_load_from_stack(builder, procedure, wasm_type_pointee(pointer_type), 0);
    return true;
}

/**
 * Writes the instructions of an assignment to what a pointer points to, such as `p^ = 5` or
 * `p^ += 1`. The pointer is written first, and kept in a local while the value is evaluated, like
 * the address of an element is, see `wasm_build_code_section_body_place_store`. Returns false after
 * it recorded an error.
 */
static bool wasm_build_code_section_body_dereference_assignment(Wasm_Builder *builder,
                                                                Ast_Node_Index definition,
                                                                Ast_Node_Index assignment) {
    assert(assignment < builder->node_count);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index target = builder->nodes[assignment].first_child;
    assert(builder->nodes[target].node_type == AST_NODE_TYPE_DEREFERENCE);
    Ast_Node_Index pointer = builder->nodes[target].first_child;

    if (not wasm_build_code_section_body_pointer(builder, definition, pointer, true)) {
        return false;
    }
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET,
                                 wasm_scratch_local_index(builder, procedure,
                                                          WASM_SCRATCH_ADDRESS));

    Wasm_Type pointee = wasm_type_pointee(wasm_expression_type(builder, pointer));
    return wasm_build_code_section_body_place_store(builder, definition, assignment, pointee, 0);
}

/**
 * Writes the instructions for the address-of `address_of`, such as `@x`: the address of the
 * operand, which is a place in memory. Only a few operands have one:
 *
 * - A variable, or a field of one, such as `x` and `x.a.b`. A variable whose address is taken is in
 *   the frame of its procedure and not in locals, and its address is the frame plus its offset.
 *   A parameter, the iterator of a for statement and a global variable have none.
 * - An element of an array or an array slice, or a field of one, such as `a[i]` and `a[i].age`:
 *   the address that a subscript computes, with the same trap for an index outside of the array.
 * - What a pointer points to, or a field of it, such as `p^` and `p^.age`: `@p^` is `p`, and the
 *   address of the field is `p` plus the offset of the field.
 *
 * An operand that is none of these is a value without a place, such as a number or a call, and the
 * type of it must be one that can be pointed to, see `wasm_type_pointer_to`. Returns false after it
 * recorded an error.
 */
static bool wasm_build_code_section_body_address_of(Wasm_Builder *builder,
                                                    Ast_Node_Index definition,
                                                    Ast_Node_Index address_of) {
    assert(address_of < builder->node_count);
    assert(builder->nodes[address_of].node_type == AST_NODE_TYPE_ADDRESS_OF);

    Ast_Node_Index operand = builder->nodes[address_of].first_child;
    Str subject = wasm_expression_subject(builder, definition, operand);

    if (wasm_type_pointer_to(wasm_expression_type(builder, operand)).kind ==
        WASM_VALUE_TYPE_NONE) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ADDRESS_INVALID, subject);
    }

    return wasm_place_address_write(builder, definition, operand);
}

/**
 * Writes the address of `operand`, a place in memory, to the stack. Returns false after it recorded
 * an error.
 */
static bool wasm_place_address_write(Wasm_Builder *builder, Ast_Node_Index definition,
                                     Ast_Node_Index operand) {
    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Str subject = wasm_expression_subject(builder, definition, operand);

    // `@p^` is the pointer, and following it is not needed to know where it points to.
    if (builder->nodes[operand].node_type == AST_NODE_TYPE_DEREFERENCE) {
        return wasm_build_code_section_body_pointer(builder, definition,
                                                    builder->nodes[operand].first_child, false);
    }

    // What the address is the address of, and how far into it the operand is: a field is some
    // slots after the start of the struct that it is a part of.
    Ast_Node_Index root = operand;
    size_t offset_bytes = 0;
    if (builder->nodes[operand].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
        Wasm_Field_Path path = wasm_field_path(builder, operand);
        if (path.status != WASM_BUILD_STATUS_OK) {
            return wasm_fail(builder, path.status, path.subject);
        }
        root = path.root;
        offset_bytes = path.offset_bytes;

        // The address of a field of what a pointer points to follows the pointer, so it is a null
        // pointer that is reported and not a small address.
        if (path.is_through_pointer) {
            if (not wasm_build_code_section_body_pointer(builder, definition, root, true)) {
                return false;
            }
            if (offset_bytes > 0) {
                wasm_write_i32_const(&builder->writer, (int64_t)offset_bytes);
                wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
            }
            return true;
        }
    }

    switch (builder->nodes[root].node_type) {
    case AST_NODE_TYPE_IDENTIFIER: {
        Semantic_Binding binding = builder->bindings[root];
        if (binding.kind != SEMANTIC_BINDING_KIND_VARIABLE ||
            builder->nodes[binding.target].node_type != AST_NODE_TYPE_VARIABLE_DEFINITION) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ADDRESS_INVALID,
                             builder->nodes[root].payload.identifier.name);
        }
        // The analysis marked the variable, which is how it came to be in the frame.
        wasm_variable_address_write(builder, procedure, binding.target, offset_bytes);
        return true;
    }
    case AST_NODE_TYPE_SUBSCRIPT:
        if (not wasm_build_code_section_body_element_address(builder, definition, root)) {
            return false;
        }
        break;
    case AST_NODE_TYPE_DEREFERENCE:
    case AST_NODE_TYPE_ENUM_LITERAL:
    case AST_NODE_TYPE_ENUM_MEMBER:
    case AST_NODE_TYPE_ENUM_TYPE:
    case AST_NODE_TYPE_TYPE_INFO_OF:
    case AST_NODE_TYPE_CAST:
    case AST_NODE_TYPE_TRANSMUTE:
    case AST_NODE_TYPE_ADDITION:
    case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
    case AST_NODE_TYPE_ADDRESS_OF:
    case AST_NODE_TYPE_AND:
    case AST_NODE_TYPE_ARRAY_LITERAL:
    case AST_NODE_TYPE_ARRAY_TYPE:
    case AST_NODE_TYPE_ASSIGNMENT:
    case AST_NODE_TYPE_ATTRIBUTE:
    case AST_NODE_TYPE_ATTRIBUTE_TYPE:
    case AST_NODE_TYPE_ATTRIBUTE_USE:
    case AST_NODE_TYPE_BITWISE_XOR:
    case AST_NODE_TYPE_BITWISE_AND:
    case AST_NODE_TYPE_BITWISE_AND_NOT:
    case AST_NODE_TYPE_SHIFT_LEFT:
    case AST_NODE_TYPE_SHIFT_RIGHT:
    case AST_NODE_TYPE_BITWISE_OR:
    case AST_NODE_TYPE_BLOCK:
    case AST_NODE_TYPE_BOOL_LITERAL:
    case AST_NODE_TYPE_BREAK_STATEMENT:
    case AST_NODE_TYPE_CALL:
    case AST_NODE_TYPE_CALL_STATEMENT:
    case AST_NODE_TYPE_COMPARISON:
    case AST_NODE_TYPE_CONSTANT_DEFINITION:
    case AST_NODE_TYPE_CONTINUE_STATEMENT:
    case AST_NODE_TYPE_DEFER_STATEMENT:
    case AST_NODE_TYPE_DIVISION:
    case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
    case AST_NODE_TYPE_FIELD:
    case AST_NODE_TYPE_FIELD_ACCESS:
    case AST_NODE_TYPE_FIELD_INITIALIZER:
    case AST_NODE_TYPE_FLOAT_LITERAL:
    case AST_NODE_TYPE_FOR_STATEMENT:
    case AST_NODE_TYPE_FOREIGN_BODY:
    case AST_NODE_TYPE_FOREIGN_IMPORT:
    case AST_NODE_TYPE_LINK_NAME:
    case AST_NODE_TYPE_IMPORT:
    case AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION:
    case AST_NODE_TYPE_IF_STATEMENT:
    case AST_NODE_TYPE_INTEGER_LITERAL:
    case AST_NODE_TYPE_LABEL:
    case AST_NODE_TYPE_LABELED_STATEMENT:
    case AST_NODE_TYPE_LOOP_STATEMENT:
    case AST_NODE_TYPE_MATCH_CASE:
    case AST_NODE_TYPE_MATCH_STATEMENT:
    case AST_NODE_TYPE_MODULE:
    case AST_NODE_TYPE_MODULO:
    case AST_NODE_TYPE_REMAINDER:
    case AST_NODE_TYPE_MULTIPLICATION:
    case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
    case AST_NODE_TYPE_NAMED_ARGUMENT:
    case AST_NODE_TYPE_NIL_LITERAL:
    case AST_NODE_TYPE_NOT:
    case AST_NODE_TYPE_OR:
    case AST_NODE_TYPE_PARAMETER:
    case AST_NODE_TYPE_POINTER_TYPE:
    case AST_NODE_TYPE_PROCEDURE:
    case AST_NODE_TYPE_PROCEDURE_GROUP:
    case AST_NODE_TYPE_PROCEDURE_TYPE:
    case AST_NODE_TYPE_RANGE:
    case AST_NODE_TYPE_RETURN_STATEMENT:
    case AST_NODE_TYPE_RUNE_LITERAL:
    case AST_NODE_TYPE_SCOPE_STATEMENT:
    case AST_NODE_TYPE_CONCATENATION:
    case AST_NODE_TYPE_SLICE:
    case AST_NODE_TYPE_STRING_LITERAL:
    case AST_NODE_TYPE_STRUCT_LITERAL:
    case AST_NODE_TYPE_STRUCT_TYPE:
    case AST_NODE_TYPE_SUBTRACTION:
    case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
    case AST_NODE_TYPE_TYPE_NAME:
    case AST_NODE_TYPE_MEMBER_ACCESS:
    case AST_NODE_TYPE_TYPE_OF:
    case AST_NODE_TYPE_UNION_CASE:
    case AST_NODE_TYPE_UNION_MATCH:
    case AST_NODE_TYPE_VARIABLE_DEFINITION:
        // A value without a place, such as a number, a call or the result of an operator.
        return wasm_fail(builder, WASM_BUILD_STATUS_ADDRESS_INVALID, subject);
    }

    // The address of an element or of what a pointer points to is on the stack, and the field is
    // some slots into it.
    if (offset_bytes > 0) {
        wasm_write_i32_const(&builder->writer, (int64_t)offset_bytes);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
    }
    return true;
}

/**
 * Writes the instructions for the slice `slice`, such as `a[1:4]`, whose array, first index and end
 * index were written already: the array slice that they make. Returns false after it recorded an
 * error.
 */
static bool wasm_build_code_section_body_slice(Wasm_Builder *builder, Ast_Node_Index definition,
                                               Ast_Node_Index slice) {
    assert(slice < builder->node_count);
    assert(builder->nodes[slice].node_type == AST_NODE_TYPE_SLICE);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index base = builder->nodes[slice].first_child;
    Ast_Node_Index first = builder->nodes[base].next_sibling;
    bool is_end_omitted = builder->nodes[slice].payload.slice.is_end_omitted;
    Ast_Node_Index end = builder->nodes[slice].last_child;
    assert((first == end) == is_end_omitted);

    Wasm_Type base_type = wasm_expression_type(builder, base);
    if (base_type.kind != WASM_VALUE_TYPE_STR && not wasm_type_is_sequence(base_type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                         wasm_expression_subject(builder, definition, base));
    }
    Ast_Node_Index indexes[2] = {first, end};
    for (size_t i = 0; i < (is_end_omitted ? 1u : 2u); i += 1) {
        if (wasm_expression_type(builder, indexes[i]).kind != WASM_VALUE_TYPE_INT) {
            return wasm_fail(builder, WASM_BUILD_STATUS_INDEX_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, indexes[i]));
        }
    }

    if (base_type.kind == WASM_VALUE_TYPE_STR) {
        wasm_string_slice_write(builder, procedure, is_end_omitted);
        return true;
    }
    if (is_end_omitted) {
        // The array slice and the first index are on the stack, and the end is the length of the
        // slice, which is the second value on it: the first index is kept, and the length is kept
        // while it stays where it is, and then both are put back, the end as a 64-bit number.
        size_t low = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_LOW);
        size_t length = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, low);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_TEE, length);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, low);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, length);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I64_EXTEND_I32_U);
    }
    wasm_slice_write(builder, procedure,
                     wasm_type_stride_bytes(builder, wasm_type_element(base_type)));
    return true;
}

/**
 * Writes the instructions of an assignment whose target is an element, such as `a[i] = 1` or
 * `a[i] += 1`, or a range of elements, such as `a[1:3] = b`. The address of an element is computed
 * first and kept in a local while the value is evaluated, see
 * `wasm_build_code_section_body_place_store`. A range of elements is copied from the array or the
 * array slice on the right, which must have as many elements of the same type: when both lengths
 * are known when the program is compiled, see `wasm_range_length_known`, it is an error that they
 * differ, and otherwise the program traps. The copy is a `memory.copy`, which is right when the
 * two overlap. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_element_assignment(Wasm_Builder *builder,
                                                            Ast_Node_Index definition,
                                                            Ast_Node_Index assignment) {
    assert(assignment < builder->node_count);
    assert(ast_node_type_is_assignment(builder->nodes[assignment].node_type));

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index target = builder->nodes[assignment].first_child;
    Ast_Node_Index value = builder->nodes[assignment].last_child;
    bool is_plain = builder->nodes[assignment].node_type == AST_NODE_TYPE_ASSIGNMENT;

    if (builder->nodes[target].node_type == AST_NODE_TYPE_SLICE) {
        // Only the plain assignment copies. An operator such as `+=` is for one `Int`.
        if (not is_plain) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARITHMETIC_OPERAND_TYPE_INVALID,
                             wasm_expression_subject(builder, definition, target));
        }

        if (not wasm_build_code_section_body_expression(builder, definition, target, false)) {
            return false;
        }
        if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
            return false;
        }
        Wasm_Type target_type = wasm_expression_type(builder, target);
        Wasm_Type value_type = wasm_expression_type(builder, value);
        if (not wasm_type_is_sequence(value_type)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                             wasm_expression_subject(builder, definition, value));
        }
        if (not wasm_type_equals(wasm_type_element(target_type), wasm_type_element(value_type))) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_ELEMENT_TYPE_MISMATCH,
                             wasm_expression_subject(builder, definition, value));
        }
        int64_t target_count = wasm_range_length_known(builder, target);
        int64_t value_count = wasm_range_length_known(builder, value);
        if (target_count >= 0 && value_count >= 0 && target_count != value_count) {
            wasm_fail(builder, WASM_BUILD_STATUS_RANGE_LENGTH_MISMATCH,
                      wasm_expression_subject(builder, definition, target));
            builder->length_first = target_count;
            builder->length_second = value_count;
            // The node of a slice is where it ends, so the label is at what is sliced.
            Ast_Node_Index sliced = value;
            // Each step goes down one level, so there are fewer steps than nodes.
            for (size_t i = 0; i < builder->node_count; i += 1) {
                if (builder->nodes[sliced].node_type != AST_NODE_TYPE_SLICE) {
                    break;
                }
                sliced = builder->nodes[sliced].first_child;
            }
            builder->value_offset = builder->nodes[sliced].source_offset;
            return false;
        }
        wasm_array_decay(builder, value);

        // The stack has the address and the length of the target, and of the value. The lengths
        // must be the same. Then the elements are copied, as many bytes as they take.
        size_t source_length = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
        size_t source_address = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, source_length);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, source_address);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, source_length);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_NE);
        wasm_structured_trap(builder);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, source_address);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, source_length);
        wasm_scale_write(builder,
                         wasm_type_stride_bytes(builder, wasm_type_element(value_type)));
        wasm_write_byte(&builder->writer, WASM_OPCODE_PREFIX_MISC);
        wasm_write_unsigned(&builder->writer, WASM_OPCODE_MISC_MEMORY_COPY);
        // Both memory operands, the destination and the source, are memory 0.
        wasm_write_byte(&builder->writer, 0x00);
        wasm_write_byte(&builder->writer, 0x00);
        return true;
    }

    assert(builder->nodes[target].node_type == AST_NODE_TYPE_SUBSCRIPT);
    Ast_Node_Index base = builder->nodes[target].first_child;
    Ast_Node_Index index = builder->nodes[target].last_child;

    if (not wasm_build_code_section_body_expression(builder, definition, base, false)) {
        return false;
    }
    Wasm_Type base_type = wasm_expression_type(builder, base);
    if (not wasm_type_is_sequence(base_type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                         wasm_expression_subject(builder, definition, base));
    }
    wasm_array_decay(builder, base);

    if (not wasm_build_code_section_body_expression(builder, definition, index, false)) {
        return false;
    }
    if (wasm_expression_type(builder, index).kind != WASM_VALUE_TYPE_INT) {
        return wasm_fail(builder, WASM_BUILD_STATUS_INDEX_TYPE_INVALID,
                         wasm_expression_subject(builder, definition, index));
    }
    Wasm_Type element = wasm_type_element(base_type);
    wasm_element_address_write(builder, procedure, wasm_type_stride_bytes(builder, element));
    wasm_write_local_instruction(
        &builder->writer, WASM_OPCODE_LOCAL_SET,
        wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_ADDRESS));

    return wasm_build_code_section_body_place_store(builder, definition, assignment, element, 0);
}

/**
 * Writes the start of a for statement that goes through the elements of an array or an array
 * slice: the elements are written, and the address of the first element and the address after the
 * last one are stored in the two locals after the iterator, which has the locals of an element.
 * Then come a `block` that a finished loop leaves and a `loop` that is repeated, as for a range,
 * and the test that leaves the block when the address of the next element is the end. The
 * iterator is loaded from that address, and the address moves on to the next element before the
 * statements of the block, which are in a `block` of their own that `continue` leaves. The loop
 * is closed by `wasm_build_code_section_body_for_end`, which has nothing to step. Returns false
 * after it recorded an error.
 */
static bool wasm_build_code_section_body_for_each(Wasm_Builder *builder, Ast_Node_Index definition,
                                                  Ast_Node_Index statement) {
    assert(statement < builder->node_count);
    assert(wasm_for_is_each(builder, statement));

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index elements = builder->nodes[statement].first_child;
    Wasm_Type element = wasm_variable_type(builder, statement);
    size_t stride_bytes = wasm_type_stride_bytes(builder, element);
    size_t iterator = wasm_variable_local_index(builder, procedure, statement);
    size_t cursor = iterator + wasm_type_slot_count(builder, element);
    size_t end = cursor + 1;

    if (not wasm_build_code_section_body_expression(builder, definition, elements, false)) {
        return false;
    }
    Wasm_Type elements_type = wasm_expression_type(builder, elements);
    if (elements_type.kind == WASM_VALUE_TYPE_STR) {
        // The characters of a string: the iterator is decoded from the bytes at the address of the
        // next one, which moves on over the character, see `wasm_utf8_decode_write`. The stack has
        // the address and the length, and the end is the address plus the length.
        size_t mask = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
        size_t extra = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_STRING);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, end);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_TEE, cursor);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, end);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, end);

        wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
        wasm_structured_begin(builder, WASM_OPCODE_LOOP);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, cursor);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, end);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_GE_U);
        wasm_write_byte(&builder->writer, WASM_OPCODE_BR_IF);
        wasm_write_unsigned(&builder->writer, 1);
        wasm_utf8_decode_write(builder, cursor, iterator, mask, extra);
        wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
        return true;
    }
    if (not wasm_type_is_sequence(elements_type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                         wasm_expression_subject(builder, definition, elements));
    }
    wasm_array_decay(builder, elements);

    // The stack has the address and the length. The end is the address plus the size of the
    // elements.
    wasm_scale_write(builder, stride_bytes);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_TEE, cursor);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, end);

    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);

    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, cursor);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_GE_U);
    // Label 0 is the loop, and label 1 is the block around it, which is left.
    wasm_write_byte(&builder->writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(&builder->writer, 1);

    wasm_slots_load(builder, element, cursor, 0);
    wasm_slots_set(builder, element, WASM_OPCODE_LOCAL_SET, iterator);

    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, cursor);
    wasm_write_i32_const(&builder->writer, (int64_t)stride_bytes);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, cursor);

    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    return true;
}

/**
 * Returns a type of the kind `kind` that has nothing else to say, which is any kind but a struct,
 * a pointer, an array and an array slice.
 */
static Wasm_Type wasm_type_make(Wasm_Value_Type kind) {
    return (Wasm_Type){
        .kind = kind,
        .element_kind = WASM_VALUE_TYPE_NONE,
        .pointee_kind = WASM_VALUE_TYPE_NONE,
        .element_pointee_kind = WASM_VALUE_TYPE_NONE,
        .definition = AST_NODE_INDEX_NONE,
        .element_definition = AST_NODE_INDEX_NONE,
        .depth = 0,
        .element_depth = 0,
        .is_c = false,
        .element_is_c = false,
        .narrow_bytes = 0,
        .element_narrow_bytes = 0,
        .length = -1,
    };
}

/**
 * Returns the type of a pointer to a value of the type `target`, which is a pointer with one more
 * caret when `target` is a pointer already. Only an `Int`, a float, a `Bool`, a `Byte`, a `Str`, a
 * struct, a pointer or a pointer to a procedure is pointed to: there is no pointer to an array or
 * to an array slice, so those, and a type that the target does not have, give a type of the kind
 * `WASM_VALUE_TYPE_NONE`.
 */
static Wasm_Type wasm_type_pointer_to(Wasm_Type target) {
    assert(target.kind != WASM_VALUE_TYPE_POINTER || target.depth >= 1);
    assert(target.kind == WASM_VALUE_TYPE_POINTER || target.depth == 0);

    switch (target.kind) {
    case WASM_VALUE_TYPE_BOOL:
    case WASM_VALUE_TYPE_BYTE:
    case WASM_VALUE_TYPE_C_STR:
    case WASM_VALUE_TYPE_ENUM:
    case WASM_VALUE_TYPE_F32:
    case WASM_VALUE_TYPE_F64:
    case WASM_VALUE_TYPE_I32:
    case WASM_VALUE_TYPE_I64:
    case WASM_VALUE_TYPE_INT:
    case WASM_VALUE_TYPE_U32:
    case WASM_VALUE_TYPE_U64:
    case WASM_VALUE_TYPE_PROCEDURE:
    case WASM_VALUE_TYPE_RUNE:
    case WASM_VALUE_TYPE_STR:
    case WASM_VALUE_TYPE_STRUCT: {
        Wasm_Type pointer = wasm_type_make(WASM_VALUE_TYPE_POINTER);
        pointer.pointee_kind = target.kind;
        pointer.definition = target.definition;
        pointer.is_c = target.is_c;
        pointer.narrow_bytes = target.narrow_bytes;
        pointer.depth = 1;
        return pointer;
    }
    case WASM_VALUE_TYPE_POINTER: {
        Wasm_Type pointer = target;
        assert(pointer.depth < UINT32_MAX);
        pointer.depth += 1;
        return pointer;
    }
    case WASM_VALUE_TYPE_ARRAY:
    case WASM_VALUE_TYPE_DYNAMIC:
    case WASM_VALUE_TYPE_ENUM_LITERAL:
    case WASM_VALUE_TYPE_NIL:
    case WASM_VALUE_TYPE_NONE:
    case WASM_VALUE_TYPE_SLICE:
        break;
    }

    return wasm_type_make(WASM_VALUE_TYPE_NONE);
}

/**
 * Returns the type that the pointer type `pointer` points to: the pointer type with one caret less,
 * or the type at the end of the carets when it has one.
 */
static Wasm_Type wasm_type_pointee(Wasm_Type pointer) {
    assert(pointer.kind == WASM_VALUE_TYPE_POINTER);
    assert(pointer.depth >= 1);

    if (pointer.depth > 1) {
        Wasm_Type inner = pointer;
        inner.depth -= 1;
        return inner;
    }

    Wasm_Type pointee = wasm_type_make(pointer.pointee_kind);
    pointee.definition = pointer.definition;
    pointee.is_c = pointer.is_c;
    pointee.narrow_bytes = pointer.narrow_bytes;
    return pointee;
}

/**
 * Returns the value of the constant called `name` when it is of the kind `value_type`, a struct or
 * an enum, or `AST_NODE_INDEX_NONE` when the module has no type of that kind and name.
 */
static Ast_Node_Index wasm_type_value_find(Wasm_Builder const *builder, Str name,
                                           Ast_Node_Type value_type) {
    if (name.bytes == NULL) {
        return AST_NODE_INDEX_NONE;
    }
    Name_Table_Entry const *entry = name_table_find(builder->definitions, name);
    if (entry == NULL) {
        return AST_NODE_INDEX_NONE;
    }
    Ast_Node const *node = &builder->nodes[entry->value];
    if (node->node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
        builder->nodes[node->first_child].node_type != value_type) {
        return AST_NODE_INDEX_NONE;
    }
    return node->first_child;
}

/**
 * Returns the struct called `name`, which is the `AST_NODE_TYPE_STRUCT_TYPE` that is the value of
 * the constant of that name, or `AST_NODE_INDEX_NONE` when the module has no struct of that name.
 */
static Ast_Node_Index wasm_struct_find(Wasm_Builder const *builder, Str name) {
    return wasm_type_value_find(builder, name, AST_NODE_TYPE_STRUCT_TYPE);
}

/**
 * Returns the enum called `name`, which is the `AST_NODE_TYPE_ENUM_TYPE` that is the value of the
 * constant of that name, or `AST_NODE_INDEX_NONE` when the module has no enum of that name.
 */
static Ast_Node_Index wasm_enum_find(Wasm_Builder const *builder, Str name) {
    return wasm_type_value_find(builder, name, AST_NODE_TYPE_ENUM_TYPE);
}

/**
 * Finds the member called `name` of the enum `enum_node`. Returns whether there is one, and then
 * sets `*number` to its number, which is the count of the members before it.
 */
static bool wasm_enum_member_find(Wasm_Builder const *builder, Ast_Node_Index enum_node, Str name,
                                  size_t *number) {
    assert(builder->nodes[enum_node].node_type == AST_NODE_TYPE_ENUM_TYPE);

    Ast_Node_Index member = builder->nodes[enum_node].first_child;
    // Every member is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && member != AST_NODE_INDEX_NONE; i += 1) {
        if (str_equals(builder->nodes[member].payload.enum_member.name, name)) {
            *number = i;
            return true;
        }
        member = builder->nodes[member].next_sibling;
    }

    return false;
}

/**
 * Returns the enum that `access`, an `AST_NODE_TYPE_FIELD_ACCESS`, is a member of, as in
 * `Color.RED`: the name before the dot is a constant that is an enum. Returns
 * `AST_NODE_INDEX_NONE` when it is the access of a field, which is the usual meaning of the dot.
 */
static Ast_Node_Index wasm_enum_of_access(Wasm_Builder const *builder, Ast_Node_Index access) {
    assert(builder->nodes[access].node_type == AST_NODE_TYPE_FIELD_ACCESS);

    Ast_Node_Index base = builder->nodes[access].first_child;
    if (builder->nodes[base].node_type != AST_NODE_TYPE_IDENTIFIER ||
        builder->bindings[base].kind != SEMANTIC_BINDING_KIND_CONSTANT) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index value = builder->nodes[builder->bindings[base].target].first_child;
    if (builder->nodes[value].node_type != AST_NODE_TYPE_ENUM_TYPE) {
        return AST_NODE_INDEX_NONE;
    }
    return value;
}

/**
 * Returns the node that has `child` as one of its children, or `AST_NODE_INDEX_NONE` when there is
 * none, which is the case for the root of the tree. The nodes do not know their parents, which the
 * table of the nodes has.
 */
static Ast_Node_Index wasm_parent_find(Wasm_Builder const *builder, Ast_Node_Index child) {
    return builder->table->entries[child].parent;
}

/**
 * Returns the type of the struct literal `literal`: the struct that it names, or for a literal
 * without a name the type of the field that it is the value of, which is found from the literal
 * around it. The kind is `WASM_VALUE_TYPE_NONE` when there is none.
 */
static Wasm_Type wasm_struct_literal_type(Wasm_Builder const *builder, Ast_Node_Index literal) {
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_STRUCT_LITERAL);

    // The names of the fields from the literal outwards, up to the literal that has a name.
    Str names[AST_BLOCK_DEPTH_MAX];
    size_t name_count = 0;
    Wasm_Type type = wasm_type_make(WASM_VALUE_TYPE_NONE);
    Ast_Node_Index current = literal;
    for (size_t i = 0; i <= AST_BLOCK_DEPTH_MAX; i += 1) {
        Str name = builder->nodes[current].payload.struct_literal.name;
        if (name.bytes != NULL) {
            type = wasm_type_of_name(builder, name);
            break;
        }

        Ast_Node_Index initializer = wasm_parent_find(builder, current);
        if (initializer == AST_NODE_INDEX_NONE ||
            builder->nodes[initializer].node_type != AST_NODE_TYPE_FIELD_INITIALIZER ||
            name_count == AST_BLOCK_DEPTH_MAX) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
        names[name_count] = builder->nodes[initializer].payload.field_initializer.name;
        name_count += 1;

        current = wasm_parent_find(builder, initializer);
        if (current == AST_NODE_INDEX_NONE ||
            builder->nodes[current].node_type != AST_NODE_TYPE_STRUCT_LITERAL) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
    }

    for (size_t i = name_count; i > 0; i -= 1) {
        size_t slot_offset = 0;
        if (type.kind != WASM_VALUE_TYPE_STRUCT ||
            not wasm_struct_field_find(builder, type.definition, names[i - 1], &slot_offset, NULL,
                                       &type)) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
    }
    return type;
}

/**
 * Returns the enum that the member `literal`, an `AST_NODE_TYPE_ENUM_LITERAL` such as `.RED`, is
 * a member of, which is the one that the place it is in wants, see `wasm_literal_expected_type`.
 * Returns `AST_NODE_INDEX_NONE` when the place does not say, which is an error. `definition` is the
 * constant that the literal is in.
 */
static Ast_Node_Index wasm_enum_literal_expected(Wasm_Builder const *builder,
                                                 Ast_Node_Index definition,
                                                 Ast_Node_Index literal) {
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_ENUM_LITERAL);

    Wasm_Type expected = wasm_literal_expected_type(builder, definition, literal);
    if (expected.kind != WASM_VALUE_TYPE_ENUM) {
        return AST_NODE_INDEX_NONE;
    }
    return expected.definition;
}

/**
 * Returns the type that the place of `literal`, an enum literal such as `.RED` or a constant,
 * wants: the type of the variable that it is the value of, of what it is assigned to, of the result
 * of the procedure it is returned from, of the parameter or the field or the element that it is
 * given to, or of what it is compared with. Returns a type of the kind `WASM_VALUE_TYPE_NONE` when
 * the place does not say. `definition` is the constant that the literal is in.
 */
static Wasm_Type wasm_literal_expected_type(Wasm_Builder const *builder,
                                            Ast_Node_Index definition, Ast_Node_Index literal) {
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_ENUM_LITERAL ||
           wasm_is_constant(builder, literal));

    return wasm_literal_expected_type_in(builder, definition, wasm_parent_find(builder, literal),
                                         literal);
}

/**
 * Returns the type that the place of `literal` wants, as `wasm_literal_expected_type` does, when
 * its parent is known already to be `parent`, so that it is not searched for again. `parent` can be
 * `AST_NODE_INDEX_NONE`, which says nothing.
 */
static Wasm_Type wasm_literal_expected_type_in(Wasm_Builder const *builder,
                                               Ast_Node_Index definition, Ast_Node_Index parent,
                                               Ast_Node_Index literal) {
    assert(literal < builder->node_count);

    if (parent == AST_NODE_INDEX_NONE) {
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }

    Ast_Node const *parent_node = &builder->nodes[parent];
    Wasm_Type expected = wasm_type_make(WASM_VALUE_TYPE_NONE);
    switch (parent_node->node_type) {
    case AST_NODE_TYPE_RETURN_STATEMENT: {
        // The place of the value among the values says which return type it is given.
        size_t position = 0;
        for (Ast_Node_Index value = parent_node->first_child;
             value != literal && value != AST_NODE_INDEX_NONE;
             value = builder->nodes[value].next_sibling) {
            position += 1;
        }
        Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
        if (position < ast_procedure_return_count(&builder->nodes[procedure])) {
            expected = wasm_signature_return_type(builder, procedure, position);
        }
        break;
    }
    case AST_NODE_TYPE_VARIABLE_DEFINITION:
        // The type is the first child when the definition writes it, and the literal is the last.
        if (parent_node->first_child != literal &&
            wasm_node_is_type(builder, parent_node->first_child)) {
            expected = wasm_type_of_node(builder, parent_node->first_child);
        }
        break;
    case AST_NODE_TYPE_ASSIGNMENT:
        if (parent_node->last_child == literal) {
            expected = wasm_expression_type(builder, parent_node->first_child);
        }
        break;
    case AST_NODE_TYPE_CALL: {
        // A value that `append` adds is of the type of the elements of the dynamic array, which is
        // the variable `a` in the first argument, `@a`. A first argument that is something else is
        // an error, see `wasm_build_code_section_body_append`.
        if (wasm_call_is_append(builder, parent)) {
            Ast_Node_Index pointer = parent_node->first_child;
            if (pointer != literal &&
                builder->nodes[pointer].node_type == AST_NODE_TYPE_ADDRESS_OF) {
                Wasm_Type target =
                    wasm_expression_type(builder, builder->nodes[pointer].first_child);
                if (target.kind == WASM_VALUE_TYPE_DYNAMIC) {
                    expected = wasm_type_element(target);
                }
            }
            break;
        }
        // The argument of a conversion to a type of C is of the type that it takes.
        Constant_C_Conversion const *conversion = wasm_call_c_conversion(builder, parent);
        if (conversion != NULL) {
            expected = wasm_constant_type(conversion->parameter);
            break;
        }
        Ast_Node_Index callee = wasm_call_signature(builder, parent);
        size_t position = 0;
        Ast_Node_Index argument = parent_node->first_child;
        while (argument != literal) {
            position += 1;
            argument = builder->nodes[argument].next_sibling;
        }
        if (callee != AST_NODE_INDEX_NONE &&
            position < wasm_signature_parameter_count(builder, callee)) {
            expected = wasm_type_of_node(builder,
                                         wasm_signature_parameter_type(builder, callee, position));
        }
        break;
    }
    case AST_NODE_TYPE_COMPARISON: {
        Ast_Node_Index other = parent_node->first_child;
        if (other == literal) {
            other = parent_node->last_child;
        }
        expected = wasm_expression_type(builder, other);
        break;
    }
    case AST_NODE_TYPE_ADDITION:
    case AST_NODE_TYPE_DIVISION:
    case AST_NODE_TYPE_MODULO:
    case AST_NODE_TYPE_REMAINDER:
    case AST_NODE_TYPE_MULTIPLICATION:
    case AST_NODE_TYPE_SUBTRACTION:
        // A float literal is of the type of the operation. Another operand that is a constant says
        // nothing, so the literal has its own type then, as the operation does.
        expected = wasm_arithmetic_type(builder, parent);
        break;
    case AST_NODE_TYPE_BITWISE_XOR:
    case AST_NODE_TYPE_BITWISE_AND:
    case AST_NODE_TYPE_BITWISE_AND_NOT:
    case AST_NODE_TYPE_BITWISE_OR:
        // An untyped operand and a member of an enum take the type of the operation.
        expected = wasm_bitwise_type(builder, parent);
        break;
    case AST_NODE_TYPE_SHIFT_LEFT:
    case AST_NODE_TYPE_SHIFT_RIGHT:
        // The number that is shifted has the type of the shift, and the count has its own.
        if (parent_node->first_child == literal) {
            expected = wasm_shift_type(builder, parent);
        }
        break;
    case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
    case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
    case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
    case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
        if (parent_node->last_child == literal) {
            expected = wasm_expression_type(builder, parent_node->first_child);
        }
        break;
    case AST_NODE_TYPE_ARRAY_LITERAL:
        // The first child is the type of the array, and the others are its elements.
        if (parent_node->first_child != literal) {
            Wasm_Type array_type = wasm_type_of_node(builder, parent_node->first_child);
            if (wasm_type_is_sequence(array_type)) {
                expected = wasm_type_element(array_type);
            }
        }
        break;
    case AST_NODE_TYPE_FIELD_INITIALIZER: {
        Ast_Node_Index struct_literal = wasm_parent_find(builder, parent);
        if (struct_literal != AST_NODE_INDEX_NONE) {
            Wasm_Type struct_type = wasm_struct_literal_type(builder, struct_literal);
            size_t slot_offset = 0;
            if (struct_type.kind == WASM_VALUE_TYPE_STRUCT) {
                (void)wasm_struct_field_find(builder, struct_type.definition,
                                             parent_node->payload.field_initializer.name,
                                             &slot_offset, NULL, &expected);
            }
        }
        break;
    }
    default:
        break;
    }

    return expected;
}

/**
 * Writes the instruction that pushes the number of the member `member_name` of the enum
 * `enum_node`, which is a 64-bit constant, like any `Int`. Returns false after it recorded an error
 * when the enum has no such member, or when it is not known, which is `AST_NODE_INDEX_NONE`.
 */
static bool wasm_enum_member_write(Wasm_Builder *builder, Ast_Node_Index enum_node,
                                   Str member_name) {
    if (enum_node == AST_NODE_INDEX_NONE) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ENUM_TYPE_UNKNOWN, member_name);
    }

    size_t number = 0;
    if (not wasm_enum_member_find(builder, enum_node, member_name, &number)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ENUM_MEMBER_UNKNOWN, member_name);
    }
    wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(&builder->writer, (int64_t)number);
    return true;
}

/**
 * Returns the type that `type_name` stands for, which is `Bool`, `C_Str`, `Int`, `Str` or the name
 * of a struct, or a type of the kind `WASM_VALUE_TYPE_NONE` if the target does not have a type of
 * that name. The text can have the carets of a pointer type before the name, such as `^Int`, which
 * is how a return type is kept, see `Ast_Node.payload.procedure`, and then the type is a pointer to
 * that. Spaces after a caret are skipped, because the source can have them.
 */
static Wasm_Type wasm_type_of_name(Wasm_Builder const *builder, Str type_name) {
    assert(type_name.bytes != NULL);
    assert(type_name.length > 0);

    // `[]` before a name is an array slice of what the rest is, which is written as text where a
    // type has no node, as in a return type. The rest is a name with carets, as the elements of an
    // array slice are, and never an array again.
    Str element_name = STR_EMPTY;
    bool is_dynamic = false;
    if (ast_type_text_is_sequence(type_name, &element_name, &is_dynamic)) {
        Wasm_Type element = wasm_type_of_element_name(builder, element_name);
        if (element.kind == WASM_VALUE_TYPE_NONE) {
            return element;
        }
        Wasm_Type slice =
            wasm_type_make(is_dynamic ? WASM_VALUE_TYPE_DYNAMIC : WASM_VALUE_TYPE_SLICE);
        slice.element_kind = element.kind;
        slice.element_definition = element.definition;
        slice.element_pointee_kind = element.pointee_kind;
        slice.element_depth = element.depth;
        slice.element_is_c = element.is_c;
        slice.element_narrow_bytes = element.narrow_bytes;
        return slice;
    }
    return wasm_type_of_element_name(builder, type_name);
}

/**
 * Returns the type that the name `type_name` stands for, with the carets of a pointer type before
 * it, which is what the elements of an array slice are, see `wasm_type_of_name`, or a type of the
 * kind `WASM_VALUE_TYPE_NONE` if the target does not have it.
 */
static Wasm_Type wasm_type_of_element_name(Wasm_Builder const *builder, Str type_name) {
    assert(type_name.bytes != NULL);
    assert(type_name.length > 0);

    size_t start = 0;
    size_t depth = 0;
    // Every step consumes a byte, so there are at most as many steps as bytes.
    for (size_t i = 0; i < type_name.length; i += 1) {
        char character = type_name.bytes[start];
        if (character == '^') {
            depth += 1;
        } else if (character != ' ' && character != '\t') {
            break;
        }
        start += 1;
    }
    if (start == type_name.length) {
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }

    Wasm_Type base = wasm_type_of_plain_name(
        builder, str_make(type_name.bytes + start, type_name.length - start));
    if (depth == 0) {
        return base;
    }

    // A pointer to a pointer is one with one more caret, so the type is made from the base once
    // and the carets, which were counted, are set.
    assert(depth <= UINT32_MAX);
    Wasm_Type pointer = wasm_type_pointer_to(base);
    if (pointer.kind == WASM_VALUE_TYPE_POINTER) {
        pointer.depth = (uint32_t)depth;
    }
    return pointer;
}

/**
 * Returns the type that the name `type_name` stands for, which has no carets before it: `Bool`,
 * `Byte`, `C_Str`, `F32`, `F64`, `Int`, `Rune`, `Str` or the name of a struct, or a type of the kind
 * `WASM_VALUE_TYPE_NONE` if the target does not have a type of that name.
 */
static Wasm_Type wasm_type_of_plain_name(Wasm_Builder const *builder, Str type_name) {
    assert(type_name.bytes != NULL);
    assert(type_name.length > 0);

    if (str_equals(type_name, STR("Bool"))) {
        return wasm_type_make(WASM_VALUE_TYPE_BOOL);
    }
    if (str_equals(type_name, STR("Byte"))) {
        return wasm_type_make(WASM_VALUE_TYPE_BYTE);
    }
    if (str_equals(type_name, STR("C_Bool"))) {
        return wasm_type_make_c(WASM_VALUE_TYPE_BOOL);
    }
    if (str_equals(type_name, STR("C_Double"))) {
        return wasm_type_make_c(WASM_VALUE_TYPE_F64);
    }
    if (str_equals(type_name, STR("C_Float"))) {
        return wasm_type_make_c(WASM_VALUE_TYPE_F32);
    }
    if (str_equals(type_name, STR("C_Int"))) {
        return wasm_type_make_c(WASM_VALUE_TYPE_I32);
    }
    if (str_equals(type_name, STR("C_UInt"))) {
        return wasm_type_make_c(WASM_VALUE_TYPE_U32);
    }
    if (str_equals(type_name, STR("C_Str"))) {
        return wasm_type_make(WASM_VALUE_TYPE_C_STR);
    }
    if (str_equals(type_name, STR("F32"))) {
        return wasm_type_make(WASM_VALUE_TYPE_F32);
    }
    if (str_equals(type_name, STR("F64"))) {
        return wasm_type_make(WASM_VALUE_TYPE_F64);
    }
    if (str_equals(type_name, STR("I8"))) {
        return wasm_type_make_narrow(WASM_VALUE_TYPE_I32, 1);
    }
    if (str_equals(type_name, STR("I16"))) {
        return wasm_type_make_narrow(WASM_VALUE_TYPE_I32, 2);
    }
    if (str_equals(type_name, STR("U8"))) {
        return wasm_type_make_narrow(WASM_VALUE_TYPE_U32, 1);
    }
    if (str_equals(type_name, STR("U16"))) {
        return wasm_type_make_narrow(WASM_VALUE_TYPE_U32, 2);
    }
    if (str_equals(type_name, STR("I32"))) {
        return wasm_type_make(WASM_VALUE_TYPE_I32);
    }
    if (str_equals(type_name, STR("I64"))) {
        return wasm_type_make(WASM_VALUE_TYPE_I64);
    }
    if (str_equals(type_name, STR("U32"))) {
        return wasm_type_make(WASM_VALUE_TYPE_U32);
    }
    if (str_equals(type_name, STR("U64"))) {
        return wasm_type_make(WASM_VALUE_TYPE_U64);
    }
    if (str_equals(type_name, STR("Int"))) {
        return wasm_type_make(WASM_VALUE_TYPE_INT);
    }
    if (str_equals(type_name, STR("Rune"))) {
        return wasm_type_make(WASM_VALUE_TYPE_RUNE);
    }
    if (str_equals(type_name, STR("Str"))) {
        return wasm_type_make(WASM_VALUE_TYPE_STR);
    }

    Ast_Node_Index enum_definition = wasm_enum_find(builder, type_name);
    if (enum_definition != AST_NODE_INDEX_NONE) {
        Wasm_Type enum_type = wasm_type_make(WASM_VALUE_TYPE_ENUM);
        enum_type.definition = enum_definition;
        return enum_type;
    }

    Ast_Node_Index definition = wasm_struct_find(builder, type_name);
    if (definition == AST_NODE_INDEX_NONE) {
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }
    Wasm_Type type = wasm_type_make(WASM_VALUE_TYPE_STRUCT);
    type.definition = definition;
    return type;
}

/**
 * Returns the type of `depth` carets before the procedure type `procedure_type`: the type of a
 * pointer to a procedure for one caret, which is what a procedure type is always written with, and
 * a pointer to it for each caret more. The kind is `WASM_VALUE_TYPE_NONE` when a type in the
 * signature is not one that the target has.
 */
static Wasm_Type wasm_type_of_procedure(Wasm_Builder const *builder,
                                        Ast_Node_Index procedure_type, uint32_t depth) {
    assert(builder->nodes[procedure_type].node_type == AST_NODE_TYPE_PROCEDURE_TYPE);
    assert(depth >= 1);

    size_t parameter_count = wasm_signature_parameter_count(builder, procedure_type);
    for (size_t i = 0; i < parameter_count; i += 1) {
        Ast_Node_Index parameter = wasm_signature_parameter_type(builder, procedure_type, i);
        if (wasm_type_of_node(builder, parameter).kind == WASM_VALUE_TYPE_NONE) {
            return wasm_type_make(WASM_VALUE_TYPE_NONE);
        }
    }
    if (wasm_signature_return_unsupported(builder, procedure_type).bytes != NULL) {
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }

    Wasm_Type procedure = wasm_type_make(WASM_VALUE_TYPE_PROCEDURE);
    procedure.definition = wasm_signature_canonical(builder, procedure_type);
    if (depth == 1) {
        return procedure;
    }

    Wasm_Type pointer = wasm_type_pointer_to(procedure);
    assert(pointer.kind == WASM_VALUE_TYPE_POINTER);
    pointer.depth = depth - 1;
    return pointer;
}

/**
 * Returns the type that the type `type` stands for, or a type of the kind `WASM_VALUE_TYPE_NONE`
 * if the target does not have it. The elements of an array and of an array slice can be an `Int`,
 * a `Bool`, a `Str`, a struct or a pointer, and not an array. An array type is an array slice when
 * it has no length. A struct type that is not a name is the type of a field that is a struct of
 * its own.
 */
static Wasm_Type wasm_type_of_node(Wasm_Builder const *builder, Ast_Node_Index type) {
    assert(wasm_node_is_type(builder, type));

    Ast_Node const *type_node = &builder->nodes[type];
    if (type_node->node_type == AST_NODE_TYPE_TYPE_NAME) {
        return wasm_type_of_name(builder, type_node->payload.type_name.name);
    }
    if (type_node->node_type == AST_NODE_TYPE_STRUCT_TYPE) {
        Wasm_Type nested = wasm_type_make(WASM_VALUE_TYPE_STRUCT);
        nested.definition = type;
        return nested;
    }
    if (type_node->node_type == AST_NODE_TYPE_POINTER_TYPE) {
        // Each caret is a node with the rest of the type as its child, down to the name.
        uint32_t depth = 0;
        Ast_Node_Index current = type;
        // Each step goes down one level, so there are fewer steps than nodes.
        for (size_t i = 0; i < builder->node_count &&
                           builder->nodes[current].node_type == AST_NODE_TYPE_POINTER_TYPE;
             i += 1) {
            depth += 1;
            current = builder->nodes[current].first_child;
        }
        assert(builder->nodes[current].node_type == AST_NODE_TYPE_TYPE_NAME ||
               builder->nodes[current].node_type == AST_NODE_TYPE_PROCEDURE_TYPE);
        if (builder->nodes[current].node_type == AST_NODE_TYPE_PROCEDURE_TYPE) {
            return wasm_type_of_procedure(builder, current, depth);
        }

        Wasm_Type pointer = wasm_type_pointer_to(
            wasm_type_of_name(builder, builder->nodes[current].payload.type_name.name));
        if (pointer.kind == WASM_VALUE_TYPE_POINTER) {
            pointer.depth = depth;
        }
        return pointer;
    }

    Ast_Node_Index element_node = type_node->first_child;
    assert(element_node != AST_NODE_INDEX_NONE);
    assert(builder->nodes[element_node].node_type == AST_NODE_TYPE_TYPE_NAME ||
           builder->nodes[element_node].node_type == AST_NODE_TYPE_POINTER_TYPE);
    Wasm_Type element = wasm_type_of_node(builder, element_node);
    if (element.kind == WASM_VALUE_TYPE_NONE) {
        return element;
    }

    Wasm_Type sequence = wasm_type_make(WASM_VALUE_TYPE_ARRAY);
    if (type_node->payload.array_type.length_kind == AST_ARRAY_LENGTH_OMITTED) {
        sequence.kind = WASM_VALUE_TYPE_SLICE;
    }
    if (type_node->payload.array_type.length_kind == AST_ARRAY_LENGTH_DYNAMIC) {
        sequence.kind = WASM_VALUE_TYPE_DYNAMIC;
    }
    if (sequence.kind == WASM_VALUE_TYPE_ARRAY &&
        type_node->payload.array_type.length_kind == AST_ARRAY_LENGTH_FIXED) {
        sequence.length = type_node->payload.array_type.length;
    }
    sequence.element_kind = element.kind;
    sequence.element_definition = element.definition;
    sequence.element_pointee_kind = element.pointee_kind;
    sequence.element_depth = element.depth;
    sequence.element_is_c = element.is_c;
    sequence.element_narrow_bytes = element.narrow_bytes;
    return sequence;
}

/**
 * Returns the type of the elements of the array or array slice type `sequence`.
 */
static Wasm_Type wasm_type_element(Wasm_Type sequence) {
    assert(wasm_type_is_sequence(sequence));

    Wasm_Type element = wasm_type_make(sequence.element_kind);
    element.definition = sequence.element_definition;
    element.pointee_kind = sequence.element_pointee_kind;
    element.depth = sequence.element_depth;
    element.is_c = sequence.element_is_c;
    element.narrow_bytes = sequence.element_narrow_bytes;
    return element;
}

/**
 * Walks the values of the struct `struct_node`, which are its fields one after the other, where a
 * field that is a struct takes the values of its own fields in its place. Each value is a slot: an
 * `Int` is one, a `Bool` is one and a `Str` is two. The struct is walked without calling itself,
 * with an array of the fields that are next in each struct that is open, as deep as
 * `WASM_STRUCT_DEPTH_MAX` allows. Returns the number of slots, or `WASM_SLOT_COUNT_INVALID` when
 * the structs are inside each other too deep, which happens for a struct that contains itself. When
 * `kind` is not NULL and `wanted` is the index of a slot, `*kind` is set to the WebAssembly type of
 * that slot, `WASM_TYPE_I32`, `WASM_TYPE_I64`, `WASM_TYPE_F32` or `WASM_TYPE_F64`. A field with a
 * type that the target does not have counts as one slot, because `wasm_check_structs` rejects it.
 */
static size_t wasm_struct_slots(Wasm_Builder const *builder, Ast_Node_Index struct_node,
                                size_t wanted, byte *kind) {
    assert(struct_node < builder->node_count);
    assert(builder->nodes[struct_node].node_type == AST_NODE_TYPE_STRUCT_TYPE);

    Ast_Node_Index next_fields[WASM_STRUCT_DEPTH_MAX];
    size_t depth = 1;
    next_fields[0] = builder->nodes[struct_node].first_child;

    size_t count = 0;
    for (size_t step = 0; depth > 0; step += 1) {
        if (step == WASM_STRUCT_STEP_MAX) {
            return WASM_SLOT_COUNT_INVALID;
        }

        Ast_Node_Index field = next_fields[depth - 1];
        if (field == AST_NODE_INDEX_NONE) {
            depth -= 1;
            continue;
        }
        next_fields[depth - 1] = builder->nodes[field].next_sibling;

        Ast_Node_Index type_node = builder->nodes[field].first_child;
        Ast_Node_Index nested = AST_NODE_INDEX_NONE;
        // A field with a type that is not named here is one 32-bit value, which is what a pointer
        // is. The struct it points to is not walked, so a struct can have a pointer to itself.
        Wasm_Value_Type leaf = WASM_VALUE_TYPE_BOOL;
        bool is_dynamic = false;
        if (builder->nodes[type_node].node_type == AST_NODE_TYPE_STRUCT_TYPE) {
            nested = type_node;
        } else if (builder->nodes[type_node].node_type == AST_NODE_TYPE_TYPE_NAME) {
            Str name = builder->nodes[type_node].payload.type_name.name;
            if (str_equals(name, STR("Int")) || str_equals(name, STR("I64")) ||
                str_equals(name, STR("U64"))) {
                leaf = WASM_VALUE_TYPE_INT;
            } else if (str_equals(name, STR("F32"))) {
                leaf = WASM_VALUE_TYPE_F32;
            } else if (str_equals(name, STR("F64"))) {
                leaf = WASM_VALUE_TYPE_F64;
            } else if (str_equals(name, STR("Str"))) {
                leaf = WASM_VALUE_TYPE_STR;
            } else if (wasm_enum_find(builder, name) != AST_NODE_INDEX_NONE) {
                // An enum is a number, which is an `Int`.
                leaf = WASM_VALUE_TYPE_INT;
            } else if (not str_equals(name, STR("Bool")) &&
                       not str_equals(name, STR("Byte")) &&
                       not str_equals(name, STR("I32")) &&
                       not str_equals(name, STR("U32")) &&
                       not str_equals(name, STR("C_Bool")) &&
                       not str_equals(name, STR("C_Double")) &&
                       not str_equals(name, STR("C_Float")) &&
                       not str_equals(name, STR("C_Int")) &&
                       not str_equals(name, STR("C_UInt")) &&
                       not str_equals(name, STR("Rune"))) {
                nested = wasm_struct_find(builder, name);
            }
        } else if (builder->nodes[type_node].node_type == AST_NODE_TYPE_ARRAY_TYPE) {
            // An array slice is two 32-bit values, its address and its length, like a `Str`, and a
            // dynamic array has the room that it has as a third. An array of a length that is
            // written is one 32-bit value, the address of its elements, which are in the struct
            // when it is in memory, and are in the leaf that `wasm_slot_place` finds.
            Ast_Array_Length_Kind length_kind = builder->nodes[type_node].payload.array_type
                                                    .length_kind;
            if (length_kind == AST_ARRAY_LENGTH_OMITTED || length_kind == AST_ARRAY_LENGTH_DYNAMIC) {
                leaf = WASM_VALUE_TYPE_STR;
            }
            is_dynamic = length_kind == AST_ARRAY_LENGTH_DYNAMIC;
        }

        if (nested != AST_NODE_INDEX_NONE) {
            if (depth == WASM_STRUCT_DEPTH_MAX) {
                return WASM_SLOT_COUNT_INVALID;
            }
            next_fields[depth] = builder->nodes[nested].first_child;
            depth += 1;
            continue;
        }

        size_t leaf_slot_count = 1;
        if (leaf == WASM_VALUE_TYPE_STR) {
            leaf_slot_count = is_dynamic ? 4 : 2;
        }
        byte leaf_kind = WASM_TYPE_I32;
        if (leaf == WASM_VALUE_TYPE_INT) {
            leaf_kind = WASM_TYPE_I64;
        } else if (leaf == WASM_VALUE_TYPE_F32) {
            leaf_kind = WASM_TYPE_F32;
        } else if (leaf == WASM_VALUE_TYPE_F64) {
            leaf_kind = WASM_TYPE_F64;
        }
        for (size_t slot = 0; slot < leaf_slot_count; slot += 1) {
            if (kind != NULL && count == wanted) {
                *kind = leaf_kind;
            }
            count += 1;
        }
    }

    return count;
}

/**
 * Returns the number of WebAssembly values that a value of `type` takes. `Int` is a 64-bit integer,
 * so that every integer literal, which the tokenizer accepts up to the largest signed 64-bit value,
 * fits. `Bool` is one 32-bit integer, which is 0 for `false` and 1 for `true`, like the result of a
 * WebAssembly comparison. `Str` is the address and the length of its bytes, both 32-bit, because
 * addresses are. An array is the address of its first element, and an array slice the address of
 * its first element and its length in elements. A pointer is the address of what it points to,
 * which is a 32-bit integer like any address. A struct is the values of its fields, see
 * `wasm_struct_slots`. The struct types must have been checked by `wasm_check_structs`.
 */
static size_t wasm_type_slot_count(Wasm_Builder const *builder, Wasm_Type type) {
    switch (type.kind) {
    case WASM_VALUE_TYPE_ARRAY:
    case WASM_VALUE_TYPE_BOOL:
    case WASM_VALUE_TYPE_BYTE:
    case WASM_VALUE_TYPE_C_STR:
    case WASM_VALUE_TYPE_F32:
    case WASM_VALUE_TYPE_F64:
    case WASM_VALUE_TYPE_I32:
    case WASM_VALUE_TYPE_I64:
    case WASM_VALUE_TYPE_INT:
    case WASM_VALUE_TYPE_U32:
    case WASM_VALUE_TYPE_U64:
    case WASM_VALUE_TYPE_ENUM:
    case WASM_VALUE_TYPE_ENUM_LITERAL:
    case WASM_VALUE_TYPE_NIL:
    case WASM_VALUE_TYPE_POINTER:
    case WASM_VALUE_TYPE_PROCEDURE:
    case WASM_VALUE_TYPE_RUNE:
        return 1;
    case WASM_VALUE_TYPE_DYNAMIC:
    case WASM_VALUE_TYPE_SLICE:
    case WASM_VALUE_TYPE_STR:
        return 2;
    case WASM_VALUE_TYPE_STRUCT: {
        size_t slot_count = wasm_struct_slots(builder, type.definition, SIZE_MAX, NULL);
        assert(slot_count != WASM_SLOT_COUNT_INVALID);
        return slot_count;
    }
    case WASM_VALUE_TYPE_NONE:
        break;
    }

    // Unreachable: a type that the target does not have takes no place anywhere.
    assert(false);
    return 0;
}

/**
 * Returns the WebAssembly type of the slot at index `slot` of a value of `type`: `WASM_TYPE_I64`
 * for an `Int`, `WASM_TYPE_F32` for an `F32`, `WASM_TYPE_F64` for an `F64`, and `WASM_TYPE_I32` for
 * everything else.
 */
static byte wasm_type_slot_kind(Wasm_Builder const *builder, Wasm_Type type, size_t slot) {
    assert(slot < wasm_type_slot_count(builder, type));

    switch (type.kind) {
    case WASM_VALUE_TYPE_F32:
        return WASM_TYPE_F32;
    case WASM_VALUE_TYPE_F64:
        return WASM_TYPE_F64;
    case WASM_VALUE_TYPE_ENUM:
    case WASM_VALUE_TYPE_ENUM_LITERAL:
    case WASM_VALUE_TYPE_I64:
    case WASM_VALUE_TYPE_INT:
    case WASM_VALUE_TYPE_U64:
        return WASM_TYPE_I64;
    case WASM_VALUE_TYPE_ARRAY:
    case WASM_VALUE_TYPE_BOOL:
    case WASM_VALUE_TYPE_BYTE:
    case WASM_VALUE_TYPE_C_STR:
    case WASM_VALUE_TYPE_I32:
    case WASM_VALUE_TYPE_U32:
    case WASM_VALUE_TYPE_NIL:
    case WASM_VALUE_TYPE_POINTER:
    case WASM_VALUE_TYPE_PROCEDURE:
    case WASM_VALUE_TYPE_RUNE:
    case WASM_VALUE_TYPE_DYNAMIC:
    case WASM_VALUE_TYPE_SLICE:
    case WASM_VALUE_TYPE_STR:
        return WASM_TYPE_I32;
    case WASM_VALUE_TYPE_STRUCT: {
        byte kind = WASM_TYPE_I32;
        (void)wasm_struct_slots(builder, type.definition, slot, &kind);
        return kind;
    }
    case WASM_VALUE_TYPE_NONE:
        break;
    }

    // Unreachable: a type that the target does not have takes no place anywhere.
    assert(false);
    return WASM_TYPE_I32;
}

/**
 * Returns the number of bytes that a value of `type`, which is one slot, takes in memory: 1 for a
 * `Byte`, a `C_Bool`, an `I8` and a `U8`, 2 for an `I16` and a `U16`, 4 for the numbers of 32 bits,
 * `I32`, `U32`, `F32` and the ones of C, and 8 for every other, also a pointer, whose 4 bytes are
 * given 8.
 */
static size_t wasm_type_scalar_bytes(Wasm_Type type) {
    // A `C_Bool` is one byte, as a `bool` is in C.
    if (type.kind == WASM_VALUE_TYPE_BYTE || (type.is_c && type.kind == WASM_VALUE_TYPE_BOOL)) {
        return 1;
    }
    if (type.kind == WASM_VALUE_TYPE_I32 || type.kind == WASM_VALUE_TYPE_U32) {
        return type.narrow_bytes != 0 ? type.narrow_bytes : WASM_C_WORD_SIZE_BYTES;
    }
    if (type.kind == WASM_VALUE_TYPE_F32) {
        return WASM_C_WORD_SIZE_BYTES;
    }
    return WASM_ELEMENT_SIZE_BYTES;
}

/**
 * Sets `*size` and `*alignment` to the bytes that a value of `type`, which is not a struct, takes
 * as a field of a struct, and the multiple of bytes that it starts at, which are the same as in the
 * other target: the bytes of `wasm_type_scalar_bytes` for one slot, 16 for a `Str` and an array
 * slice, and 32 for a dynamic array.
 */
static void wasm_type_measure(Wasm_Type type, size_t *size, size_t *alignment) {
    assert(type.kind != WASM_VALUE_TYPE_STRUCT);

    if (type.kind == WASM_VALUE_TYPE_STR || type.kind == WASM_VALUE_TYPE_SLICE) {
        *size = 2 * WASM_ELEMENT_SIZE_BYTES;
        *alignment = WASM_ELEMENT_SIZE_BYTES;
        return;
    }
    if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
        *size = WASM_DYNAMIC_SLOT_COUNT * WASM_ELEMENT_SIZE_BYTES;
        *alignment = WASM_ELEMENT_SIZE_BYTES;
        return;
    }
    *size = wasm_type_scalar_bytes(type);
    *alignment = *size;
}

/**
 * Sets `*size` and `*alignment` of the struct `struct_node`, which is laid out as C lays out a
 * struct: each field is placed at the next multiple of its alignment, the alignment of the struct
 * is the widest of its fields, and its size is made a multiple of that. The struct is walked without
 * recursion, with the field that is next in each struct that is open, as deep as
 * `WASM_STRUCT_DEPTH_MAX`. Returns false when the structs are inside each other deeper than that.
 */
static bool wasm_struct_measure(Wasm_Builder const *builder, Ast_Node_Index struct_node,
                                size_t *size, size_t *alignment) {
    return wasm_struct_measure_nested(builder, struct_node, 0, size, alignment);
}

/**
 * Sets `*size` and `*alignment` of a field of `type`, which is placed in a struct: a struct is
 * measured, see `wasm_struct_measure`, and an array takes the room of all its elements, one after
 * the other, with the alignment of an element, so that a field that is an array is in the struct
 * and not somewhere else. `nesting` is how many arrays of structs the measuring has gone through,
 * so that a struct that holds an array of itself ends. Returns false when the size cannot be worked
 * out: the structs are inside each other too deep, or the array has no length that is known.
 */
static bool wasm_field_measure(Wasm_Builder const *builder, Wasm_Type type, size_t nesting,
                               size_t *size, size_t *alignment) {
    if (type.kind == WASM_VALUE_TYPE_ARRAY) {
        if (type.length < 0 || nesting >= WASM_STRUCT_DEPTH_MAX) {
            return false;
        }
        Wasm_Type element = wasm_type_element(type);
        size_t element_size = 0;
        if (element.kind == WASM_VALUE_TYPE_STRUCT) {
            if (not wasm_struct_measure_nested(builder, element.definition, nesting + 1,
                                               &element_size, alignment)) {
                return false;
            }
        } else {
            wasm_type_measure(element, &element_size, alignment);
        }
        if (element_size != 0 && (size_t)type.length > SIZE_MAX / element_size) {
            return false;
        }
        *size = (size_t)type.length * element_size;
        return true;
    }
    if (type.kind == WASM_VALUE_TYPE_STRUCT) {
        return wasm_struct_measure_nested(builder, type.definition, nesting, size, alignment);
    }
    wasm_type_measure(type, size, alignment);
    return true;
}

/**
 * Does the work of `wasm_struct_measure` for a struct that is `nesting` arrays of structs deep.
 */
static bool wasm_struct_measure_nested(Wasm_Builder const *builder, Ast_Node_Index struct_node,
                                       size_t nesting, size_t *size, size_t *alignment) {
    assert(builder->nodes[struct_node].node_type == AST_NODE_TYPE_STRUCT_TYPE);

    Ast_Node_Index next_fields[WASM_STRUCT_DEPTH_MAX];
    size_t places[WASM_STRUCT_DEPTH_MAX];
    size_t widest[WASM_STRUCT_DEPTH_MAX];
    size_t depth = 1;
    next_fields[0] = builder->nodes[struct_node].first_child;
    places[0] = 0;
    widest[0] = 1;
    for (size_t step = 0; step < WASM_STRUCT_STEP_MAX; step += 1) {
        size_t top = depth - 1;
        Ast_Node_Index field = next_fields[top];
        size_t field_size = 0;
        size_t field_alignment = 1;
        if (field == AST_NODE_INDEX_NONE) {
            // The struct is done, and is a field of the one that has it, which it is placed in.
            field_alignment = widest[top];
            field_size = (places[top] + field_alignment - 1) / field_alignment * field_alignment;
            if (top == 0) {
                *size = field_size;
                *alignment = field_alignment;
                return true;
            }
            depth -= 1;
            top -= 1;
        } else {
            next_fields[top] = builder->nodes[field].next_sibling;
            Wasm_Type type = wasm_type_of_node(builder, builder->nodes[field].first_child);
            if (type.kind == WASM_VALUE_TYPE_STRUCT) {
                if (depth == WASM_STRUCT_DEPTH_MAX) {
                    return false;
                }
                next_fields[depth] = builder->nodes[type.definition].first_child;
                places[depth] = 0;
                widest[depth] = 1;
                depth += 1;
                continue;
            }
            if (not wasm_field_measure(builder, type, nesting, &field_size, &field_alignment)) {
                return false;
            }
        }
        places[top] = (places[top] + field_alignment - 1) / field_alignment * field_alignment +
                      field_size;
        if (field_alignment > widest[top]) {
            widest[top] = field_alignment;
        }
    }
    return false;
}

/**
 * Sets `*offset_bytes` to where the slot `slot` of a value of `type` is in memory, from the start
 * of the value, and `*leaf` to the type of what it is a slot of: the value itself, or the field at
 * the end of the structs that the slot is in. The slots of a `Str` and of the arrays are 8 bytes
 * apart.
 */
static void wasm_slot_place(Wasm_Builder const *builder, Wasm_Type type, size_t slot,
                            size_t *offset_bytes, Wasm_Type *leaf) {
    size_t offset = 0;
    // Each step goes into one struct, so there are at most as many steps as structs inside each
    // other.
    for (size_t depth = 0;
         depth < WASM_STRUCT_DEPTH_MAX && type.kind == WASM_VALUE_TYPE_STRUCT; depth += 1) {
        size_t place = 0;
        Ast_Node_Index field = builder->nodes[type.definition].first_child;
        // Every field is a distinct node, so there cannot be more than there are nodes.
        for (size_t i = 0; i < builder->node_count && field != AST_NODE_INDEX_NONE; i += 1) {
            Wasm_Type field_type = wasm_type_of_node(builder, builder->nodes[field].first_child);
            size_t size = 0;
            size_t alignment = 1;
            bool is_measured = wasm_field_measure(builder, field_type, 0, &size, &alignment);
            assert(is_measured);
            (void)is_measured;
            place = (place + alignment - 1) / alignment * alignment;
            size_t slot_count = field_type.kind == WASM_VALUE_TYPE_DYNAMIC
                                    ? WASM_DYNAMIC_SLOT_COUNT
                                    : wasm_type_slot_count(builder, field_type);
            if (slot < slot_count) {
                offset += place;
                type = field_type;
                break;
            }
            slot -= slot_count;
            place += size;
            field = builder->nodes[field].next_sibling;
        }
    }
    *offset_bytes = offset + slot * WASM_ELEMENT_SIZE_BYTES;
    *leaf = type;
}

/**
 * Returns the number of bytes that an element of `element` type takes in memory: a struct takes its
 * size, see `wasm_struct_measure`, a value of one slot the bytes of `wasm_type_scalar_bytes`, so
 * that an array of numbers is what C takes as one, and the others 8 for each slot.
 */
static size_t wasm_type_stride_bytes(Wasm_Builder const *builder, Wasm_Type element) {
    if (element.kind == WASM_VALUE_TYPE_STRUCT) {
        size_t size = 0;
        size_t alignment = 1;
        bool is_measured = wasm_struct_measure(builder, element.definition, &size, &alignment);
        assert(is_measured);
        (void)is_measured;
        return size;
    }
    size_t size = 0;
    size_t alignment = 1;
    wasm_type_measure(element, &size, &alignment);
    return size;
}

/**
 * Writes the WebAssembly types that a value of `type` is made of, one for each slot.
 */
static void wasm_write_type(Wasm_Builder *builder, Wasm_Type type) {
    size_t slot_count = wasm_type_slot_count(builder, type);
    for (size_t slot = 0; slot < slot_count; slot += 1) {
        wasm_write_byte(&builder->writer, wasm_type_slot_kind(builder, type, slot));
    }
}

/**
 * Returns the number of groups that the locals of a variable of `type` are written as. A group is a
 * count and a WebAssembly type, and neighbors of one type are one group.
 */
static size_t wasm_type_group_count(Wasm_Builder const *builder, Wasm_Type type) {
    size_t slot_count = wasm_type_slot_count(builder, type);
    size_t group_count = 0;
    for (size_t slot = 0; slot < slot_count; slot += 1) {
        if (slot == 0 || wasm_type_slot_kind(builder, type, slot) !=
                             wasm_type_slot_kind(builder, type, slot - 1)) {
            group_count += 1;
        }
    }

    return group_count;
}

/**
 * Writes the groups of locals of a variable of `type`, see `wasm_type_group_count`.
 */
static void wasm_write_type_groups(Wasm_Builder *builder, Wasm_Type type) {
    size_t slot_count = wasm_type_slot_count(builder, type);
    size_t slot = 0;
    // Each step takes one group, which is at least one slot.
    while (slot < slot_count) {
        byte kind = wasm_type_slot_kind(builder, type, slot);
        size_t run = 1;
        while (slot + run < slot_count && wasm_type_slot_kind(builder, type, slot + run) == kind) {
            run += 1;
        }
        wasm_write_unsigned(&builder->writer, run);
        wasm_write_byte(&builder->writer, kind);
        slot += run;
    }
}

/**
 * Returns whether the elements of the array or array slice types `first` and `second` are of the
 * same type: the same kind, and the same struct or the same pointer type when they have one.
 */
static bool wasm_type_elements_equal(Wasm_Type first, Wasm_Type second) {
    return first.element_kind == second.element_kind &&
           first.element_definition == second.element_definition &&
           first.element_is_c == second.element_is_c &&
           first.element_narrow_bytes == second.element_narrow_bytes &&
           first.element_pointee_kind == second.element_pointee_kind &&
           first.element_depth == second.element_depth;
}

/**
 * Returns whether the two types are the same type. Two structs are the same when they are the same
 * definition, a pointer is the same as another when it has as many carets and points to the same
 * type at the end of them, and an array or an array slice is the same as another when the elements
 * are. An enum is the same as another when it is the same definition, and the member of an enum
 * that is written without it is the same as every enum, like `nil` is for a pointer. A pointer to a
 * procedure is the same as another when they have the same signature, which the definition of the
 * type says, see `wasm_signature_canonical`. `nil` is the same as every pointer, because it is a
 * pointer of whatever type is wanted.
 */
static bool wasm_type_equals(Wasm_Type first, Wasm_Type second) {
    if (first.kind != second.kind) {
        bool is_first_pointer = first.kind == WASM_VALUE_TYPE_POINTER ||
                                first.kind == WASM_VALUE_TYPE_PROCEDURE;
        bool is_second_pointer = second.kind == WASM_VALUE_TYPE_POINTER ||
                                 second.kind == WASM_VALUE_TYPE_PROCEDURE;
        return (is_first_pointer && second.kind == WASM_VALUE_TYPE_NIL) ||
               (first.kind == WASM_VALUE_TYPE_NIL && is_second_pointer) ||
               (first.kind == WASM_VALUE_TYPE_ENUM &&
                second.kind == WASM_VALUE_TYPE_ENUM_LITERAL) ||
               (first.kind == WASM_VALUE_TYPE_ENUM_LITERAL &&
                second.kind == WASM_VALUE_TYPE_ENUM);
    }

    switch (first.kind) {
    case WASM_VALUE_TYPE_ENUM:
    case WASM_VALUE_TYPE_PROCEDURE:
    case WASM_VALUE_TYPE_STRUCT:
        return first.definition == second.definition;
    case WASM_VALUE_TYPE_POINTER:
        return first.depth == second.depth && first.pointee_kind == second.pointee_kind &&
               first.definition == second.definition && first.is_c == second.is_c &&
               first.narrow_bytes == second.narrow_bytes;
    case WASM_VALUE_TYPE_ARRAY:
    case WASM_VALUE_TYPE_DYNAMIC:
    case WASM_VALUE_TYPE_SLICE:
        return wasm_type_elements_equal(first, second);
    case WASM_VALUE_TYPE_BOOL:
    case WASM_VALUE_TYPE_BYTE:
    case WASM_VALUE_TYPE_C_STR:
    case WASM_VALUE_TYPE_ENUM_LITERAL:
    case WASM_VALUE_TYPE_F32:
    case WASM_VALUE_TYPE_F64:
    case WASM_VALUE_TYPE_I32:
    case WASM_VALUE_TYPE_I64:
    case WASM_VALUE_TYPE_INT:
    case WASM_VALUE_TYPE_U32:
    case WASM_VALUE_TYPE_U64:
    case WASM_VALUE_TYPE_NIL:
    case WASM_VALUE_TYPE_NONE:
    case WASM_VALUE_TYPE_RUNE:
    case WASM_VALUE_TYPE_STR:
        return first.is_c == second.is_c && first.narrow_bytes == second.narrow_bytes;
    }

    // Unreachable: every kind is handled above.
    assert(false);
    return false;
}

/**
 * Returns whether the value of `expression` can be given where `target` is wanted: a value of the
 * same type, see `wasm_type_accepts`, or a constant that fits in it, see
 * `wasm_constant_is_accepted`.
 */
static bool wasm_expression_is_accepted(Wasm_Builder const *builder, Wasm_Type target,
                                        Ast_Node_Index expression) {
    if (wasm_is_constant(builder, expression)) {
        return wasm_constant_is_accepted(target, builder->constants[expression]);
    }
    return wasm_type_accepts(target, wasm_expression_type(builder, expression)) ||
           wasm_type_is_upcast(builder, target, wasm_expression_type(builder, expression));
}

/**
 * Returns whether `expression` is an untyped constant that is a `Byte` where one is wanted: an
 * integer from 0 to 255, or a rune in the ASCII range.
 */
static bool wasm_is_byte_literal(Wasm_Builder const *builder, Ast_Node_Index expression) {
    assert(expression < builder->node_count);

    return wasm_is_constant(builder, expression) &&
           constant_is_byte(builder->constants[expression]);
}

/**
 * Returns whether the value of `value` is of the type `target` exactly, or is a constant that fits
 * in it, see `wasm_constant_is_accepted`. Nothing else is converted.
 */
static bool wasm_value_is_accepted(Wasm_Builder const *builder, Wasm_Type target,
                                   Ast_Node_Index value) {
    if (wasm_is_constant(builder, value)) {
        return wasm_constant_is_accepted(target, builder->constants[value]);
    }
    return wasm_type_equals(target, wasm_expression_type(builder, value)) ||
           wasm_type_is_upcast(builder, target, wasm_expression_type(builder, value));
}

/**
 * Returns whether `expression` is known when the program is compiled, so that it is written as the
 * instruction that pushes its value, and fits where its value is given in the type that is wanted
 * there. The analysis filled the entry of every expression that can be a constant.
 */
static bool wasm_is_constant(Wasm_Builder const *builder, Ast_Node_Index expression) {
    assert(expression < builder->node_count);

    return builder->constants[expression].status == CONSTANT_STATUS_OK;
}

/**
 * Returns the type that a constant of `type` is in this target where nothing else says, see
 * `constant_type_default`.
 */
static Wasm_Type wasm_constant_type(Constant_Type type) {
    switch (constant_type_default(type)) {
    case CONSTANT_TYPE_BOOL:
        return wasm_type_make(WASM_VALUE_TYPE_BOOL);
    case CONSTANT_TYPE_BYTE:
        return wasm_type_make(WASM_VALUE_TYPE_BYTE);
    case CONSTANT_TYPE_C_BOOL:
        return wasm_type_make_c(WASM_VALUE_TYPE_BOOL);
    case CONSTANT_TYPE_C_DOUBLE:
        return wasm_type_make_c(WASM_VALUE_TYPE_F64);
    case CONSTANT_TYPE_C_FLOAT:
        return wasm_type_make_c(WASM_VALUE_TYPE_F32);
    case CONSTANT_TYPE_C_INT:
        return wasm_type_make_c(WASM_VALUE_TYPE_I32);
    case CONSTANT_TYPE_C_UINT:
        return wasm_type_make_c(WASM_VALUE_TYPE_U32);
    case CONSTANT_TYPE_F32:
        return wasm_type_make(WASM_VALUE_TYPE_F32);
    case CONSTANT_TYPE_F64:
        return wasm_type_make(WASM_VALUE_TYPE_F64);
    case CONSTANT_TYPE_I8:
        return wasm_type_make_narrow(WASM_VALUE_TYPE_I32, 1);
    case CONSTANT_TYPE_I16:
        return wasm_type_make_narrow(WASM_VALUE_TYPE_I32, 2);
    case CONSTANT_TYPE_U8:
        return wasm_type_make_narrow(WASM_VALUE_TYPE_U32, 1);
    case CONSTANT_TYPE_U16:
        return wasm_type_make_narrow(WASM_VALUE_TYPE_U32, 2);
    case CONSTANT_TYPE_I32:
        return wasm_type_make(WASM_VALUE_TYPE_I32);
    case CONSTANT_TYPE_I64:
        return wasm_type_make(WASM_VALUE_TYPE_I64);
    case CONSTANT_TYPE_U32:
        return wasm_type_make(WASM_VALUE_TYPE_U32);
    case CONSTANT_TYPE_U64:
        return wasm_type_make(WASM_VALUE_TYPE_U64);
    case CONSTANT_TYPE_INT:
        return wasm_type_make(WASM_VALUE_TYPE_INT);
    case CONSTANT_TYPE_RUNE:
        return wasm_type_make(WASM_VALUE_TYPE_RUNE);
    case CONSTANT_TYPE_STR:
        return wasm_type_make(WASM_VALUE_TYPE_STR);
    case CONSTANT_TYPE_UNTYPED_BOOL:
    case CONSTANT_TYPE_UNTYPED_FLOAT:
    case CONSTANT_TYPE_UNTYPED_INTEGER:
    case CONSTANT_TYPE_UNTYPED_RUNE:
    case CONSTANT_TYPE_UNTYPED_STRING:
        // The default type is never untyped.
        assert(false);
        break;
    }
    return wasm_type_make(WASM_VALUE_TYPE_NONE);
}

/**
 * Returns whether the constant `value` can be given where `target` is wanted. A typed constant must
 * have that type, like any value. An untyped one becomes any type that holds its value: an untyped
 * integer is an `Int`, or a `Byte` when it is from 0 to 255, an untyped rune is a `Rune`, or a
 * `Byte` when it is in the ASCII range, an untyped float is an `F64`, or an
 * `F32` when it is not above the largest one, an untyped truth value is a `Bool`, and an untyped
 * string is a `Str`, or a `C_Str`, which is the address of the bytes of its literal, because they
 * have a zero after them.
 */
static bool wasm_constant_is_accepted(Wasm_Type target, Constant_Value value) {
    assert(value.status == CONSTANT_STATUS_OK);

    switch (value.type) {
    case CONSTANT_TYPE_BOOL:
    case CONSTANT_TYPE_BYTE:
    case CONSTANT_TYPE_C_BOOL:
    case CONSTANT_TYPE_C_DOUBLE:
    case CONSTANT_TYPE_C_FLOAT:
    case CONSTANT_TYPE_C_INT:
    case CONSTANT_TYPE_C_UINT:
    case CONSTANT_TYPE_F32:
    case CONSTANT_TYPE_F64:
    case CONSTANT_TYPE_I8:
    case CONSTANT_TYPE_I16:
    case CONSTANT_TYPE_U8:
    case CONSTANT_TYPE_U16:
    case CONSTANT_TYPE_I32:
    case CONSTANT_TYPE_I64:
    case CONSTANT_TYPE_INT:
    case CONSTANT_TYPE_RUNE:
    case CONSTANT_TYPE_STR:
    case CONSTANT_TYPE_U32:
    case CONSTANT_TYPE_U64:
        return wasm_type_equals(target, wasm_constant_type(value.type));
    case CONSTANT_TYPE_UNTYPED_BOOL:
        return target.kind == WASM_VALUE_TYPE_BOOL;
    case CONSTANT_TYPE_UNTYPED_FLOAT:
        // An untyped number becomes a type of C when it fits, see `constant_fits_c`.
        if (target.is_c) {
            return target.kind != WASM_VALUE_TYPE_POINTER &&
                   constant_fits_c(wasm_c_constant_type(target), value);
        }
        return (target.kind == WASM_VALUE_TYPE_F32 && constant_is_f32(value)) ||
               target.kind == WASM_VALUE_TYPE_F64;
    case CONSTANT_TYPE_UNTYPED_INTEGER:
        if (target.is_c) {
            return target.kind != WASM_VALUE_TYPE_POINTER &&
                   constant_fits_c(wasm_c_constant_type(target), value);
        }
        if (target.kind == WASM_VALUE_TYPE_I32 || target.kind == WASM_VALUE_TYPE_U32) {
            int64_t lowest = 0;
            int64_t highest = 0;
            return constant_type_range(wasm_integer_constant_type(target), &lowest, &highest) &&
                   value.integer >= lowest && value.integer <= highest;
        }
        return target.kind == WASM_VALUE_TYPE_INT || target.kind == WASM_VALUE_TYPE_I64 ||
               (target.kind == WASM_VALUE_TYPE_BYTE && constant_is_byte(value)) ||
               (target.kind == WASM_VALUE_TYPE_U64 && constant_is_u64(value));
    case CONSTANT_TYPE_UNTYPED_RUNE:
        return target.kind == WASM_VALUE_TYPE_RUNE ||
               (target.kind == WASM_VALUE_TYPE_BYTE && constant_is_byte(value));
    case CONSTANT_TYPE_UNTYPED_STRING:
        return target.kind == WASM_VALUE_TYPE_STR || target.kind == WASM_VALUE_TYPE_C_STR;
    }
    return false;
}

/**
 * Writes the instruction that pushes the constant `value` as a value of the type `target`, which
 * the place of the constant wants, or of its own type when the place does not say, which is a type
 * of the kind `WASM_VALUE_TYPE_NONE`. A number is `i64.const`, or `i32.const` where a `Byte` is
 * wanted, or `f32.const` for a float, a truth value is `i32.const` of 1 or 0, and a string is the
 * address and the length of its literal, or only the address where a `C_Str` is wanted. Whether the
 * constant fits in the type was checked by the place, see `wasm_value_is_accepted`, so a value that
 * does not fit is only written where an error was recorded already, and the module is not used.
 */
static void wasm_constant_write(Wasm_Builder *builder, Constant_Value value, Wasm_Type target) {
    assert(value.status == CONSTANT_STATUS_OK);

    Wasm_Type type = target;
    if (not wasm_constant_is_accepted(target, value)) {
        type = wasm_constant_type(value.type);
    }
    // A number that becomes a type of C is made the number of that type, such as the float of an
    // integer.
    if (type.is_c && type.kind != WASM_VALUE_TYPE_POINTER) {
        value = constant_to_c(wasm_c_constant_type(type), value);
    }

    switch (type.kind) {
    case WASM_VALUE_TYPE_BOOL:
    case WASM_VALUE_TYPE_BYTE:
    case WASM_VALUE_TYPE_I32:
    case WASM_VALUE_TYPE_RUNE:
        wasm_write_i32_const(&builder->writer, value.integer);
        break;
    case WASM_VALUE_TYPE_U32:
        // A number above 2147483647 is the negative number that has its 32 bits.
        wasm_write_i32_const(&builder->writer, (int32_t)(uint32_t)value.integer);
        break;
    case WASM_VALUE_TYPE_C_STR:
        wasm_build_code_section_body_string(builder, value.string, true);
        break;
    case WASM_VALUE_TYPE_F32:
    case WASM_VALUE_TYPE_F64:
        wasm_write_float_const(&builder->writer, type, value.floating);
        break;
    case WASM_VALUE_TYPE_STR:
        wasm_build_code_section_body_string(builder, value.string, false);
        break;
    default:
        assert(type.kind == WASM_VALUE_TYPE_INT || type.kind == WASM_VALUE_TYPE_I64 ||
               type.kind == WASM_VALUE_TYPE_U64);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(&builder->writer, value.integer);
        break;
    }
}

/**
 * Returns whether a value of the type `value` can be given where `target` is wanted: the same
 * type, or an array where an array slice of the same elements is, because the slice then views all
 * of its elements.
 */
static bool wasm_type_accepts(Wasm_Type target, Wasm_Type value) {
    if (wasm_type_equals(target, value)) {
        return true;
    }
    return target.kind == WASM_VALUE_TYPE_SLICE && value.kind == WASM_VALUE_TYPE_ARRAY &&
           wasm_type_elements_equal(target, value);
}

/**
 * Returns the number of parameters of `signature`, which is an `AST_NODE_TYPE_PROCEDURE` or an
 * `AST_NODE_TYPE_PROCEDURE_TYPE`.
 */
static size_t wasm_signature_parameter_count(Wasm_Builder const *builder,
                                             Ast_Node_Index signature) {
    assert(signature < builder->node_count);

    if (builder->nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE) {
        return wasm_parameter_count(builder, signature);
    }
    assert(builder->nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE_TYPE);
    // The children of a procedure type are the types of its parameters, and nothing else.
    return wasm_children_count(builder, signature);
}

/**
 * Returns the type of the parameter at `position` of `signature`, which is an
 * `AST_NODE_TYPE_PROCEDURE` or an `AST_NODE_TYPE_PROCEDURE_TYPE`, as the node of the type. The
 * parameter of a procedure is a node that has the type as its child, and the parameter of a
 * procedure type is the node of its type.
 */
static Ast_Node_Index wasm_signature_parameter_type(Wasm_Builder const *builder,
                                                    Ast_Node_Index signature, size_t position) {
    assert(position < wasm_signature_parameter_count(builder, signature));

    Ast_Node_Index parameter = builder->nodes[signature].first_child;
    for (size_t i = 0; i < position; i += 1) {
        assert(parameter != AST_NODE_INDEX_NONE);
        parameter = builder->nodes[parameter].next_sibling;
    }

    assert(parameter != AST_NODE_INDEX_NONE);
    if (builder->nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER) {
        return builder->nodes[parameter].first_child;
    }
    return parameter;
}

/**
 * Returns whether the type `type` has a procedure type at the end of its carets, or of the carets
 * of the type of its elements. A type like that is not compared by what it is made of, see
 * `wasm_signature_equals`.
 */
static bool wasm_type_node_has_procedure(Wasm_Builder const *builder, Ast_Node_Index type) {
    Ast_Node_Index current = type;
    // Each step goes down one level, so there are fewer steps than nodes.
    for (size_t i = 0; i < builder->node_count &&
                       (builder->nodes[current].node_type == AST_NODE_TYPE_ARRAY_TYPE ||
                        builder->nodes[current].node_type == AST_NODE_TYPE_POINTER_TYPE);
         i += 1) {
        current = builder->nodes[current].first_child;
    }
    return builder->nodes[current].node_type == AST_NODE_TYPE_PROCEDURE_TYPE;
}

/**
 * Returns whether the signatures `first` and `second`, each an `AST_NODE_TYPE_PROCEDURE` or an
 * `AST_NODE_TYPE_PROCEDURE_TYPE`, have the same types of parameters and the same return type, or
 * both have none. The names of the parameters do not matter. A parameter that is a pointer to a
 * procedure itself is not compared by what that is made of, so such a signature is the same as
 * itself only: that keeps the comparison from asking for the type of a signature while it is
 * working out which signature that is, and a procedure type cannot be written with one anyway.
 */
static bool wasm_signature_equals(Wasm_Builder const *builder, Ast_Node_Index first,
                                  Ast_Node_Index second) {
    if (first == second) {
        return true;
    }

    size_t parameter_count = wasm_signature_parameter_count(builder, first);
    if (parameter_count != wasm_signature_parameter_count(builder, second) ||
        ast_signature_takes_context(builder->nodes, first) !=
            ast_signature_takes_context(builder->nodes, second)) {
        return false;
    }
    for (size_t i = 0; i < parameter_count; i += 1) {
        Ast_Node_Index first_type = wasm_signature_parameter_type(builder, first, i);
        Ast_Node_Index second_type = wasm_signature_parameter_type(builder, second, i);
        if (wasm_type_node_has_procedure(builder, first_type) ||
            wasm_type_node_has_procedure(builder, second_type)) {
            return false;
        }
        if (not wasm_type_equals(wasm_type_of_node(builder, first_type),
                             wasm_type_of_node(builder, second_type))) {
            return false;
        }
    }

    size_t return_count = ast_procedure_return_count(&builder->nodes[first]);
    if (return_count != ast_procedure_return_count(&builder->nodes[second])) {
        return false;
    }
    for (size_t i = 0; i < return_count; i += 1) {
        if (not wasm_type_equals(wasm_signature_return_type(builder, first, i),
                                 wasm_signature_return_type(builder, second, i))) {
            return false;
        }
    }
    return true;
}

/**
 * Returns the first node, by index, that is an `AST_NODE_TYPE_PROCEDURE` or an
 * `AST_NODE_TYPE_PROCEDURE_TYPE` with the signature of `signature`, which is one of them as well.
 * Every node with one signature has the same answer, so it stands for the signature, and two types
 * of a pointer to a procedure are the same when their answers are, see `wasm_type_equals`.
 */
static Ast_Node_Index wasm_signature_canonical(Wasm_Builder const *builder,
                                               Ast_Node_Index signature) {
    assert(signature < builder->node_count);

    wasm_signatures_add(builder, (size_t)signature + 1);
    return builder->table->entries[signature].canonical;
}

/**
 * Adds the signatures of the nodes below `end` to the table of the nodes, in the order of the
 * nodes, as the canonical one of the same signatures is the first, see
 * `wasm_signature_canonical`.
 */
static void wasm_signatures_add(Wasm_Builder const *builder, size_t end) {
    assert(end <= builder->node_count);

    Node_Table *table = builder->table;
    for (Ast_Node_Index node = table->signature_cursor; node < end; node += 1) {
        table->signature_cursor = node + 1;
        Ast_Node_Type node_type = builder->nodes[node].node_type;
        if (node_type != AST_NODE_TYPE_PROCEDURE && node_type != AST_NODE_TYPE_PROCEDURE_TYPE) {
            continue;
        }
        Ast_Node_Index canonical = node;
        Ast_Node_Index candidate = node_table_signature_first(table, builder->nodes, node);
        // Every signature is a distinct node, so there cannot be more than there are nodes.
        for (size_t i = 0; i < builder->node_count && candidate != AST_NODE_INDEX_NONE; i += 1) {
            if (wasm_signature_equals(builder, candidate, node)) {
                canonical = candidate;
                break;
            }
            candidate = table->entries[candidate].next;
        }
        node_table_signature_add(table, builder->nodes, node, canonical);
    }
}

/**
 * Returns the index of the function type that `call_indirect` has to be given to call a procedure
 * that has the signature `signature`, which is the answer of `wasm_signature_canonical`. A
 * procedure has the type of its function, whose index is the index of the function. A procedure
 * type has its own, after the types of the functions, in the order of the nodes.
 */
static size_t wasm_signature_type_index(Wasm_Builder const *builder, Ast_Node_Index signature) {
    assert(signature < builder->node_count);
    assert(wasm_signature_canonical(builder, signature) == signature);

    if (builder->nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE) {
        // A procedure is the value of a constant of the module.
        return wasm_function_index(builder, wasm_parent_find(builder, signature));
    }
    return builder->foreign_count + builder->definition_count +
           builder->table->entries[signature].number;
}

/**
 * Returns the signature, an `AST_NODE_TYPE_PROCEDURE` or an `AST_NODE_TYPE_PROCEDURE_TYPE`, of
 * what the call `call` calls, or `AST_NODE_INDEX_NONE` when it calls a name that is not a pointer
 * to a procedure. A constant is called by its name, and a variable, a parameter or a global
 * variable is called through the pointer it holds, whose type says the signature.
 */
/**
 * Returns the type of the value that `signature`, an `AST_NODE_TYPE_PROCEDURE` or an
 * `AST_NODE_TYPE_PROCEDURE_TYPE`, returns at position `index`, which is less than the number of
 * values that it returns, or a type of the kind `WASM_VALUE_TYPE_NONE` when the target has no type
 * of that name.
 */
static Wasm_Type wasm_signature_return_type(Wasm_Builder const *builder, Ast_Node_Index signature,
                                            size_t index) {
    assert(signature < builder->node_count);

    return wasm_type_of_name(builder,
                             ast_procedure_return_type_at(&builder->nodes[signature], index));
}

/**
 * Returns the return type of `signature` that the target has no type for, as the text of the
 * source, or a `Str` whose `bytes` is NULL when it has a type for each one.
 */
static Str wasm_signature_return_unsupported(Wasm_Builder const *builder,
                                             Ast_Node_Index signature) {
    assert(signature < builder->node_count);

    size_t count = ast_procedure_return_count(&builder->nodes[signature]);
    for (size_t i = 0; i < count; i += 1) {
        Str name = ast_procedure_return_type_at(&builder->nodes[signature], i);
        Wasm_Type type = wasm_type_of_name(builder, name);
        // A struct that has an array is its other values and the address of each array, which is
        // in the frame of the procedure that returns it, and a frame is gone when it returns, so
        // such a struct is not returned yet.
        if (type.kind == WASM_VALUE_TYPE_NONE || wasm_type_has_array(builder, type, 0)) {
            return name;
        }
    }
    return STR_EMPTY;
}

/**
 * Returns the number of WebAssembly values of a result of the type `type`. A dynamic array is
 * returned whole, so it has the two values that `wasm_type_slot_count` counts, the room for elements
 * and where `make` got them.
 */
static size_t wasm_result_slot_count(Wasm_Builder const *builder, Wasm_Type type) {
    if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
        return WASM_DYNAMIC_SLOT_COUNT;
    }
    return wasm_type_slot_count(builder, type);
}

/**
 * Returns whether one of the values that `signature` returns is a dynamic array.
 */
static bool wasm_signature_returns_dynamic(Wasm_Builder const *builder, Ast_Node_Index signature) {
    size_t count = ast_procedure_return_count(&builder->nodes[signature]);
    for (size_t i = 0; i < count; i += 1) {
        if (wasm_signature_return_type(builder, signature, i).kind == WASM_VALUE_TYPE_DYNAMIC) {
            return true;
        }
    }
    return false;
}

/**
 * Returns the number of WebAssembly values that `signature` returns together, which is more than
 * the number of its return types when one is a `Str`. Its return types must have been checked.
 */
static size_t wasm_signature_return_slot_count(Wasm_Builder const *builder,
                                               Ast_Node_Index signature) {
    assert(signature < builder->node_count);

    size_t count = ast_procedure_return_count(&builder->nodes[signature]);
    size_t slot_count = 0;
    for (size_t i = 0; i < count; i += 1) {
        slot_count +=
            wasm_result_slot_count(builder, wasm_signature_return_type(builder, signature, i));
    }
    return slot_count;
}

/**
 * Returns the type of the value at position `index` that the call `call` gives, or a type of the
 * kind `WASM_VALUE_TYPE_NONE` when the call is not of a procedure that returns that many values.
 */
static Wasm_Type wasm_call_result_type(Wasm_Builder const *builder, Ast_Node_Index call,
                                       size_t index) {
    assert(call < builder->node_count);

    // The value of a type of C that is made of a number, and whether there is one.
    Constant_C_Conversion const *conversion = wasm_call_c_conversion(builder, call);
    if (conversion != NULL) {
        if (index == 0) {
            return wasm_constant_type(conversion->result);
        }
        return wasm_type_make(index == 1 ? WASM_VALUE_TYPE_BOOL : WASM_VALUE_TYPE_NONE);
    }
    // The byte that `try_int_to_byte` makes of a number, and whether there is one.
    if (builder->nodes[call].node_type == AST_NODE_TYPE_CALL &&
        wasm_call_is_try_int_to_byte(builder, call)) {
        if (index == 0) {
            return wasm_type_make(WASM_VALUE_TYPE_BYTE);
        }
        return wasm_type_make(index == 1 ? WASM_VALUE_TYPE_BOOL : WASM_VALUE_TYPE_NONE);
    }
    // The number that `try_str_to_int` makes of a string, and whether it was one.
    if (builder->nodes[call].node_type == AST_NODE_TYPE_CALL &&
        wasm_call_is_try_str_to_int(builder, call)) {
        if (index == 0) {
            return wasm_type_make(WASM_VALUE_TYPE_INT);
        }
        return wasm_type_make(index == 1 ? WASM_VALUE_TYPE_BOOL : WASM_VALUE_TYPE_NONE);
    }
    if (builder->nodes[call].node_type != AST_NODE_TYPE_CALL ||
        wasm_call_is_built_in(builder, call)) {
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }
    Ast_Node_Index callee = wasm_call_signature(builder, call);
    if (callee == AST_NODE_INDEX_NONE ||
        index >= ast_procedure_return_count(&builder->nodes[callee])) {
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }
    return wasm_signature_return_type(builder, callee, index);
}

static Ast_Node_Index wasm_call_signature(Wasm_Builder const *builder, Ast_Node_Index call) {
    assert(call < builder->node_count);
    assert(builder->nodes[call].node_type == AST_NODE_TYPE_CALL);

    Semantic_Binding binding = builder->bindings[call];
    // A call that is bound to nothing is of a built-in procedure, which has no signature.
    if (binding.kind == SEMANTIC_BINDING_KIND_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    if (binding.kind == SEMANTIC_BINDING_KIND_CONSTANT) {
        return wasm_procedure_of(builder, binding.target);
    }

    Wasm_Type type = wasm_binding_value_type(builder, binding);
    if (type.kind != WASM_VALUE_TYPE_PROCEDURE) {
        return AST_NODE_INDEX_NONE;
    }
    return type.definition;
}

/**
 * Returns whether a value of `type` has elements that can be indexed, which an array, a dynamic
 * array and an array slice do.
 */
static bool wasm_type_is_sequence(Wasm_Type type) {
    return type.kind == WASM_VALUE_TYPE_ARRAY || type.kind == WASM_VALUE_TYPE_DYNAMIC ||
           type.kind == WASM_VALUE_TYPE_SLICE;
}

/**
 * Finds the field called `name` of the struct `struct_node`, and sets `*slot_offset` to the number
 * of slots before the field in a value of the struct, `*offset_bytes`, unless it is NULL, to the
 * number of bytes before it in memory, after the padding that its alignment needs, and `*type` to
 * the type of the field. Returns false when the struct has no such field.
 */
static bool wasm_struct_field_find(Wasm_Builder const *builder, Ast_Node_Index struct_node,
                                   Str name, size_t *slot_offset, size_t *offset_bytes,
                                   Wasm_Type *type) {
    assert(struct_node < builder->node_count);
    assert(slot_offset != NULL);
    assert(type != NULL);

    size_t offset = 0;
    size_t place = 0;
    Ast_Node_Index field = builder->nodes[struct_node].first_child;
    // Every field is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && field != AST_NODE_INDEX_NONE; i += 1) {
        Wasm_Type field_type = wasm_type_of_node(builder, builder->nodes[field].first_child);
        size_t size = 0;
        size_t alignment = 1;
        if (offset_bytes != NULL) {
            if (not wasm_field_measure(builder, field_type, 0, &size, &alignment)) {
                return false;
            }
            place = (place + alignment - 1) / alignment * alignment;
        }
        if (str_equals(builder->nodes[field].payload.field.name, name)) {
            *slot_offset = offset;
            if (offset_bytes != NULL) {
                *offset_bytes = place;
            }
            *type = field_type;
            return true;
        }
        // A value of a dynamic array is two slots, but a field has two more, see
        // `wasm_allocator_test_write`.
        offset += field_type.kind == WASM_VALUE_TYPE_DYNAMIC
                      ? WASM_DYNAMIC_SLOT_COUNT
                      : wasm_type_slot_count(builder, field_type);
        place += size;
        field = builder->nodes[field].next_sibling;
    }

    return false;
}

/**
 * Checks the structs: the type of every field must be one that the target has and not an array,
 * and no struct can be inside itself, since it would never end. Returns false after it recorded
 * an error. What comes after can ask for the slots of a struct and assume that they are known.
 */
static bool wasm_check_structs(Wasm_Builder *builder) {
    for (size_t i = 0; i < builder->node_count; i += 1) {
        if (builder->nodes[i].node_type != AST_NODE_TYPE_FIELD) {
            continue;
        }

        // An array slice is the address and the number of its elements, which is a value that can
        // be kept anywhere, as is a dynamic array, whose elements in a field are on the heap, and
        // an array is not.
        Ast_Node_Index type = builder->nodes[i].first_child;
        // An array of a length that is written is in the struct, which is then in memory, see
        // `wasm_variable_is_in_memory`; one without a length, `[const]`, is not.
        if (builder->nodes[type].node_type == AST_NODE_TYPE_ARRAY_TYPE &&
            builder->nodes[type].payload.array_type.length_kind != AST_ARRAY_LENGTH_OMITTED &&
            builder->nodes[type].payload.array_type.length_kind != AST_ARRAY_LENGTH_DYNAMIC &&
            builder->nodes[type].payload.array_type.length_kind != AST_ARRAY_LENGTH_FIXED) {
            return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_TYPE_MISPLACED,
                             wasm_type_subject(builder, type));
        }
        if (builder->nodes[type].node_type == AST_NODE_TYPE_ARRAY_TYPE &&
            wasm_type_of_node(builder, type).kind == WASM_VALUE_TYPE_NONE) {
            return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                             wasm_type_subject(builder, type));
        }
        // A pointer type is checked too: a struct can have a pointer to a struct that is not
        // defined, but not to a type that the target does not have.
        if ((builder->nodes[type].node_type == AST_NODE_TYPE_TYPE_NAME ||
             builder->nodes[type].node_type == AST_NODE_TYPE_POINTER_TYPE) &&
            wasm_type_of_node(builder, type).kind == WASM_VALUE_TYPE_NONE) {
            return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED,
                             wasm_type_subject(builder, type));
        }
    }

    for (size_t i = 0; i < builder->node_count; i += 1) {
        if (builder->nodes[i].node_type != AST_NODE_TYPE_STRUCT_TYPE) {
            continue;
        }
        if (wasm_struct_slots(builder, (Ast_Node_Index)i, SIZE_MAX, NULL) ==
            WASM_SLOT_COUNT_INVALID) {
            Ast_Node_Index first_field = builder->nodes[i].first_child;
            return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_RECURSIVE,
                             builder->nodes[first_field].payload.field.name);
        }
        // The slots do not go into an array, so a struct that holds an array of itself is found
        // out by measuring its bytes, which does.
        size_t size_bytes = 0;
        size_t alignment_bytes = 1;
        if (not wasm_struct_measure(builder, (Ast_Node_Index)i, &size_bytes, &alignment_bytes)) {
            Ast_Node_Index first_field = builder->nodes[i].first_child;
            return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_RECURSIVE,
                             builder->nodes[first_field].payload.field.name);
        }
    }

    return true;
}

/**
 * Returns the `AST_NODE_TYPE_UNION_MATCH` after the type of `field`, which says that the field is
 * in a case of a union match, or `AST_NODE_INDEX_NONE` for a field that is not.
 */
static Ast_Node_Index wasm_field_union_match(Wasm_Builder const *builder, Ast_Node_Index field) {
    assert(builder->nodes[field].node_type == AST_NODE_TYPE_FIELD);

    // The attributes of the field come after the union match, or after the type without one.
    Ast_Node_Index match = builder->nodes[builder->nodes[field].first_child].next_sibling;
    if (match == AST_NODE_INDEX_NONE ||
        builder->nodes[match].node_type != AST_NODE_TYPE_UNION_MATCH) {
        return AST_NODE_INDEX_NONE;
    }
    return match;
}

/**
 * Returns the `AST_NODE_TYPE_FIELD` of the struct `struct_node` that is called `name`, or
 * `AST_NODE_INDEX_NONE` when it has none.
 */
static Ast_Node_Index wasm_struct_field_node_find(Wasm_Builder const *builder,
                                                  Ast_Node_Index struct_node, Str name) {
    assert(builder->nodes[struct_node].node_type == AST_NODE_TYPE_STRUCT_TYPE);

    Ast_Node_Index field = builder->nodes[struct_node].first_child;
    // Every field is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && field != AST_NODE_INDEX_NONE; i += 1) {
        if (str_equals(builder->nodes[field].payload.field.name, name)) {
            return field;
        }
        field = builder->nodes[field].next_sibling;
    }

    return AST_NODE_INDEX_NONE;
}

/**
 * Returns the enum of the field that the union match `union_match`, a child of a field of
 * `struct_node`, is matched against, or `AST_NODE_INDEX_NONE` when that is not a field of the
 * struct that has an enum for its type, or is in a case itself: what the cases are members of
 * must exist whatever the case is.
 */
static Ast_Node_Index wasm_union_enum(Wasm_Builder const *builder, Ast_Node_Index struct_node,
                                      Ast_Node_Index union_match) {
    assert(builder->nodes[union_match].node_type == AST_NODE_TYPE_UNION_MATCH);

    Ast_Node_Index discriminant = wasm_struct_field_node_find(
        builder, struct_node, builder->nodes[union_match].payload.union_match.discriminant);
    if (discriminant == AST_NODE_INDEX_NONE ||
        wasm_field_union_match(builder, discriminant) != AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index type = builder->nodes[discriminant].first_child;
    if (builder->nodes[type].node_type != AST_NODE_TYPE_TYPE_NAME) {
        return AST_NODE_INDEX_NONE;
    }
    return wasm_enum_find(builder, builder->nodes[type].payload.type_name.name);
}

/**
 * Checks the union matches of the structs: the field that is matched must be a field of an enum
 * type that is not in a case, and every case must be a member of that enum. Returns false after it
 * recorded an error. What comes after can ask for the enum of a union match and assume that it
 * is known.
 */
static bool wasm_check_unions(Wasm_Builder *builder) {
    for (size_t i = 0; i < builder->node_count; i += 1) {
        if (builder->nodes[i].node_type != AST_NODE_TYPE_FIELD) {
            continue;
        }
        Ast_Node_Index match = wasm_field_union_match(builder, (Ast_Node_Index)i);
        if (match == AST_NODE_INDEX_NONE) {
            continue;
        }

        Ast_Node_Index struct_node = wasm_parent_find(builder, (Ast_Node_Index)i);
        assert(struct_node != AST_NODE_INDEX_NONE);
        Ast_Node_Index enum_node = wasm_union_enum(builder, struct_node, match);
        if (enum_node == AST_NODE_INDEX_NONE) {
            return wasm_fail(builder, WASM_BUILD_STATUS_UNION_DISCRIMINANT_INVALID,
                             builder->nodes[match].payload.union_match.discriminant);
        }

        Str member = builder->nodes[builder->nodes[match].first_child].payload.union_case.member;
        size_t number = 0;
        if (not wasm_enum_member_find(builder, enum_node, member, &number)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_UNION_CASE_UNKNOWN, member);
        }
    }

    return true;
}

/**
 * Returns the name of the member of the enum `enum_node` that `expression` is, when that is known
 * from the text of the program: `.RED`, or `Color.RED` where `Color` is that enum. Otherwise
 * returns a `Str` whose `bytes` is NULL. The enum of `.RED` is not checked, because the place that
 * it is in, which compares it or gives it to a field, already makes it the enum of the other side.
 */
static Str wasm_union_enum_member_name(Wasm_Builder const *builder, Ast_Node_Index expression,
                                       Ast_Node_Index enum_node) {
    assert(builder->nodes[enum_node].node_type == AST_NODE_TYPE_ENUM_TYPE);

    Ast_Node const *node = &builder->nodes[expression];
    if (node->node_type == AST_NODE_TYPE_ENUM_LITERAL) {
        return node->payload.enum_literal.name;
    }
    if (node->node_type == AST_NODE_TYPE_FIELD_ACCESS &&
        wasm_enum_of_access(builder, expression) == enum_node) {
        return node->payload.field_access.name;
    }

    return STR_EMPTY;
}

/**
 * Returns whether `first` and `second` are the same place: the same variable or parameter, or the
 * same field or what the same pointer points to, of places that are the same. Such a place has the
 * same value at two points of the program as long as nothing assigns to it in between. An element
 * of an array is never taken as the same place as another, because its index may differ.
 */
static bool wasm_path_equals(Wasm_Builder const *builder, Ast_Node_Index first,
                             Ast_Node_Index second) {
    Ast_Node_Index a = first;
    Ast_Node_Index b = second;
    // Each step goes down one node of both, so there are fewer steps than nodes.
    for (size_t i = 0; i < builder->node_count; i += 1) {
        Ast_Node const *node_a = &builder->nodes[a];
        Ast_Node const *node_b = &builder->nodes[b];
        if (node_a->node_type != node_b->node_type) {
            return false;
        }

        if (node_a->node_type == AST_NODE_TYPE_IDENTIFIER) {
            Semantic_Binding binding_a = builder->bindings[a];
            Semantic_Binding binding_b = builder->bindings[b];
            return binding_a.kind == binding_b.kind && binding_a.target == binding_b.target &&
                   binding_a.position == binding_b.position;
        }
        if (node_a->node_type == AST_NODE_TYPE_FIELD_ACCESS) {
            if (not str_equals(node_a->payload.field_access.name,
                           node_b->payload.field_access.name)) {
                return false;
            }
        } else if (node_a->node_type != AST_NODE_TYPE_DEREFERENCE) {
            return false;
        }
        a = node_a->first_child;
        b = node_b->first_child;
    }

    return false;
}

/**
 * Returns whether the statements in `block` can change which case the object `container` is in,
 * which they do when they assign to the field called `discriminant` of it, to the object itself, or
 * to a place it is in, or take the address of one of them, because the address can be used to
 * assign later. `container` is the expression before the dot, such as `t` in `t.identifier`.
 * A pointer to the object that was made elsewhere is not followed, so a call can change the case
 * of an object that is reached through a pointer; see the language specification.
 */
static bool wasm_union_block_changes(Wasm_Builder const *builder, Ast_Node_Index block,
                                     Ast_Node_Index container, Str discriminant) {
    assert(builder->nodes[block].node_type == AST_NODE_TYPE_BLOCK);

    // The nodes of the block are the ones from its own index up to its end.
    for (Ast_Node_Index node = block + 1; node < builder->nodes[block].payload.block.end;
         node += 1) {
        Ast_Node_Type node_type = builder->nodes[node].node_type;
        if (not ast_node_type_is_assignment(node_type) &&
            node_type != AST_NODE_TYPE_ADDRESS_OF) {
            continue;
        }

        // The place that is assigned to, or whose address is taken, is the first child.
        Ast_Node_Index place = builder->nodes[node].first_child;
        if (builder->nodes[place].node_type == AST_NODE_TYPE_FIELD_ACCESS &&
            str_equals(builder->nodes[place].payload.field_access.name, discriminant) &&
            wasm_path_equals(builder, builder->nodes[place].first_child, container)) {
            return true;
        }

        // The object itself or a place that it is in: `t`, and for `a.b.t` also `a.b` and `a`. A
        // pointer that the object is reached through counts as such a place.
        Ast_Node_Index outer = container;
        for (size_t i = 0; i < builder->node_count; i += 1) {
            if (wasm_path_equals(builder, place, outer)) {
                return true;
            }
            Ast_Node_Type outer_type = builder->nodes[outer].node_type;
            if (outer_type != AST_NODE_TYPE_FIELD_ACCESS &&
                outer_type != AST_NODE_TYPE_DEREFERENCE) {
                break;
            }
            outer = builder->nodes[outer].first_child;
        }
    }

    return false;
}

/**
 * Returns whether `condition` holds only when the field of the union match `union_match` of the
 * object `container` is the member of its case, which is when it is a comparison with `==` of the
 * two, or an `and` that has such a comparison among its operands, however deep. The comparison can
 * have either side first. `enum_node` is the enum of the field.
 */
static bool wasm_union_condition_matches(Wasm_Builder const *builder, Ast_Node_Index condition,
                                         Ast_Node_Index container, Ast_Node_Index union_match,
                                         Ast_Node_Index enum_node) {
    assert(builder->nodes[union_match].node_type == AST_NODE_TYPE_UNION_MATCH);

    Str discriminant = builder->nodes[union_match].payload.union_match.discriminant;
    Str member = builder->nodes[builder->nodes[union_match].first_child].payload.union_case.member;

    // The operands of the `and`s that are still to be looked at, kept in an array instead of
    // calling this function again. A condition with more `and`s than fit is not matched.
    Ast_Node_Index pending[WASM_STRUCT_DEPTH_MAX];
    size_t pending_count = 0;
    pending[0] = condition;
    pending_count += 1;

    // Each step takes a node from the condition, so there are fewer steps than nodes.
    for (size_t step = 0; step < builder->node_count && pending_count > 0; step += 1) {
        pending_count -= 1;
        Ast_Node const *node = &builder->nodes[pending[pending_count]];

        if (node->node_type == AST_NODE_TYPE_AND) {
            if (pending_count + 2 > WASM_STRUCT_DEPTH_MAX) {
                return false;
            }
            pending[pending_count] = node->first_child;
            pending[pending_count + 1] = node->last_child;
            pending_count += 2;
            continue;
        }
        if (node->node_type != AST_NODE_TYPE_COMPARISON ||
            node->payload.comparison.operator != AST_COMPARISON_OPERATOR_EQUAL) {
            continue;
        }

        Ast_Node_Index sides[2] = {node->first_child, node->last_child};
        for (size_t side = 0; side < 2; side += 1) {
            Ast_Node const *matched = &builder->nodes[sides[side]];
            if (matched->node_type != AST_NODE_TYPE_FIELD_ACCESS ||
                not str_equals(matched->payload.field_access.name, discriminant) ||
                not wasm_path_equals(builder, matched->first_child, container)) {
                continue;
            }

            Str other_member = wasm_union_enum_member_name(builder, sides[1 - side], enum_node);
            if (other_member.bytes != NULL && str_equals(other_member, member)) {
                return true;
            }
        }
    }

    return false;
}

/**
 * Returns whether the compiler can tell that the field in a case of the union match `union_match`,
 * which the field access `access` reads or assigns, exists. The field is of the object that is the
 * expression before the dot, and that must be known to be in the case. It is where the access is in
 * the block of an if statement, or in an `and` after a comparison, whose condition compares the
 * field that is matched with the member of the case, and where the statements of the block do not
 * change the object, see `wasm_union_block_changes`. The search goes outwards from the access,
 * one node at a time, through all of the if statements around it. `struct_node` is the struct that
 * the field is in.
 */
static bool wasm_union_is_matched(Wasm_Builder const *builder, Ast_Node_Index access,
                                  Ast_Node_Index struct_node, Ast_Node_Index union_match) {
    assert(builder->nodes[access].node_type == AST_NODE_TYPE_FIELD_ACCESS);

    Ast_Node_Index enum_node = wasm_union_enum(builder, struct_node, union_match);
    assert(enum_node != AST_NODE_INDEX_NONE);
    Ast_Node_Index container = builder->nodes[access].first_child;
    Str discriminant = builder->nodes[union_match].payload.union_match.discriminant;

    Ast_Node_Index node = access;
    // Each step goes up one node, so there are fewer steps than nodes.
    for (size_t step = 0; step < builder->node_count; step += 1) {
        Ast_Node_Index parent = wasm_parent_find(builder, node);
        if (parent == AST_NODE_INDEX_NONE ||
            builder->nodes[parent].node_type == AST_NODE_TYPE_PROCEDURE ||
            builder->nodes[parent].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION) {
            return false;
        }

        // The right operand of an `and` is only evaluated when the left one holds.
        if (builder->nodes[parent].node_type == AST_NODE_TYPE_AND &&
            builder->nodes[parent].last_child == node &&
            wasm_union_condition_matches(builder, builder->nodes[parent].first_child, container,
                                         union_match, enum_node)) {
            return true;
        }

        if (builder->nodes[parent].node_type == AST_NODE_TYPE_BLOCK) {
            Ast_Node_Index statement = wasm_parent_find(builder, parent);
            // The children of an if statement are a condition and its block, again and again, and
            // the block of the `else` comes last, with a block before it instead of a condition.
            Ast_Node_Index previous = AST_NODE_INDEX_NONE;
            if (statement != AST_NODE_INDEX_NONE &&
                builder->nodes[statement].node_type == AST_NODE_TYPE_IF_STATEMENT) {
                Ast_Node_Index child = builder->nodes[statement].first_child;
                // The block is one of the children, so there are fewer steps than nodes.
                for (size_t j = 0; j < builder->node_count && child != parent; j += 1) {
                    previous = child;
                    child = builder->nodes[child].next_sibling;
                }
            }
            if (previous != AST_NODE_INDEX_NONE &&
                builder->nodes[previous].node_type != AST_NODE_TYPE_BLOCK &&
                wasm_union_condition_matches(builder, previous, container, union_match,
                                             enum_node) &&
                not wasm_union_block_changes(builder, parent, container, discriminant)) {
                return true;
            }
        }

        node = parent;
    }

    return false;
}

/**
 * Writes the instructions that push the default value of `type`: zero for an `Int`, `false` for a
 * `Bool`, the empty string for a `Str`, an empty array slice for an array slice, and the default of
 * each of its fields for a struct. Every slot of all of them is the number zero, which is why it is
 * one loop over the slots.
 */
static void wasm_default_write(Wasm_Builder *builder, Wasm_Type type) {
    size_t slot_count = wasm_type_slot_count(builder, type);
    for (size_t slot = 0; slot < slot_count; slot += 1) {
        byte kind = wasm_type_slot_kind(builder, type, slot);
        if (kind == WASM_TYPE_I64) {
            wasm_write_byte(&builder->writer, WASM_OPCODE_I64_CONST);
            wasm_write_signed(&builder->writer, 0);
        } else if (kind == WASM_TYPE_F32) {
            wasm_write_f32_const(&builder->writer, 0.0);
        } else if (kind == WASM_TYPE_F64) {
            wasm_write_f64_const(&builder->writer, 0.0);
        } else {
            wasm_write_i32_const(&builder->writer, 0);
        }
    }
}

/**
 * Returns the instruction that loads a slot of the WebAssembly type `kind` from memory.
 */
static byte wasm_load_opcode(byte kind) {
    if (kind == WASM_TYPE_I64) {
        return WASM_OPCODE_I64_LOAD;
    }
    if (kind == WASM_TYPE_F32) {
        return WASM_OPCODE_F32_LOAD;
    }
    if (kind == WASM_TYPE_F64) {
        return WASM_OPCODE_F64_LOAD;
    }
    return WASM_OPCODE_I32_LOAD;
}

/**
 * Returns the instruction that stores a slot of the WebAssembly type `kind` to memory.
 */
static byte wasm_store_opcode(byte kind) {
    if (kind == WASM_TYPE_I64) {
        return WASM_OPCODE_I64_STORE;
    }
    if (kind == WASM_TYPE_F32) {
        return WASM_OPCODE_F32_STORE;
    }
    if (kind == WASM_TYPE_F64) {
        return WASM_OPCODE_F64_STORE;
    }
    return WASM_OPCODE_I32_STORE;
}

/**
 * Returns the instruction that loads the slot `slot` of a value of `type` from memory: a number of
 * 8 or 16 bits is loaded as its bytes, filled in with its sign or with zeros, and any other slot by
 * its WebAssembly type.
 */
static byte wasm_type_load_opcode(Wasm_Builder const *builder, Wasm_Type type, size_t slot) {
    size_t offset_bytes = 0;
    Wasm_Type leaf = type;
    wasm_slot_place(builder, type, slot, &offset_bytes, &leaf);
    bool is_signed = leaf.kind == WASM_VALUE_TYPE_I32;
    if (leaf.kind != WASM_VALUE_TYPE_STR && leaf.kind != WASM_VALUE_TYPE_SLICE &&
        leaf.kind != WASM_VALUE_TYPE_DYNAMIC) {
        if (wasm_type_scalar_bytes(leaf) == 1) {
            return is_signed ? WASM_OPCODE_I32_LOAD8_S : WASM_OPCODE_I32_LOAD8_U;
        }
        if (wasm_type_scalar_bytes(leaf) == 2) {
            return is_signed ? WASM_OPCODE_I32_LOAD16_S : WASM_OPCODE_I32_LOAD16_U;
        }
    }
    return wasm_load_opcode(wasm_type_slot_kind(builder, type, slot));
}

/**
 * Returns the instruction that stores the slot `slot` of a value of `type` to memory, see
 * `wasm_type_load_opcode`.
 */
static byte wasm_type_store_opcode(Wasm_Builder const *builder, Wasm_Type type, size_t slot) {
    size_t offset_bytes = 0;
    Wasm_Type leaf = type;
    wasm_slot_place(builder, type, slot, &offset_bytes, &leaf);
    if (leaf.kind != WASM_VALUE_TYPE_STR && leaf.kind != WASM_VALUE_TYPE_SLICE &&
        leaf.kind != WASM_VALUE_TYPE_DYNAMIC) {
        if (wasm_type_scalar_bytes(leaf) == 1) {
            return WASM_OPCODE_I32_STORE8;
        }
        if (wasm_type_scalar_bytes(leaf) == 2) {
            return WASM_OPCODE_I32_STORE16;
        }
    }
    return wasm_store_opcode(wasm_type_slot_kind(builder, type, slot));
}

/**
 * Returns where the slot `slot` of a value of `type` is in memory, see `wasm_slot_place`.
 */
static size_t wasm_slot_offset_bytes(Wasm_Builder const *builder, Wasm_Type type, size_t slot) {
    size_t offset_bytes = 0;
    Wasm_Type leaf = type;
    wasm_slot_place(builder, type, slot, &offset_bytes, &leaf);
    return offset_bytes;
}

/**
 * Writes the instructions that push the slots of a value of `type` that is in memory, from the
 * local `address` plus `offset_bytes`, each from its place, see `wasm_slot_place`.
 */
static void wasm_slots_load(Wasm_Builder *builder, Wasm_Type type, size_t address,
                            size_t offset_bytes) {
    size_t slot_count = wasm_type_slot_count(builder, type);
    for (size_t slot = 0; slot < slot_count; slot += 1) {
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, address);
        if (wasm_slot_is_array(builder, type, slot)) {
            // The value of an array is where its elements are, which is in the struct.
            wasm_address_add_write(builder, offset_bytes +
                                                wasm_slot_offset_bytes(builder, type, slot));
            continue;
        }
        wasm_write_memory_instruction(
            &builder->writer, wasm_type_load_opcode(builder, type, slot),
            offset_bytes + wasm_slot_offset_bytes(builder, type, slot));
    }
}

/**
 * Returns whether the slot `slot` of a value of `type` is an array that is a field, which is the
 * address of its elements, and which is in memory as its elements are, and not as a value of 32 bits.
 */
static bool wasm_slot_is_array(Wasm_Builder const *builder, Wasm_Type type, size_t slot) {
    size_t offset_bytes = 0;
    Wasm_Type leaf = type;
    wasm_slot_place(builder, type, slot, &offset_bytes, &leaf);
    // Only the type of a field says its length, and the type of any other array does not.
    return leaf.kind == WASM_VALUE_TYPE_ARRAY && leaf.length >= 0;
}

/**
 * Writes the instructions that add `offset_bytes` to the address on top of the stack, which is
 * nothing for 0.
 */
static void wasm_address_add_write(Wasm_Builder *builder, size_t offset_bytes) {
    if (offset_bytes == 0) {
        return;
    }
    wasm_write_i32_const(&builder->writer, (int64_t)offset_bytes);
    wasm_write_byte(&builder->writer, WASM_OPCODE_I32_ADD);
}

/**
 * Writes the instructions that store the array that is the slot `slot` of a value of `type`, whose
 * address is on top of the stack, into the struct at the local `address` plus `offset_bytes`: its
 * elements are copied there, as many as the array of the field has. The address 0, which is no array
 * and is what the default value of a struct has for one, makes all of them zero. The address is
 * held in a scratch local for the test.
 */
static void wasm_slot_array_store(Wasm_Builder *builder, Ast_Node_Index procedure, Wasm_Type type,
                                  size_t slot, size_t address, size_t offset_bytes) {
    size_t place_bytes = 0;
    Wasm_Type leaf = type;
    wasm_slot_place(builder, type, slot, &place_bytes, &leaf);
    size_t size_bytes = 0;
    size_t alignment_bytes = 1;
    bool is_measured = wasm_field_measure(builder, leaf, 0, &size_bytes, &alignment_bytes);
    assert(is_measured);
    (void)is_measured;
    size_t held = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
    Wasm_Writer *writer = &builder->writer;

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, held);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, held);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_address_add_write(builder, offset_bytes + place_bytes);
    wasm_write_i32_const(writer, 0);
    wasm_write_i32_const(writer, (int64_t)size_bytes);
    wasm_write_byte(writer, WASM_OPCODE_PREFIX_MISC);
    wasm_write_unsigned(writer, WASM_OPCODE_MISC_MEMORY_FILL);
    wasm_write_byte(writer, 0x00);
    wasm_write_byte(writer, WASM_OPCODE_ELSE);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_address_add_write(builder, offset_bytes + place_bytes);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, held);
    wasm_write_i32_const(writer, (int64_t)size_bytes);
    wasm_write_byte(writer, WASM_OPCODE_PREFIX_MISC);
    wasm_write_unsigned(writer, WASM_OPCODE_MISC_MEMORY_COPY);
    wasm_write_byte(writer, 0x00);
    wasm_write_byte(writer, 0x00);
    wasm_write_byte(writer, WASM_OPCODE_END);
}

/**
 * Writes the instructions that replace an address on the stack with the slots of a value of
 * `type` that is in memory there, plus `offset_bytes`. A value of one slot is a load. A value of
 * more is loaded from the address kept in a scratch local, which is used between instructions
 * that follow each other only.
 */
static void wasm_slots_load_from_stack(Wasm_Builder *builder, Ast_Node_Index procedure,
                                       Wasm_Type type, size_t offset_bytes) {
    if (wasm_type_slot_count(builder, type) == 1) {
        if (wasm_slot_is_array(builder, type, 0)) {
            wasm_address_add_write(builder, offset_bytes + wasm_slot_offset_bytes(builder, type, 0));
            return;
        }
        wasm_write_memory_instruction(
            &builder->writer, wasm_type_load_opcode(builder, type, 0), offset_bytes);
        return;
    }

    size_t address = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
    wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, address);
    wasm_slots_load(builder, type, address, offset_bytes);
}

/**
 * Writes the instructions that store the slots of a value of `type` that are on the stack to
 * memory, at the local `address` plus `offset_bytes`. The last slot is on top, so the slots are
 * stored from the last to the first, and each one is held in a scratch local while the address is
 * pushed below it, because a store takes the address first.
 */
static void wasm_slots_store(Wasm_Builder *builder, Ast_Node_Index procedure, Wasm_Type type,
                             size_t address, size_t offset_bytes) {
    size_t slot_count = wasm_type_slot_count(builder, type);
    for (size_t slot = slot_count; slot > 0; slot -= 1) {
        if (wasm_slot_is_array(builder, type, slot - 1)) {
            wasm_slot_array_store(builder, procedure, type, slot - 1, address, offset_bytes);
            continue;
        }
        byte kind = wasm_type_slot_kind(builder, type, slot - 1);
        size_t held = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
        if (kind == WASM_TYPE_I64) {
            held = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_64);
        } else if (kind == WASM_TYPE_F32) {
            held = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_F32);
        } else if (kind == WASM_TYPE_F64) {
            held = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_F64);
        }
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_SET, held);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, address);
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, held);
        wasm_write_memory_instruction(&builder->writer,
                                      wasm_type_store_opcode(builder, type, slot - 1),
                                      offset_bytes +
                                          wasm_slot_offset_bytes(builder, type, slot - 1));
    }
}

/**
 * Writes the instructions that move the slots of a value of `type` that are on the stack into the
 * locals or the globals that start at index `first`, with the instruction `opcode`, which is
 * `local.set` or `global.set`. The last slot is on top, so it goes first.
 */
static void wasm_slots_set(Wasm_Builder *builder, Wasm_Type type, byte opcode, size_t first) {
    assert(opcode == WASM_OPCODE_LOCAL_SET || opcode == WASM_OPCODE_GLOBAL_SET);

    size_t slot_count = wasm_type_slot_count(builder, type);
    for (size_t slot = slot_count; slot > 0; slot -= 1) {
        wasm_write_byte(&builder->writer, opcode);
        wasm_write_unsigned(&builder->writer, first + slot - 1);
    }
}

/**
 * Writes the instructions that multiply the 32-bit integer on top of the stack by the size of an
 * element, which is a shift when that is 8 bytes, as it is for the elements of one slot.
 */
static void wasm_scale_write(Wasm_Builder *builder, size_t stride_bytes) {
    assert(stride_bytes > 0);
    assert(stride_bytes <= INT32_MAX);

    if (stride_bytes == 1) {
        return;
    }
    if (stride_bytes == WASM_ELEMENT_SIZE_BYTES) {
        wasm_write_i32_const(&builder->writer, WASM_ELEMENT_SIZE_SHIFT);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_SHL);
    } else {
        wasm_write_i32_const(&builder->writer, (int64_t)stride_bytes);
        wasm_write_byte(&builder->writer, WASM_OPCODE_I32_MUL);
    }
}

/**
 * Returns whether `node` is a field of the information about a type, such as the `members` of
 * `type_info_of(Color).members`: a field access whose first child is `type_info_of`.
 */
static bool wasm_type_info_access_is(Wasm_Builder const *builder, Ast_Node_Index node) {
    assert(node < builder->node_count);

    return builder->nodes[node].node_type == AST_NODE_TYPE_FIELD_ACCESS &&
           builder->nodes[builder->nodes[node].first_child].node_type ==
               AST_NODE_TYPE_TYPE_INFO_OF;
}

/**
 * Returns the enum that the information `info`, an `AST_NODE_TYPE_TYPE_INFO_OF`, is about, which
 * is the `AST_NODE_TYPE_ENUM_TYPE` of the type it names, or `AST_NODE_INDEX_NONE` when that is not
 * an enum. Enums are the only types that the target gives information about.
 */
static Ast_Node_Index wasm_type_info_enum(Wasm_Builder const *builder, Ast_Node_Index info) {
    assert(info < builder->node_count);
    assert(builder->nodes[info].node_type == AST_NODE_TYPE_TYPE_INFO_OF);

    Ast_Node_Index type = builder->nodes[info].first_child;
    if (type == AST_NODE_INDEX_NONE || builder->nodes[type].node_type != AST_NODE_TYPE_TYPE_NAME) {
        return AST_NODE_INDEX_NONE;
    }
    return wasm_enum_find(builder, builder->nodes[type].payload.type_name.name);
}

/**
 * Checks the field access `access`, which must be a `wasm_type_info_access_is`: the type must be an
 * enum, and the field must be one of the information about an enum, which are `name` and
 * `members`. Returns false after it recorded an error.
 */
static bool wasm_type_info_check(Wasm_Builder *builder, Ast_Node_Index access) {
    assert(wasm_type_info_access_is(builder, access));

    Ast_Node_Index info = builder->nodes[access].first_child;
    if (wasm_type_info_enum(builder, info) == AST_NODE_INDEX_NONE) {
        return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_INFO_UNSUPPORTED,
                         wasm_type_subject(builder, builder->nodes[info].first_child));
    }

    Str field = builder->nodes[access].payload.field_access.name;
    if (not str_equals(field, STR("members")) && not str_equals(field, STR("name"))) {
        return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_UNKNOWN, field);
    }
    return true;
}

/**
 * Returns the type of the field access `access`, a `wasm_type_info_access_is`: the members are an
 * array of `Enum_Member_Type_Info`, and the name is a `Str`. The type has the kind
 * `WASM_VALUE_TYPE_NONE` for anything `wasm_type_info_check` rejects.
 */
static Wasm_Type wasm_type_info_type(Wasm_Builder const *builder, Ast_Node_Index access) {
    assert(wasm_type_info_access_is(builder, access));

    if (wasm_type_info_enum(builder, builder->nodes[access].first_child) == AST_NODE_INDEX_NONE) {
        return wasm_type_make(WASM_VALUE_TYPE_NONE);
    }

    Str field = builder->nodes[access].payload.field_access.name;
    if (str_equals(field, STR("name"))) {
        return wasm_type_make(WASM_VALUE_TYPE_STR);
    }
    Ast_Node_Index member_struct = wasm_struct_find(builder, STR("Enum_Member_Type_Info"));
    if (str_equals(field, STR("members")) && member_struct != AST_NODE_INDEX_NONE) {
        Wasm_Type members = wasm_type_make(WASM_VALUE_TYPE_ARRAY);
        members.element_kind = WASM_VALUE_TYPE_STRUCT;
        members.element_definition = member_struct;
        return members;
    }
    return wasm_type_make(WASM_VALUE_TYPE_NONE);
}

/**
 * Returns the number of members in the enum of the field access `access`, a
 * `wasm_type_info_access_is` that was checked: the length of the array of its members.
 */
static size_t wasm_type_info_member_count(Wasm_Builder const *builder, Ast_Node_Index access) {
    assert(wasm_type_info_access_is(builder, access));

    Ast_Node_Index enum_node =
        wasm_type_info_enum(builder, builder->nodes[access].first_child);
    assert(enum_node != AST_NODE_INDEX_NONE);
    return wasm_children_count(builder, enum_node);
}

/**
 * Returns the number of bytes that the information about the enum of `info` takes in the data,
 * which is 0 for a type that is not an enum. It is the table of the members, then the bytes of the
 * name of the enum and of the names of the members, rounded up to a whole element so that whatever
 * follows is aligned. The table has an `Enum_Member_Type_Info` for each member: the address and
 * the length of its name, and its number, each in the 8 bytes of a slot.
 */
static size_t wasm_type_info_region_bytes(Wasm_Builder const *builder, Ast_Node_Index info) {
    Ast_Node_Index enum_node = wasm_type_info_enum(builder, info);
    if (enum_node == AST_NODE_INDEX_NONE) {
        return 0;
    }

    size_t bytes = wasm_children_count(builder, enum_node) * WASM_ENUM_MEMBER_INFO_SLOT_COUNT *
                   WASM_ELEMENT_SIZE_BYTES;
    bytes += builder->nodes[wasm_parent_find(builder, enum_node)]
                 .payload.constant_definition.name.length;
    Ast_Node_Index member = builder->nodes[enum_node].first_child;
    // Every member is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && member != AST_NODE_INDEX_NONE; i += 1) {
        bytes += builder->nodes[member].payload.enum_member.name.length;
        member = builder->nodes[member].next_sibling;
    }
    return (bytes + WASM_ELEMENT_SIZE_BYTES - 1) / WASM_ELEMENT_SIZE_BYTES *
           WASM_ELEMENT_SIZE_BYTES;
}

/**
 * Returns the address in the data of the information that `info` gives. It is after the string
 * literals, rounded up to a whole element, and the information of the nodes before `info` comes
 * first, so the address is found when the code is written, whatever the order of the code is.
 */
static size_t wasm_type_info_address(Wasm_Builder const *builder, Ast_Node_Index info) {
    assert(info < builder->node_count);
    assert(builder->nodes[info].node_type == AST_NODE_TYPE_TYPE_INFO_OF);

    size_t address = 0;
    for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
        if (builder->nodes[node].node_type == AST_NODE_TYPE_STRING_LITERAL) {
            address += wasm_string_size_bytes(&builder->nodes[node]);
        }
    }
    address = (address + WASM_ELEMENT_SIZE_BYTES - 1) / WASM_ELEMENT_SIZE_BYTES *
              WASM_ELEMENT_SIZE_BYTES;

    for (Ast_Node_Index node = 0; node < info; node += 1) {
        if (builder->nodes[node].node_type == AST_NODE_TYPE_TYPE_INFO_OF) {
            address += wasm_type_info_region_bytes(builder, node);
        }
    }
    return address;
}

/**
 * Writes the value of the field access `access`, a `wasm_type_info_access_is` that was checked:
 * for `members` the address of the array in the data, and for `name` the address and the length of
 * the bytes of the name of the enum.
 */
static void wasm_type_info_field_write(Wasm_Builder *builder, Ast_Node_Index access) {
    Ast_Node_Index info = builder->nodes[access].first_child;
    size_t address = wasm_type_info_address(builder, info);
    if (str_equals(builder->nodes[access].payload.field_access.name, STR("members"))) {
        wasm_write_i32_const(&builder->writer, (int64_t)address);
        return;
    }

    Ast_Node_Index enum_node = wasm_type_info_enum(builder, info);
    size_t name_address = address + wasm_children_count(builder, enum_node) *
                                        WASM_ENUM_MEMBER_INFO_SLOT_COUNT * WASM_ELEMENT_SIZE_BYTES;
    wasm_write_i32_const(&builder->writer, (int64_t)name_address);
    wasm_write_i32_const(
        &builder->writer,
        (int64_t)builder->nodes[wasm_parent_find(builder, enum_node)]
            .payload.constant_definition.name.length);
}

/**
 * Writes the bytes that `wasm_type_info_region_bytes` measured for `info`: the table of the
 * members, where each slot is a little-endian number in 8 bytes, and then the names.
 */
static void wasm_type_info_region_write(Wasm_Builder *builder, Ast_Node_Index info) {
    Ast_Node_Index enum_node = wasm_type_info_enum(builder, info);
    assert(enum_node != AST_NODE_INDEX_NONE);

    size_t member_count = wasm_children_count(builder, enum_node);
    Str enum_name = builder->nodes[wasm_parent_find(builder, enum_node)]
                        .payload.constant_definition.name;
    size_t names_address = wasm_type_info_address(builder, info) +
                           member_count * WASM_ENUM_MEMBER_INFO_SLOT_COUNT *
                               WASM_ELEMENT_SIZE_BYTES;

    // The names are in the order of the enum, after the name of the enum itself.
    size_t name_address = names_address + enum_name.length;
    Ast_Node_Index member = builder->nodes[enum_node].first_child;
    // Every member is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && member != AST_NODE_INDEX_NONE; i += 1) {
        Str name = builder->nodes[member].payload.enum_member.name;
        uint64_t slots[WASM_ENUM_MEMBER_INFO_SLOT_COUNT] = {
            (uint64_t)name_address, (uint64_t)name.length, (uint64_t)i};
        for (size_t slot = 0; slot < WASM_ENUM_MEMBER_INFO_SLOT_COUNT; slot += 1) {
            for (size_t shift = 0; shift < WASM_ELEMENT_SIZE_BYTES; shift += 1) {
                wasm_write_byte(&builder->writer, (byte)(slots[slot] >> (8 * shift)));
            }
        }
        name_address += name.length;
        member = builder->nodes[member].next_sibling;
    }

    size_t written_bytes = member_count * WASM_ENUM_MEMBER_INFO_SLOT_COUNT *
                           WASM_ELEMENT_SIZE_BYTES;
    wasm_write_bytes(&builder->writer, (byte const *)enum_name.bytes, enum_name.length);
    written_bytes += enum_name.length;
    member = builder->nodes[enum_node].first_child;
    for (size_t i = 0; i < builder->node_count && member != AST_NODE_INDEX_NONE; i += 1) {
        Str name = builder->nodes[member].payload.enum_member.name;
        wasm_write_bytes(&builder->writer, (byte const *)name.bytes, name.length);
        written_bytes += name.length;
        member = builder->nodes[member].next_sibling;
    }
    for (; written_bytes % WASM_ELEMENT_SIZE_BYTES != 0; written_bytes += 1) {
        wasm_write_byte(&builder->writer, 0);
    }
    assert(written_bytes == wasm_type_info_region_bytes(builder, info));
}

/**
 * Returns whether the call `call` is a call of a built-in procedure that gives two values, which
 * are what it made and whether it could: `try_int_to_byte`, `try_str_to_int` or a
 * conversion to a type of C.
 */
static bool wasm_call_gives_built_in_pair(Wasm_Builder const *builder, Ast_Node_Index call) {
    return wasm_call_c_conversion(builder, call) != NULL ||
           wasm_call_is_try_int_to_byte(builder, call) ||
           wasm_call_is_try_str_to_int(builder, call);
}

/**
 * Returns the built-in procedure that makes a type of C that `call` calls, or NULL when it is not
 * a call of one.
 */
static Constant_C_Conversion const *wasm_call_c_conversion(Wasm_Builder const *builder,
                                                           Ast_Node_Index call) {
    if (builder->nodes[call].node_type != AST_NODE_TYPE_CALL ||
        not wasm_call_is_built_in(builder, call)) {
        return NULL;
    }
    return constant_c_conversion_find(builder->nodes[call].payload.call.name);
}

/**
 * Writes the instructions of the built-in procedure `conversion`, whose argument, a number, is on
 * the stack. It leaves two values in place of it: the value of the type of C that has the number
 * and a `Bool` that says whether there is one. Both are 0 when there is none, which is so for an
 * `I64` or a `U64` outside of the range of 32 bits, and for an `F64` that is finite and further
 * from zero than the largest float. Every other argument has a value of the type of C.
 */
static void wasm_build_code_section_body_c_conversion(Wasm_Builder *builder,
                                                      Ast_Node_Index procedure,
                                                      Constant_C_Conversion const *conversion) {
    Wasm_Writer *writer = &builder->writer;
    Wasm_Value_Type source = wasm_constant_type(conversion->parameter).kind;
    Wasm_Value_Type target = wasm_constant_type(conversion->result).kind;

    bool is_integer_narrowed = source == WASM_VALUE_TYPE_I64 || source == WASM_VALUE_TYPE_U64;
    bool is_float_narrowed = source == WASM_VALUE_TYPE_F64 && target == WASM_VALUE_TYPE_F32;
    if (not is_integer_narrowed && not is_float_narrowed) {
        // A type of C is kept as the type that it works like, so only a float is made wider.
        if (source != target) {
            wasm_write_byte(writer, WASM_OPCODE_F64_PROMOTE_F32);
        }
        wasm_write_byte(writer, WASM_OPCODE_I32_CONST);
        wasm_write_signed(writer, 1);
        return;
    }

    size_t number = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_64);
    if (is_float_narrowed) {
        wasm_write_byte(writer, WASM_OPCODE_I64_REINTERPRET_F64);
    }
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, number);

    if (is_float_narrowed) {
        // The number, or zero when it does not fit, is picked as the bits of the float, which
        // are then rounded to the narrower one.
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, number);
        wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(writer, 0);
        wasm_c_float_fits_write(builder, number);
        wasm_write_byte(writer, WASM_OPCODE_SELECT);
        wasm_write_byte(writer, WASM_OPCODE_F64_REINTERPRET_I64);
        wasm_write_byte(writer, WASM_OPCODE_F32_DEMOTE_F64);
        wasm_c_float_fits_write(builder, number);
        return;
    }

    // The integer is the number times whether it fits, which is 0 when it does not.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, number);
    wasm_write_byte(writer, WASM_OPCODE_I32_WRAP_I64);
    wasm_c_integer_fits_write(builder, source, number);
    wasm_write_byte(writer, WASM_OPCODE_I32_MUL);
    wasm_c_integer_fits_write(builder, source, number);
}

/**
 * Writes the instructions that push whether the `F64` whose bits are in the local `number` has a
 * float: the bits of a float without its sign are in the order of the numbers, with infinity and
 * then the values that are not a number after them, so the numbers that do not fit are the ones
 * whose bits are between those of the largest float and those of infinity. One unsigned
 * comparison of the distance from the first of them finds them.
 */
static void wasm_c_float_fits_write(Wasm_Builder *builder, size_t number) {
    Wasm_Writer *writer = &builder->writer;

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, number);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, INT64_MAX);
    wasm_write_byte(writer, WASM_OPCODE_I64_AND);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, WASM_F64_ABOVE_F32_BITS);
    wasm_write_byte(writer, WASM_OPCODE_I64_SUB);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, WASM_F64_INFINITY_BITS - WASM_F64_ABOVE_F32_BITS);
    wasm_write_byte(writer, WASM_OPCODE_I64_GE_U);
}

/**
 * Writes the instructions that push whether the integer of 64 bits in the local `number`, an
 * `I64` or a `U64` as `source` says, is in the range of 32 bits.
 */
static void wasm_c_integer_fits_write(Wasm_Builder *builder, Wasm_Value_Type source,
                                      size_t number) {
    Wasm_Writer *writer = &builder->writer;

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, number);
    if (source == WASM_VALUE_TYPE_U64) {
        wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
        wasm_write_signed(writer, UINT32_MAX);
        wasm_write_byte(writer, WASM_OPCODE_I64_LE_U);
        return;
    }
    // The number is the same after it is cut down to 32 bits and given its sign again only when it
    // fits, as in `int_to_i32`.
    wasm_write_byte(writer, WASM_OPCODE_I32_WRAP_I64);
    wasm_write_byte(writer, WASM_OPCODE_I64_EXTEND_I32_S);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, number);
    wasm_write_byte(writer, WASM_OPCODE_I64_EQ);
}

/**
 * Returns whether the call `call` is a call of the built-in procedure `try_int_to_byte`.
 */
static bool wasm_call_is_try_int_to_byte(Wasm_Builder const *builder, Ast_Node_Index call) {
    return builder->nodes[call].node_type == AST_NODE_TYPE_CALL &&
           wasm_call_is_built_in(builder, call) &&
           str_equals(builder->nodes[call].payload.call.name, STR("try_int_to_byte"));
}

/**
 * Writes the instructions of the built-in procedure `try_int_to_byte`, whose argument, an `Int`, is
 * on the stack. It leaves two values in place of it: the `Byte` that has the number and a `Bool`
 * that says whether there is one, which there is for a number that is at most 255 as an unsigned
 * number, which a negative one is not. Both values are 0 when there is none.
 */
static void wasm_build_code_section_body_try_int_to_byte(Wasm_Builder *builder,
                                                         Ast_Node_Index procedure) {
    Wasm_Writer *writer = &builder->writer;
    size_t number = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_64);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, number);

    // The byte is the number times whether it fits, which is 0 when it does not.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, number);
    wasm_write_byte(writer, WASM_OPCODE_I32_WRAP_I64);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, number);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, WASM_BYTE_MAX);
    wasm_write_byte(writer, WASM_OPCODE_I64_LE_U);
    wasm_write_byte(writer, WASM_OPCODE_I32_MUL);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, number);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, WASM_BYTE_MAX);
    wasm_write_byte(writer, WASM_OPCODE_I64_LE_U);
}

/**
 * Returns whether the call `call` is a call of the built-in procedure `try_str_to_int`.
 */
static bool wasm_call_is_try_str_to_int(Wasm_Builder const *builder, Ast_Node_Index call) {
    return wasm_call_is_built_in(builder, call) &&
           str_equals(builder->nodes[call].payload.call.name, STR("try_str_to_int"));
}

/**
 * Writes the instructions of the built-in procedure `try_str_to_int`, whose argument is on the stack
 * as an address and a length, and which leaves two values: the number, an `i64`, and an `i32` that
 * is 1 when the text was one and 0 when it was not. The text is an optional `-` and then one or more
 * of the digits 0 to 9, and nothing else, and it must fit in an `Int`. For any other text both
 * values are 0.
 *
 * The number is built as a negative one, one digit at a time with `value * 10 - digit`, because
 * the negative numbers hold one more than the positive ones, so that the smallest `Int` can be
 * written. Before each step the value is compared with the smallest `Int` divided by 10, which is
 * the last that has room for another digit, and a value that is equal to it has room for a digit
 * up to 8. At the end a number without a `-` is negated, which cannot hold the smallest `Int`.
 * The scratch locals are the address of the next byte and the address after the last one, whether
 * there was a `-`, whether the text is a number so far, which are 32-bit, and the value and the
 * digit, which are 64-bit.
 */
static void wasm_build_code_section_body_try_str_to_int(Wasm_Builder *builder,
                                                        Ast_Node_Index procedure) {
    Wasm_Writer *writer = &builder->writer;
    size_t next = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
    size_t end = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
    size_t is_negative = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
    size_t is_number = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_STRING);
    size_t value = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_LOW);
    size_t digit = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_HIGH);

    // The address and the length are taken off the stack, and the end is the address after the
    // last byte.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, end);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, value);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_negative);

    // No bytes is not a number.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_LT_U);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_number);

    // A `-` is taken off, and a digit has to come after it.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_number);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_i32_const(writer, '-');
    wasm_write_byte(writer, WASM_OPCODE_I32_EQ);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_i32_const(writer, 1);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_negative);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_LT_U);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_number);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);

    // Label 0 is the loop and label 1 the block around it, which is left when the text is not a
    // number, or when there are no bytes left.
    wasm_structured_begin(builder, WASM_OPCODE_BLOCK);
    wasm_structured_begin(builder, WASM_OPCODE_LOOP);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_number);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, end);
    wasm_write_byte(writer, WASM_OPCODE_I32_GE_U);
    wasm_write_byte(writer, WASM_OPCODE_BR_IF);
    wasm_write_unsigned(writer, 1);

    // The digit is the byte less the code of 0, and one that is not from 0 to 9 is above 9 as an
    // unsigned number, also when the byte is below the code of 0.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD8_U, 0);
    wasm_write_i32_const(writer, '0');
    wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
    wasm_write_byte(writer, WASM_OPCODE_I64_EXTEND_I32_U);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, digit);

    // The text is not a number when the digit is above 9, or when there is no room for another
    // digit, which is when the value is below the smallest number divided by 10, or is equal to it
    // and the digit is above 8. The `if` is label 0, the loop 1 and the block 2.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, digit);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, 9);
    wasm_write_byte(writer, WASM_OPCODE_I64_GT_U);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, INT64_MIN / 10);
    wasm_write_byte(writer, WASM_OPCODE_I64_LT_S);
    wasm_write_byte(writer, WASM_OPCODE_I32_OR);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, INT64_MIN / 10);
    wasm_write_byte(writer, WASM_OPCODE_I64_EQ);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, digit);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, -(INT64_MIN % 10));
    wasm_write_byte(writer, WASM_OPCODE_I64_GT_U);
    wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    wasm_write_byte(writer, WASM_OPCODE_I32_OR);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_number);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 2);
    wasm_write_byte(writer, WASM_OPCODE_END);

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, 10);
    wasm_write_byte(writer, WASM_OPCODE_I64_MUL);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, digit);
    wasm_write_byte(writer, WASM_OPCODE_I64_SUB);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, value);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, next);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, next);
    wasm_write_byte(writer, WASM_OPCODE_BR);
    wasm_write_unsigned(writer, 0);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);

    // Without a `-` the number is negated, which the smallest `Int` does not survive.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_number);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_negative);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, INT64_MIN);
    wasm_write_byte(writer, WASM_OPCODE_I64_EQ);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, is_number);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
    wasm_write_byte(writer, WASM_OPCODE_I64_SUB);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, value);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);

    // The number, which is 0 when the text is not one, and whether it is.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, value);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_number);
    wasm_write_byte(writer, WASM_OPCODE_I64_EXTEND_I32_U);
    wasm_write_byte(writer, WASM_OPCODE_I64_MUL);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, is_number);
}

/**
 * Returns whether `variable` is the operand of the first argument of a call of `append` in
 * `procedure`, so that the error about it is the one of `append`, which says that only a dynamic
 * array can be appended to, and not that the variable has no address.
 */
static bool wasm_variable_is_append_target(Wasm_Builder const *builder, Ast_Node_Index procedure,
                                           Ast_Node_Index variable) {
    Ast_Node_Index end = ast_procedure_end(builder->nodes, builder->node_count, procedure);
    for (Ast_Node_Index node = procedure + 1; node < end; node += 1) {
        if (builder->nodes[node].node_type != AST_NODE_TYPE_CALL ||
            not wasm_call_is_append(builder, node)) {
            continue;
        }
        Ast_Node_Index pointer = builder->nodes[node].first_child;
        if (pointer == AST_NODE_INDEX_NONE ||
            builder->nodes[pointer].node_type != AST_NODE_TYPE_ADDRESS_OF) {
            continue;
        }
        Ast_Node_Index target = builder->nodes[pointer].first_child;
        if (builder->nodes[target].node_type == AST_NODE_TYPE_IDENTIFIER &&
            builder->bindings[target].kind == SEMANTIC_BINDING_KIND_VARIABLE &&
            builder->bindings[target].target == variable) {
            return true;
        }
    }
    return false;
}

/**
 * Writes the statement `append(@a, value, ...)`, which puts the values at the end of the dynamic
 * array that the variable `a` is. The variable is in the frame, because its address is taken, and
 * it is three values there, like those of any variable: the address of the elements, how many there
 * are, and how many there is room for. When the room is less than the elements and the values need,
 * the stack pointer moves down by twice as much room as is needed, which is the temporary storage
 * that the procedure gives back when it returns, see `wasm_frame_leave`, the elements move there
 * with `memory.copy`, and a program that needs more than the stack has is stopped. Then each value
 * is worked out and stored at the place after the last element, whose address is in a scratch local
 * after that, and the number of elements grows by the number of values. Returns false
 * after it recorded an error.
 */
static bool wasm_build_code_section_body_append(Wasm_Builder *builder, Ast_Node_Index definition,
                                                Ast_Node_Index call) {
    assert(wasm_call_is_append(builder, call));

    Str name = builder->nodes[call].payload.call.name;
    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index pointer = builder->nodes[call].first_child;
    if (pointer == AST_NODE_INDEX_NONE ||
        builder->nodes[pointer].next_sibling == AST_NODE_INDEX_NONE) {
        return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_COUNT_MISMATCH, name);
    }

    // The first argument is `@a`, where `a` is a variable of the procedure that is a dynamic
    // array, which is in the frame because of the `@`, or a field of a struct that is one.
    Ast_Node_Index target = builder->nodes[pointer].first_child;
    bool is_field = wasm_call_is_field_append(builder, call);
    if (not is_field && (builder->nodes[pointer].node_type != AST_NODE_TYPE_ADDRESS_OF ||
                         builder->nodes[target].node_type != AST_NODE_TYPE_IDENTIFIER ||
                         builder->bindings[target].kind != SEMANTIC_BINDING_KIND_VARIABLE)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_APPEND_TARGET_INVALID, name);
    }
    Ast_Node_Index variable = AST_NODE_INDEX_NONE;
    Wasm_Type type = wasm_expression_type(builder, target);
    if (not is_field) {
        variable = builder->bindings[target].target;
        type = wasm_variable_type(builder, variable);
    }
    if (type.kind != WASM_VALUE_TYPE_DYNAMIC ||
        (not is_field && not wasm_variable_is_in_memory(builder, variable))) {
        return wasm_fail(builder, WASM_BUILD_STATUS_APPEND_TARGET_INVALID, name);
    }
    Wasm_Type element = wasm_type_element(type);
    size_t stride = wasm_type_stride_bytes(builder, element);
    size_t value_count = wasm_children_count(builder, call) - 1;
    size_t frame = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME);
    size_t needed = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
    size_t room = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_SECOND);
    size_t address = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_ADDRESS);
    size_t bytes = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
    // The three values are in memory, a slot of 8 bytes each: those of a variable are in the frame,
    // and those of a field at its address, which is kept in a local of its own.
    size_t place = 0;
    if (is_field) {
        frame = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_APPEND);
    } else {
        place = wasm_variable_frame_offset(builder, procedure, variable);
    }
    // The elements of a field, and of a variable that `make` made, are on the heap or in an arena.
    bool is_kept = is_field || wasm_variable_is_made(builder, variable);
    size_t count_place = place + WASM_ELEMENT_SIZE_BYTES;
    size_t room_place = place + 2 * WASM_ELEMENT_SIZE_BYTES;
    Wasm_Writer *writer = &builder->writer;

    // The values of an append to a field are worked out first, and wait on the stack, as they may
    // append to the field too. The address of the field is worked out after them.
    if (is_field) {
        for (Ast_Node_Index value = builder->nodes[pointer].next_sibling;
             value != AST_NODE_INDEX_NONE; value = builder->nodes[value].next_sibling) {
            if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
                return false;
            }
            if (not wasm_value_is_accepted(builder, element, value)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_TYPE_MISMATCH, name);
            }
        }
        if (not wasm_place_address_write(builder, definition, target)) {
            return false;
        }
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, frame);
    }

    // `needed` is the number of elements there are and the values make, and when it is above the
    // room, which is compared as unsigned numbers, the elements move to a place that has room for
    // twice as many.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, count_place);
    wasm_write_i32_const(writer, (int64_t)value_count);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, needed);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, room_place);
    wasm_write_byte(writer, WASM_OPCODE_I32_GT_U);
    wasm_structured_begin(builder, WASM_OPCODE_IF);

    // The new room, and its size in bytes rounded up to 8, which is `(room * stride + 7) & -8`.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, needed);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, needed);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, room);
    wasm_write_i32_const(writer, (int64_t)stride);
    wasm_write_byte(writer, WASM_OPCODE_I32_MUL);
    wasm_write_i32_const(writer, 7);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_i32_const(writer, -8);
    wasm_write_byte(writer, WASM_OPCODE_I32_AND);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, bytes);
    // The elements of a field are on the heap, so that they outlive the procedure. The ones of a
    // variable are in the temporary storage.
    if (is_kept) {
        // `needed` is not needed again, and holds the allocator from here on.
        wasm_allocator_test_write(builder, frame, place, needed);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, needed);
        wasm_structured_begin(builder, WASM_OPCODE_IF);
        wasm_allocator_context_write(builder, procedure);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, needed);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, bytes);
        wasm_write_byte(writer, WASM_OPCODE_I64_EXTEND_I32_U);
        wasm_allocator_call_write(builder, STR("mu.allocator_address"));
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, address);
        wasm_write_byte(writer, WASM_OPCODE_ELSE);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, bytes);
        wasm_write_byte(writer, WASM_OPCODE_CALL);
        wasm_write_unsigned(writer,
                            wasm_heap_function_index(builder, WASM_HEAP_FUNCTION_ALLOCATE));
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, address);
        wasm_write_byte(writer, WASM_OPCODE_END);
    } else {
        // The stack pointer moves down by that, unless it would pass the end of the stack, as it is
        // checked for a frame, see `wasm_frame_enter`.
        wasm_write_byte(writer, WASM_OPCODE_GLOBAL_GET);
        wasm_write_unsigned(writer, wasm_stack_global_index(builder));
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, bytes);
        wasm_write_byte(writer, WASM_OPCODE_I32_SUB);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, address);
        wasm_write_i32_const(writer, (int64_t)builder->stack_limit_bytes);
        wasm_write_byte(writer, WASM_OPCODE_I32_LT_S);
        wasm_structured_trap(builder);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address);
        wasm_write_byte(writer, WASM_OPCODE_GLOBAL_SET);
        wasm_write_unsigned(writer, wasm_stack_global_index(builder));
    }
    // `memory.copy` of the elements there are, from where they are to the new place.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, place);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, count_place);
    wasm_write_i32_const(writer, (int64_t)stride);
    wasm_write_byte(writer, WASM_OPCODE_I32_MUL);
    wasm_write_byte(writer, WASM_OPCODE_PREFIX_MISC);
    wasm_write_unsigned(writer, WASM_OPCODE_MISC_MEMORY_COPY);
    wasm_write_byte(writer, 0x00);
    wasm_write_byte(writer, 0x00);
    // The old place of the elements on the heap is given back, if there is one.
    if (is_kept) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, needed);
        wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
        wasm_structured_begin(builder, WASM_OPCODE_IF);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
        wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, place);
        wasm_structured_begin(builder, WASM_OPCODE_IF);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
        wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, place);
        wasm_write_byte(writer, WASM_OPCODE_CALL);
        wasm_write_unsigned(writer, wasm_heap_function_index(builder, WASM_HEAP_FUNCTION_FREE));
        wasm_write_byte(writer, WASM_OPCODE_END);
        wasm_write_byte(writer, WASM_OPCODE_END);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, needed);
        wasm_structured_begin(builder, WASM_OPCODE_IF);
        wasm_allocator_release_write(builder, procedure, frame, place, needed, stride);
        wasm_write_byte(writer, WASM_OPCODE_END);
    }
    // The variable has the new place and the new room.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, address);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE, place);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, room);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE, room_place);
    wasm_write_byte(writer, WASM_OPCODE_END);

    // Each value goes to the element after the ones there are, and after the values before it. The
    // values of a field are on the stack, so the last one is stored first.
    if (is_field) {
        for (size_t i = value_count; i > 0; i -= 1) {
            wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
            wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, place);
            wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
            wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, count_place);
            wasm_write_i32_const(writer, (int64_t)stride);
            wasm_write_byte(writer, WASM_OPCODE_I32_MUL);
            wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
            wasm_write_i32_const(writer, (int64_t)((i - 1) * stride));
            wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
            wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, address);
            wasm_slots_store(builder, procedure, element, address, 0);
        }
    }
    size_t index = 0;
    for (Ast_Node_Index value = builder->nodes[pointer].next_sibling;
         not is_field && value != AST_NODE_INDEX_NONE; value = builder->nodes[value].next_sibling) {
        if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
            return false;
        }
        if (not wasm_value_is_accepted(builder, element, value)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_TYPE_MISMATCH, name);
        }
        // The address is worked out after the value, which may use the scratch local of an
        // address itself, as a subscript does.
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
        wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, place);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
        wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, count_place);
        wasm_write_i32_const(writer, (int64_t)stride);
        wasm_write_byte(writer, WASM_OPCODE_I32_MUL);
        wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
        wasm_write_i32_const(writer, (int64_t)(index * stride));
        wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, address);
        wasm_slots_store(builder, procedure, element, address, 0);
        index += 1;
    }

    // The number of elements is worked out again, because the scratch locals of the growing may
    // have been used by the values.
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, frame);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, count_place);
    wasm_write_i32_const(writer, (int64_t)value_count);
    wasm_write_byte(writer, WASM_OPCODE_I32_ADD);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE, count_place);
    return true;
}

/**
 * Returns whether the variable `variable` is a dynamic array whose elements are not in the temporary
 * storage: one that `make` made, or that a call returned.
 */
static bool wasm_variable_is_made(Wasm_Builder const *builder, Ast_Node_Index variable) {
    assert(variable < builder->node_count);

    if (builder->nodes[variable].node_type != AST_NODE_TYPE_VARIABLE_DEFINITION) {
        return false;
    }
    // A name after the first of several results has its value from the call of the first.
    size_t position = builder->nodes[variable].result_index;
    Ast_Node_Index leader = variable;
    if (position > 0) {
        leader = ast_variable_leader(builder->nodes, variable);
    }
    Ast_Node_Index value = builder->nodes[leader].last_child;
    if (value == AST_NODE_INDEX_NONE || builder->nodes[value].node_type != AST_NODE_TYPE_CALL) {
        return false;
    }
    if (wasm_call_is_built_in(builder, value)) {
        return wasm_call_is_make(builder, value) && wasm_make_is_dynamic(builder, value);
    }
    Ast_Node_Index callee = wasm_call_signature(builder, value);
    return callee != AST_NODE_INDEX_NONE &&
           position < ast_procedure_return_count(&builder->nodes[callee]) &&
           wasm_signature_return_type(builder, callee, position).kind == WASM_VALUE_TYPE_DYNAMIC;
}

/**
 * Returns whether `value` leaves the four values of a dynamic array on the stack: `make` of one, or
 * a call that returns one.
 */
static bool wasm_value_is_whole_dynamic(Wasm_Builder const *builder, Ast_Node_Index value) {
    if (builder->nodes[value].node_type != AST_NODE_TYPE_CALL) {
        return false;
    }
    if (wasm_call_is_built_in(builder, value) && not wasm_call_is_make(builder, value)) {
        return false;
    }
    return wasm_expression_type(builder, value).kind == WASM_VALUE_TYPE_DYNAMIC;
}

/**
 * Returns whether the call of `make` `call` makes a dynamic array.
 */
static bool wasm_make_is_dynamic(Wasm_Builder const *builder, Ast_Node_Index call) {
    Ast_Node_Index type = builder->nodes[call].first_child;
    return type != AST_NODE_INDEX_NONE &&
           wasm_type_of_node(builder, type).kind == WASM_VALUE_TYPE_DYNAMIC;
}

/**
 * Returns whether the call of `make` `call` is the value of a variable or of a field of a struct
 * literal, or is returned, which are the places that keep the four values of a dynamic array.
 */
static bool wasm_make_is_kept(Wasm_Builder const *builder, Ast_Node_Index call) {
    return ast_call_result_is_kept(builder->nodes, builder->node_count, call);
}

/**
 * Writes the test of where the elements of the dynamic array are whose four values are at `place`
 * from the address in the local `base`: the local `allocator` becomes the address of the allocator
 * that they are of, and 0 when they are not of one. The fourth value is 0 for elements that `make`
 * did not make, 1 for the ones that `make` made without an allocator, and the address of the
 * allocator that was given otherwise.
 */
static void wasm_allocator_test_write(Wasm_Builder *builder, size_t base, size_t place, size_t allocator) {
    Wasm_Writer *writer = &builder->writer;
    size_t from_place = place + 3 * WASM_ELEMENT_SIZE_BYTES;

    wasm_write_i32_const(writer, 0);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, allocator);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, base);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, from_place);
    wasm_write_i32_const(writer, 1);
    wasm_write_byte(writer, WASM_OPCODE_I32_GT_U);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, base);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, from_place);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, allocator);
    wasm_write_byte(writer, WASM_OPCODE_END);
}

/**
 * Returns whether `call` is `destroy` of a dynamic array, and not of an array slice.
 */
static bool wasm_call_is_dynamic_destroy(Wasm_Builder const *builder, Ast_Node_Index call) {
    if (not wasm_call_is_destroy(builder, call) || wasm_children_count(builder, call) != 1) {
        return false;
    }
    Ast_Node_Index argument = builder->nodes[call].first_child;
    return wasm_expression_type(builder, argument).kind == WASM_VALUE_TYPE_DYNAMIC;
}

/**
 * Writes the statement `destroy(a)` of a dynamic array, which is a field of a struct or a variable
 * that `make` made: the elements are given back to the heap, or to their allocator, and the
 * four values are made zero, which is an empty dynamic array. Returns false after it recorded an
 * error.
 */
static bool wasm_build_code_section_body_dynamic_destroy(Wasm_Builder *builder,
                                                         Ast_Node_Index definition,
                                                         Ast_Node_Index call) {
    Str name = builder->nodes[call].payload.call.name;
    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Ast_Node_Index target = builder->nodes[call].first_child;
    bool is_field = builder->nodes[target].node_type == AST_NODE_TYPE_FIELD_ACCESS;
    bool is_made = builder->nodes[target].node_type == AST_NODE_TYPE_IDENTIFIER &&
                   builder->bindings[target].kind == SEMANTIC_BINDING_KIND_VARIABLE &&
                   wasm_variable_is_made(builder, builder->bindings[target].target);
    if (not is_field && not is_made) {
        return wasm_fail(builder, WASM_BUILD_STATUS_CALL_ARGUMENT_TYPE_MISMATCH, name);
    }
    size_t base = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME);
    size_t arena = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FIRST);
    size_t place = 0;
    Wasm_Writer *writer = &builder->writer;
    if (is_field) {
        base = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_APPEND);
        if (not wasm_place_address_write(builder, definition, target)) {
            return false;
        }
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, base);
    } else {
        place = wasm_variable_frame_offset(builder, procedure, builder->bindings[target].target);
    }

    wasm_allocator_test_write(builder, base, place, arena);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, arena);
    wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, base);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, place);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, base);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, place);
    wasm_write_byte(writer, WASM_OPCODE_CALL);
    wasm_write_unsigned(writer, wasm_heap_function_index(builder, WASM_HEAP_FUNCTION_FREE));
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_byte(writer, WASM_OPCODE_END);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, arena);
    wasm_structured_begin(builder, WASM_OPCODE_IF);
    size_t stride = wasm_type_stride_bytes(
        builder, wasm_type_element(wasm_expression_type(builder, target)));
    wasm_allocator_release_write(builder, procedure, base, place, arena, stride);
    wasm_write_byte(writer, WASM_OPCODE_END);
    for (size_t i = 0; i < 4; i += 1) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, base);
        wasm_write_i32_const(writer, 0);
        wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE,
                                      place + i * WASM_ELEMENT_SIZE_BYTES);
    }
    return true;
}

/**
 * Returns whether `call` is a call of the built-in procedure `append`.
 */
static bool wasm_call_is_append(Wasm_Builder const *builder, Ast_Node_Index call) {
    assert(call < builder->node_count);

    return builder->nodes[call].node_type == AST_NODE_TYPE_CALL &&
           wasm_call_is_built_in(builder, call) &&
           str_equals(builder->nodes[call].payload.call.name, STR("append"));
}

/**
 * Returns whether `call` is an `append` to a field of a struct, whose elements are on the heap.
 */
static bool wasm_call_is_field_append(Wasm_Builder const *builder, Ast_Node_Index call) {
    if (not wasm_call_is_append(builder, call)) {
        return false;
    }
    Ast_Node_Index pointer = builder->nodes[call].first_child;
    return pointer != AST_NODE_INDEX_NONE &&
           builder->nodes[pointer].node_type == AST_NODE_TYPE_ADDRESS_OF &&
           builder->nodes[builder->nodes[pointer].first_child].node_type ==
               AST_NODE_TYPE_FIELD_ACCESS;
}

/**
 * Returns whether `call` is a call of the built-in procedure `make`.
 */
static bool wasm_call_is_make(Wasm_Builder const *builder, Ast_Node_Index call) {
    assert(call < builder->node_count);

    return builder->nodes[call].node_type == AST_NODE_TYPE_CALL &&
           wasm_call_is_built_in(builder, call) &&
           str_equals(builder->nodes[call].payload.call.name, STR("make"));
}

/**
 * Returns whether `type` is `^Allocator`, a pointer to the allocator that the language has built
 * in, which `make` can be given.
 */
static bool wasm_type_is_allocator_pointer(Wasm_Builder const *builder, Wasm_Type type) {
    if (type.kind != WASM_VALUE_TYPE_POINTER || type.depth != 1 ||
        type.pointee_kind != WASM_VALUE_TYPE_STRUCT) {
        return false;
    }
    // The definition is the struct, or the constant that names it.
    for (Ast_Node_Index node = 0; node < builder->node_count; node += 1) {
        Ast_Node const *definition = &builder->nodes[node];
        if (definition->node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
            (node == type.definition || definition->first_child == type.definition)) {
            return ast_definition_is_context_type(definition) &&
                   str_equals(definition->payload.constant_definition.name,
                              ast_allocator_type_name());
        }
    }
    return false;
}

/**
 * Returns whether `type` is a pointer to a struct whose first field is an `Allocator`.
 */
static bool wasm_type_starts_with_allocator(Wasm_Builder const *builder, Wasm_Type type) {
    if (type.kind != WASM_VALUE_TYPE_POINTER || type.depth != 1 ||
        type.pointee_kind != WASM_VALUE_TYPE_STRUCT) {
        return false;
    }
    Ast_Node_Index node = type.definition;
    if (builder->nodes[node].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION) {
        node = builder->nodes[node].first_child;
    }
    Ast_Node_Index field = builder->nodes[node].first_child;
    if (field == AST_NODE_INDEX_NONE || builder->nodes[field].node_type != AST_NODE_TYPE_FIELD) {
        return false;
    }
    Ast_Node const *field_type = &builder->nodes[builder->nodes[field].last_child];
    return field_type->node_type == AST_NODE_TYPE_TYPE_NAME &&
           str_equals(field_type->payload.type_name.name, ast_allocator_type_name());
}

/**
 * Returns whether a value of the type `value` is a `^Allocator` where `target` wants one.
 */
static bool wasm_type_is_upcast(Wasm_Builder const *builder, Wasm_Type target, Wasm_Type value) {
    return wasm_type_is_allocator_pointer(builder, target) &&
           wasm_type_starts_with_allocator(builder, value);
}

/**
 * Returns the definition of the constant called `name`, or `AST_NODE_INDEX_NONE` for none.
 */
static Ast_Node_Index wasm_allocator_definition(Wasm_Builder const *builder, Str name) {
    Ast_Node_Index current =
        wasm_constant_find(builder, builder->nodes[builder->module].first_child);
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && current != AST_NODE_INDEX_NONE; i += 1) {
        if (str_equals(builder->nodes[current].payload.constant_definition.name, name)) {
            return current;
        }
        current = wasm_constant_find(builder, builder->nodes[current].next_sibling);
    }
    return AST_NODE_INDEX_NONE;
}

/**
 * Returns the pointer to the procedure called `name`, or 0, which is nil, for none.
 */
static uint64_t wasm_allocator_table_index(Wasm_Builder const *builder, Str name) {
    Ast_Node_Index definition = wasm_allocator_definition(builder, name);
    if (definition == AST_NODE_INDEX_NONE || not builder->has_table) {
        return 0;
    }
    return wasm_procedure_table_index(builder, definition);
}

/**
 * Writes the context that the procedure `procedure` passes on, which is its first parameter, or
 * nil in a contextless one.
 */
static void wasm_allocator_context_write(Wasm_Builder *builder, Ast_Node_Index procedure) {
    if (ast_signature_takes_context(builder->nodes, procedure)) {
        wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, 0);
    } else {
        wasm_write_i32_const(&builder->writer, 0);
    }
}

/**
 * Writes a call of the procedure of `mu:allocator` called `name`.
 */
static void wasm_allocator_call_write(Wasm_Builder *builder, Str name) {
    Ast_Node_Index definition = wasm_allocator_definition(builder, name);
    assert(definition != AST_NODE_INDEX_NONE);
    wasm_write_byte(&builder->writer, WASM_OPCODE_CALL);
    wasm_write_unsigned(&builder->writer, wasm_function_index(builder, definition));
}

/**
 * Writes the giving back of the elements of the dynamic array whose four values are at `place`
 * from the address in the local `base`, which are of the allocator in the local `allocator` and
 * have `stride` bytes each.
 */
static void wasm_allocator_release_write(Wasm_Builder *builder, Ast_Node_Index procedure,
                                         size_t base, size_t place, size_t allocator,
                                         size_t stride) {
    Wasm_Writer *writer = &builder->writer;
    size_t piece = builder->context_address + WASM_CONTEXT_PIECE_OFFSET_BYTES;

    wasm_write_i32_const(writer, (int64_t)piece);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, base);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD, place);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE, 0);
    wasm_write_i32_const(writer, (int64_t)piece);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, base);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_LOAD,
                                  place + 2 * WASM_ELEMENT_SIZE_BYTES);
    wasm_write_i32_const(writer, (int64_t)stride);
    wasm_write_byte(writer, WASM_OPCODE_I32_MUL);
    wasm_write_memory_instruction(writer, WASM_OPCODE_I32_STORE, WASM_ELEMENT_SIZE_BYTES);
    wasm_allocator_context_write(builder, procedure);
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, allocator);
    wasm_write_i32_const(writer, (int64_t)piece);
    wasm_allocator_call_write(builder, STR("mu.allocator_release"));
}

/**
 * Returns whether `call` is a call of the built-in procedure `destroy`.
 */
static bool wasm_call_is_destroy(Wasm_Builder const *builder, Ast_Node_Index call) {
    assert(call < builder->node_count);

    return builder->nodes[call].node_type == AST_NODE_TYPE_CALL &&
           wasm_call_is_built_in(builder, call) &&
           str_equals(builder->nodes[call].payload.call.name, STR("destroy"));
}

/**
 * Writes `make([]T, count)` of `call`, which `wasm_build_code_section_body_call` checked, and whose
 * count is on the stack as an `Int`: the elements are a block of the heap, which `allocate` makes
 * zero, and the value is the array slice of them, their address and the count. The count must be
 * from 0 to the most elements whose size fits in the 32-bit addresses of the memory, or the module
 * traps, as it does for an index that is out of bounds: it is compared as an unsigned number, so a
 * negative one is above the most.
 */
static void wasm_build_code_section_body_make(Wasm_Builder *builder, Ast_Node_Index procedure,
                                              Ast_Node_Index call) {
    assert(wasm_call_is_make(builder, call));

    Wasm_Type type = wasm_type_of_node(builder, builder->nodes[call].first_child);
    assert(type.kind == WASM_VALUE_TYPE_SLICE || type.kind == WASM_VALUE_TYPE_DYNAMIC);
    size_t stride = wasm_type_stride_bytes(builder, wasm_type_element(type));
    assert(stride > 0);
    size_t count = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_64);
    Wasm_Writer *writer = &builder->writer;

    // The address of the allocator, when there is one, is above the count, so it is put aside.
    Ast_Node_Index count_node = builder->nodes[builder->nodes[call].first_child].next_sibling;
    bool has_allocator = builder->nodes[count_node].next_sibling != AST_NODE_INDEX_NONE;
    size_t allocator = 0;
    if (has_allocator) {
        allocator = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_SET, allocator);
    }

    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, count);
    wasm_write_byte(writer, WASM_OPCODE_I64_CONST);
    wasm_write_signed(writer, (int64_t)(INT32_MAX / stride));
    wasm_write_byte(writer, WASM_OPCODE_I64_GT_U);
    wasm_structured_trap(builder);
    if (has_allocator) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, allocator);
        wasm_write_byte(writer, WASM_OPCODE_I32_EQZ);
        wasm_structured_trap(builder);
        wasm_allocator_context_write(builder, procedure);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, allocator);
    }
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
    wasm_write_byte(writer, WASM_OPCODE_I32_WRAP_I64);
    wasm_write_i32_const(writer, (int64_t)stride);
    wasm_write_byte(writer, WASM_OPCODE_I32_MUL);
    if (has_allocator) {
        wasm_write_byte(writer, WASM_OPCODE_I64_EXTEND_I32_U);
        wasm_allocator_call_write(builder, STR("mu.allocator_address"));
    } else {
        wasm_write_byte(writer, WASM_OPCODE_CALL);
        wasm_write_unsigned(writer,
                            wasm_heap_function_index(builder, WASM_HEAP_FUNCTION_ALLOCATE));
    }
    wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
    wasm_write_byte(writer, WASM_OPCODE_I32_WRAP_I64);
    if (type.kind == WASM_VALUE_TYPE_DYNAMIC) {
        // The room is the count, and the fourth value says where the elements are from.
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, count);
        wasm_write_byte(writer, WASM_OPCODE_I32_WRAP_I64);
        if (has_allocator) {
            wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, allocator);
        } else {
            wasm_write_i32_const(writer, 1);
        }
    }
}

/**
 * Returns whether the call `call` is a call of a built-in procedure: its name is one that the
 * language has, and the program has not defined it, which the analysis shows by binding it to
 * nothing.
 */
static bool wasm_call_is_built_in(Wasm_Builder const *builder, Ast_Node_Index call) {
    assert(call < builder->node_count);
    assert(builder->nodes[call].node_type == AST_NODE_TYPE_CALL);

    return builder->bindings[call].kind == SEMANTIC_BINDING_KIND_NONE &&
           semantic_is_built_in_procedure(builder->nodes[call].payload.call.name);
}

/**
 * Returns the number of bytes that the string literal `literal` takes in the data: its bytes and
 * one zero after them. The zero is there for `C_Str`, which ends where a zero is, so that
 * `str_to_c_str` of a literal needs no copy. A `Str` has its length and ignores the zero.
 */
static size_t wasm_string_size_bytes(Ast_Node const *literal) {
    assert(literal->node_type == AST_NODE_TYPE_STRING_LITERAL);

    return literal->payload.string_literal.text.length + 1;
}

/**
 * Returns the address in the data of the string literal `literal`, which is the size of the
 * string literals before it, see `wasm_string_size_bytes`, because the data has them in the order
 * of the nodes.
 */
static size_t wasm_string_address(Wasm_Builder const *builder, Ast_Node_Index literal) {
    assert(literal < builder->node_count);
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_STRING_LITERAL);

    return builder->table->entries[literal].number;
}

/**
 * Finds where the field of the field access `access` is. The accesses are followed down to what
 * they are made through, which is a name, an element of an array or what a pointer points to, and
 * then up again, from the struct that has the first field to the last field. A field that is
 * accessed through a pointer to a struct, written `p.age` or `p^.age`, is in memory: `is_through_
 * pointer` is set, `root` is the expression whose value is that pointer, and `slot_offset` counts
 * from the start of what it points to. It is the last pointer that the fields are accessed
 * through, because a field can be a pointer again, as in `node.next.value`. The chain is kept in
 * an array, so the walk does not call itself. An access through anything else, such as the result
 * of a call, is wrong: its fields would have to be picked out of the values on the stack.
 */
static Wasm_Field_Path wasm_field_path(Wasm_Builder const *builder, Ast_Node_Index access) {
    assert(access < builder->node_count);
    assert(builder->nodes[access].node_type == AST_NODE_TYPE_FIELD_ACCESS);

    Ast_Node_Index chain[WASM_STRUCT_DEPTH_MAX];
    size_t chain_count = 0;
    Ast_Node_Index current = access;
    while (builder->nodes[current].node_type == AST_NODE_TYPE_FIELD_ACCESS &&
           chain_count < WASM_STRUCT_DEPTH_MAX) {
        chain[chain_count] = current;
        chain_count += 1;
        current = builder->nodes[current].first_child;
    }

    Wasm_Field_Path path = {
        .subject = builder->nodes[access].payload.field_access.name,
        .type = wasm_type_make(WASM_VALUE_TYPE_NONE),
        .slot_offset = 0,
        .offset_bytes = 0,
        .root = current,
        .status = WASM_BUILD_STATUS_OK,
        .is_through_pointer = false,
    };
    if (builder->nodes[current].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
        path.status = WASM_BUILD_STATUS_EXPRESSION_TOO_DEEP;
        return path;
    }
    if (builder->nodes[current].node_type != AST_NODE_TYPE_IDENTIFIER &&
        builder->nodes[current].node_type != AST_NODE_TYPE_SUBSCRIPT &&
        builder->nodes[current].node_type != AST_NODE_TYPE_DEREFERENCE) {
        path.status = WASM_BUILD_STATUS_FIELD_BASE_INVALID;
        return path;
    }

    Wasm_Type current_type = wasm_expression_type(builder, current);
    Str before = builder->nodes[chain[chain_count - 1]].payload.field_access.name;
    if (builder->nodes[current].node_type == AST_NODE_TYPE_IDENTIFIER) {
        before = builder->nodes[current].payload.identifier.name;
    }

    // `p^.age` is a field of what the pointer `p` points to: the pointer is the root, and the
    // fields come after it.
    if (builder->nodes[current].node_type == AST_NODE_TYPE_DEREFERENCE) {
        Ast_Node_Index pointer = builder->nodes[current].first_child;
        Wasm_Type pointer_type = wasm_expression_type(builder, pointer);
        if (pointer_type.kind != WASM_VALUE_TYPE_POINTER) {
            path.status = WASM_BUILD_STATUS_POINTER_EXPECTED;
            path.subject = before;
            return path;
        }
        path.root = pointer;
        path.is_through_pointer = true;
        current_type = wasm_type_pointee(pointer_type);
    }

    for (size_t i = chain_count; i > 0; i -= 1) {
        Str name = builder->nodes[chain[i - 1]].payload.field_access.name;

        // A field of a pointer to a struct is a field of the struct, as if the pointer was
        // followed: `p.age` is `p^.age`. The value before this field, which is the base for the
        // first field and the field access before it for the others, is the pointer that is
        // followed, and the offset starts over at the start of what it points to. A pointer to a
        // pointer is not followed more than once, so `pp.age` is an error and `pp^.age` is not.
        if (current_type.kind == WASM_VALUE_TYPE_POINTER && current_type.depth == 1 &&
            current_type.pointee_kind == WASM_VALUE_TYPE_STRUCT) {
            if (i == chain_count) {
                path.root = current;
            } else {
                path.root = chain[i];
            }
            path.is_through_pointer = true;
            path.slot_offset = 0;
            path.offset_bytes = 0;
            current_type = wasm_type_pointee(current_type);
        }
        if (current_type.kind != WASM_VALUE_TYPE_STRUCT) {
            path.status = WASM_BUILD_STATUS_STRUCT_EXPECTED;
            path.subject = before;
            return path;
        }

        size_t slot_offset = 0;
        size_t offset_bytes = 0;
        Ast_Node_Index struct_node = current_type.definition;
        if (not wasm_struct_field_find(builder, struct_node, name, &slot_offset, &offset_bytes,
                                       &current_type)) {
            path.status = WASM_BUILD_STATUS_STRUCT_FIELD_UNKNOWN;
            path.subject = name;
            return path;
        }

        // A field in a case of a union match exists only when the object is in that case, which
        // the compiler must be able to tell from the program.
        Ast_Node_Index union_match = wasm_field_union_match(
            builder, wasm_struct_field_node_find(builder, struct_node, name));
        if (union_match != AST_NODE_INDEX_NONE &&
            not wasm_union_is_matched(builder, chain[i - 1], struct_node, union_match)) {
            path.status = WASM_BUILD_STATUS_UNION_FIELD_UNMATCHED;
            path.subject = name;
            path.type = wasm_type_make(WASM_VALUE_TYPE_NONE);
            return path;
        }
        path.slot_offset += slot_offset;
        path.offset_bytes += offset_bytes;
        before = name;
    }

    path.type = current_type;
    return path;
}

/**
 * Writes the instructions for the field access `access`, such as `p.name`, `a[1].age` or `q^.age`.
 * The field of a variable or a parameter is in locals that follow each other, so its slots are
 * pushed one by one, unless the address of the variable is taken, which puts it in the frame. The
 * field of what a pointer points to is in memory at the address that the pointer is, plus the
 * offset of the field. The field of an element of an array is in memory, at the address of the
 * element plus the offset of the field, so the array and the index are written, the address is
 * computed, and the slots of the field are loaded. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_field_access(Wasm_Builder *builder,
                                                      Ast_Node_Index definition,
                                                      Ast_Node_Index access) {
    assert(access < builder->node_count);
    assert(builder->nodes[access].node_type == AST_NODE_TYPE_FIELD_ACCESS);

    Ast_Node_Index procedure = wasm_procedure_of(builder, definition);
    Wasm_Field_Path path = wasm_field_path(builder, access);
    if (path.status != WASM_BUILD_STATUS_OK) {
        return wasm_fail(builder, path.status, path.subject);
    }

    // The field is of what a pointer points to, as in `p.age` and `p^.age`, which is in memory at
    // the address that the pointer is, plus the offset of the field.
    if (path.is_through_pointer) {
        if (not wasm_build_code_section_body_pointer(builder, definition, path.root, true)) {
            return false;
        }
        wasm_slots_load_from_stack(builder, procedure, path.type,
                                   path.offset_bytes);
        return true;
    }

    if (builder->nodes[path.root].node_type == AST_NODE_TYPE_IDENTIFIER) {
        Semantic_Binding binding = builder->bindings[path.root];
        size_t first = 0;
        if (binding.kind == SEMANTIC_BINDING_KIND_PARAMETER) {
            first = wasm_parameter_local_index(builder, procedure, binding.position);
        } else {
            assert(binding.kind == SEMANTIC_BINDING_KIND_VARIABLE);
            // A variable whose address is taken is in the frame, and its field is loaded from
            // there, at the offset of the variable plus the offset of the field.
            if (wasm_variable_is_in_memory(builder, binding.target)) {
                wasm_slots_load(builder, path.type,
                                wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_FRAME),
                                wasm_variable_frame_offset(builder, procedure, binding.target) +
                                    path.offset_bytes);
                return true;
            }
            first = wasm_variable_local_index(builder, procedure, binding.target);
        }
        first += path.slot_offset;

        size_t slot_count = wasm_type_slot_count(builder, path.type);
        for (size_t slot = 0; slot < slot_count; slot += 1) {
            wasm_write_local_instruction(&builder->writer, WASM_OPCODE_LOCAL_GET, first + slot);
        }
        return true;
    }

    // The field is of an element, which is in memory.
    assert(builder->nodes[path.root].node_type == AST_NODE_TYPE_SUBSCRIPT);
    Ast_Node_Index base = builder->nodes[path.root].first_child;
    Ast_Node_Index index = builder->nodes[path.root].last_child;
    if (not wasm_build_code_section_body_expression(builder, definition, base, false)) {
        return false;
    }
    Wasm_Type base_type = wasm_expression_type(builder, base);
    if (not wasm_type_is_sequence(base_type)) {
        return wasm_fail(builder, WASM_BUILD_STATUS_ARRAY_EXPECTED,
                         wasm_expression_subject(builder, definition, base));
    }
    wasm_array_decay(builder, base);

    if (not wasm_build_code_section_body_expression(builder, definition, index, false)) {
        return false;
    }
    if (wasm_expression_type(builder, index).kind != WASM_VALUE_TYPE_INT) {
        return wasm_fail(builder, WASM_BUILD_STATUS_INDEX_TYPE_INVALID,
                         wasm_expression_subject(builder, definition, index));
    }
    wasm_element_address_write(builder, procedure,
                               wasm_type_stride_bytes(builder, wasm_type_element(base_type)));
    wasm_slots_load_from_stack(builder, procedure, path.type,
                               path.offset_bytes);
    return true;
}

/**
 * Returns the name of the member of the enum `enum_node` that the struct literal `literal` gives
 * to the field that the union match `union_match` is matched against. It is the first member of the
 * enum when the literal leaves the field out, since that is the default value of an enum. Returns a
 * `Str` whose `bytes` is NULL when the field is given something other than a member written out.
 */
static Str wasm_union_literal_member(Wasm_Builder const *builder, Ast_Node_Index literal,
                                     Ast_Node_Index union_match, Ast_Node_Index enum_node) {
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_STRUCT_LITERAL);
    assert(builder->nodes[union_match].node_type == AST_NODE_TYPE_UNION_MATCH);

    Str matched_name = builder->nodes[union_match].payload.union_match.discriminant;
    Ast_Node_Index matched = builder->nodes[literal].first_child;
    // Every initializer is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < builder->node_count && matched != AST_NODE_INDEX_NONE; i += 1) {
        if (str_equals(builder->nodes[matched].payload.field_initializer.name, matched_name)) {
            return wasm_union_enum_member_name(builder, builder->nodes[matched].first_child,
                                               enum_node);
        }
        matched = builder->nodes[matched].next_sibling;
    }

    return builder->nodes[builder->nodes[enum_node].first_child].payload.enum_member.name;
}

/**
 * Writes the instructions for the struct literal `literal`, such as `Person { name = "Bob" }`: the
 * values of the fields of the struct, in the order of the struct, which is the order of the slots
 * of its type, whatever the order of the literal is. A literal with no fields, `Person {}`, gives
 * every field the default value of its type. Otherwise every field of the struct must be given a
 * value, except the fields of the cases of a union match that the literal does not choose.
 * `expected` is the struct that a literal without a name is the value
 * of, which is the type of the field it is given to, and is `AST_NODE_INDEX_NONE` for a literal
 * with a name. Every field must be one of the struct and be given a value once, and the value must
 * be of the type of the field. Returns false after it recorded an error.
 */
static bool wasm_build_code_section_body_struct_literal(Wasm_Builder *builder,
                                                        Ast_Node_Index definition,
                                                        Ast_Node_Index literal,
                                                        Ast_Node_Index expected) {
    assert(literal < builder->node_count);
    assert(builder->nodes[literal].node_type == AST_NODE_TYPE_STRUCT_LITERAL);

    Ast_Node_Index struct_node = expected;
    Str literal_name = builder->nodes[literal].payload.struct_literal.name;
    if (literal_name.bytes != NULL) {
        struct_node = wasm_struct_find(builder, literal_name);
        if (struct_node == AST_NODE_INDEX_NONE) {
            return wasm_fail(builder, WASM_BUILD_STATUS_TYPE_UNSUPPORTED, literal_name);
        }
    }
    // The parser only makes a literal without a name as the value of a field.
    assert(struct_node != AST_NODE_INDEX_NONE);

    // Every field that is given a value must be a field of the struct, and be given one once.
    Ast_Node_Index initializer = builder->nodes[literal].first_child;
    for (size_t i = 0; i < builder->node_count && initializer != AST_NODE_INDEX_NONE; i += 1) {
        Str name = builder->nodes[initializer].payload.field_initializer.name;
        size_t slot_offset = 0;
        Wasm_Type field_type = wasm_type_make(WASM_VALUE_TYPE_NONE);
        if (not wasm_struct_field_find(builder, struct_node, name, &slot_offset, NULL,
                                       &field_type)) {
            return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_UNKNOWN, name);
        }

        Ast_Node_Index later = builder->nodes[initializer].next_sibling;
        for (size_t j = 0; j < builder->node_count && later != AST_NODE_INDEX_NONE; j += 1) {
            if (str_equals(builder->nodes[later].payload.field_initializer.name, name)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_DUPLICATE,
                                 builder->nodes[later].payload.field_initializer.name);
            }
            later = builder->nodes[later].next_sibling;
        }
        initializer = builder->nodes[initializer].next_sibling;
    }

    // A field in a case of a union match can only be given a value when the field that the union
    // is matched against is given the member of the case, or is left out and so is the first member
    // of its enum, which is the default value of an enum. The member must be written out in the
    // literal, because the case is decided when the program is compiled.
    initializer = builder->nodes[literal].first_child;
    for (size_t i = 0; i < builder->node_count && initializer != AST_NODE_INDEX_NONE; i += 1) {
        Str name = builder->nodes[initializer].payload.field_initializer.name;
        Ast_Node_Index union_match = wasm_field_union_match(
            builder, wasm_struct_field_node_find(builder, struct_node, name));
        if (union_match != AST_NODE_INDEX_NONE) {
            Ast_Node_Index enum_node = wasm_union_enum(builder, struct_node, union_match);
            assert(enum_node != AST_NODE_INDEX_NONE);

            Str given_member = wasm_union_literal_member(builder, literal, union_match, enum_node);
            if (given_member.bytes == NULL) {
                return wasm_fail(builder, WASM_BUILD_STATUS_UNION_KIND_NOT_CONSTANT, name);
            }
            Str case_member =
                builder->nodes[builder->nodes[union_match].first_child].payload.union_case.member;
            if (not str_equals(given_member, case_member)) {
                return wasm_fail(builder, WASM_BUILD_STATUS_UNION_FIELD_KIND_MISMATCH, name);
            }
        }
        initializer = builder->nodes[initializer].next_sibling;
    }

    Ast_Node_Index field = builder->nodes[struct_node].first_child;
    for (size_t i = 0; i < builder->node_count && field != AST_NODE_INDEX_NONE; i += 1) {
        Str field_name = builder->nodes[field].payload.field.name;
        Wasm_Type field_type = wasm_type_of_node(builder, builder->nodes[field].first_child);

        Ast_Node_Index given = builder->nodes[literal].first_child;
        for (size_t j = 0; j < builder->node_count && given != AST_NODE_INDEX_NONE; j += 1) {
            if (str_equals(builder->nodes[given].payload.field_initializer.name, field_name)) {
                break;
            }
            given = builder->nodes[given].next_sibling;
        }

        if (given == AST_NODE_INDEX_NONE) {
            // `Person {}` gives every field its default value, but once a field is given a value
            // the others must be as well, so that none is forgotten. A field in a case of a union
            // match is only required when its case is the one that the literal chooses. When the
            // member is not written out the case is not known, and the field is not required.
            if (not ast_literal_is_empty(builder->nodes, literal)) {
                Ast_Node_Index union_match = wasm_field_union_match(builder, field);
                bool is_required = true;
                if (union_match != AST_NODE_INDEX_NONE) {
                    Ast_Node_Index enum_node = wasm_union_enum(builder, struct_node, union_match);
                    assert(enum_node != AST_NODE_INDEX_NONE);
                    Str given_member =
                        wasm_union_literal_member(builder, literal, union_match, enum_node);
                    Str case_member = builder->nodes[builder->nodes[union_match].first_child]
                                          .payload.union_case.member;
                    is_required = given_member.bytes != NULL &&
                                  str_equals(given_member, case_member);
                }
                if (is_required) {
                    // Every missing field is collected, and the error is after the loop.
                    if (builder->missing.count < AST_MISSING_FIELD_COUNT_MAX) {
                        builder->missing.fields[builder->missing.count] = field;
                        builder->missing.count += 1;
                    }
                    field = builder->nodes[field].next_sibling;
                    continue;
                }
            }
            wasm_default_write(builder, field_type);
            if (field_type.kind == WASM_VALUE_TYPE_DYNAMIC) {
                wasm_write_i32_const(&builder->writer, 0);
                wasm_write_i32_const(&builder->writer, 0);
            }
        } else {
            Ast_Node_Index value = builder->nodes[given].first_child;
            Str given_name = builder->nodes[given].payload.field_initializer.name;
            if (field_type.kind == WASM_VALUE_TYPE_DYNAMIC &&
                wasm_value_is_whole_dynamic(builder, value)) {
                // `make` and a call leave all four values of the array.
                if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
                    return false;
                }
                if (not wasm_type_equals(wasm_expression_type(builder, value), field_type)) {
                    return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_TYPE_MISMATCH,
                                     given_name);
                }
            } else if (field_type.kind == WASM_VALUE_TYPE_DYNAMIC) {
                // The other value of a dynamic array is the empty one: no elements and no room.
                if (builder->nodes[value].node_type != AST_NODE_TYPE_ARRAY_LITERAL ||
                    not wasm_type_equals(wasm_expression_type(builder, value), field_type)) {
                    return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_TYPE_MISMATCH,
                                     given_name);
                }
                wasm_default_write(builder, field_type);
                wasm_write_i32_const(&builder->writer, 0);
                wasm_write_i32_const(&builder->writer, 0);
            } else if (builder->nodes[value].node_type == AST_NODE_TYPE_STRUCT_LITERAL &&
                builder->nodes[value].payload.struct_literal.name.bytes == NULL) {
                if (field_type.kind != WASM_VALUE_TYPE_STRUCT ||
                    not wasm_build_code_section_body_struct_literal(builder, definition, value,
                                                                field_type.definition)) {
                    if (builder->status == WASM_BUILD_STATUS_OK) {
                        return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_TYPE_MISMATCH,
                                         given_name);
                    }
                    return false;
                }
            } else {
                if (not wasm_build_code_section_body_expression(builder, definition, value, false)) {
                    return false;
                }
                if (not wasm_value_is_accepted(builder, field_type, value)) {
                    return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_TYPE_MISMATCH,
                                     given_name);
                }
            }
        }

        field = builder->nodes[field].next_sibling;
    }

    if (builder->missing.count > 0) {
        builder->missing.struct_type = struct_node;
        Str subject = builder->nodes[literal].payload.struct_literal.name;
        if (subject.bytes == NULL) {
            // A literal without a name is pointed at by its first field.
            subject = builder->nodes[builder->nodes[literal].first_child]
                          .payload.field_initializer.name;
        }
        return wasm_fail(builder, WASM_BUILD_STATUS_STRUCT_FIELD_MISSING, subject);
    }
    return true;
}

/**
 * Returns the type of C that has the kind `kind`, one of `F64`, `F32`, `I32` and `U32`, see
 * `Wasm_Type.is_c`.
 */
static Wasm_Type wasm_type_make_c(Wasm_Value_Type kind) {
    Wasm_Type type = wasm_type_make(kind);
    type.is_c = true;
    return type;
}

/**
 * Returns the integer type of `bytes` bytes, 1 or 2, that is signed for `WASM_VALUE_TYPE_I32` as
 * `kind` and unsigned for `WASM_VALUE_TYPE_U32`: an `I8`, an `I16`, a `U8` or a `U16`. It works as
 * the type of 32 bits of its kind does, with a range of its own.
 */
static Wasm_Type wasm_type_make_narrow(Wasm_Value_Type kind, uint8_t bytes) {
    assert(kind == WASM_VALUE_TYPE_I32 || kind == WASM_VALUE_TYPE_U32);
    assert(bytes == 1 || bytes == 2);

    Wasm_Type type = wasm_type_make(kind);
    type.narrow_bytes = bytes;
    return type;
}

/**
 * Returns the integer type, as the analysis names it, of `type`, an integer of 32 bits or fewer. A
 * type of C is the type that it works like.
 */
static Constant_Type wasm_integer_constant_type(Wasm_Type type) {
    assert(type.kind == WASM_VALUE_TYPE_I32 || type.kind == WASM_VALUE_TYPE_U32);

    bool is_signed = type.kind == WASM_VALUE_TYPE_I32;
    if (type.narrow_bytes == 1) {
        return is_signed ? CONSTANT_TYPE_I8 : CONSTANT_TYPE_U8;
    }
    if (type.narrow_bytes == 2) {
        return is_signed ? CONSTANT_TYPE_I16 : CONSTANT_TYPE_U16;
    }
    return is_signed ? CONSTANT_TYPE_I32 : CONSTANT_TYPE_U32;
}

/**
 * Returns the type of this target of what a conversion of an `Int` gives, `I8`, `I16`, `I32`, `U8`
 * or `U16` as the analysis names it, see `constant_int_conversion_find`.
 */
static Wasm_Type wasm_converted_type(Constant_Type type) {
    switch (type) {
    case CONSTANT_TYPE_I8:
        return wasm_type_make_narrow(WASM_VALUE_TYPE_I32, 1);
    case CONSTANT_TYPE_I16:
        return wasm_type_make_narrow(WASM_VALUE_TYPE_I32, 2);
    case CONSTANT_TYPE_U8:
        return wasm_type_make_narrow(WASM_VALUE_TYPE_U32, 1);
    case CONSTANT_TYPE_U16:
        return wasm_type_make_narrow(WASM_VALUE_TYPE_U32, 2);
    default:
        break;
    }
    assert(type == CONSTANT_TYPE_I32);
    return wasm_type_make(WASM_VALUE_TYPE_I32);
}

/**
 * Writes what the result of arithmetic of two values of `type`, an integer of 8 or 16 bits, needs,
 * which was done on 32 bits: it is cut down to the bits of the type, and filled in again with the
 * sign or with zeros, so that it wraps around as they do. A division of the smallest signed number
 * by -1 is not a number of the type, and traps instead, as in the other types. Nothing is written
 * for any other type.
 */
static void wasm_wrap_write(Wasm_Builder *builder, Ast_Node_Index procedure, Wasm_Type type,
                            bool is_division) {
    if (type.narrow_bytes == 0 || type.kind == WASM_VALUE_TYPE_POINTER) {
        return;
    }
    Wasm_Writer *writer = &builder->writer;
    int64_t unused_bits = 32 - 8 * (int64_t)type.narrow_bytes;
    if (type.kind == WASM_VALUE_TYPE_U32) {
        wasm_write_i32_const(writer, (int64_t)(((uint32_t)1 << (8 * type.narrow_bytes)) - 1));
        wasm_write_byte(writer, WASM_OPCODE_I32_AND);
        return;
    }
    size_t result = 0;
    if (is_division) {
        result = wasm_scratch_local_index(builder, procedure, WASM_SCRATCH_TEMPORARY_32);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_TEE, result);
    }
    wasm_write_i32_const(writer, unused_bits);
    wasm_write_byte(writer, WASM_OPCODE_I32_SHL);
    wasm_write_i32_const(writer, unused_bits);
    wasm_write_byte(writer, WASM_OPCODE_I32_SHR_S);
    if (is_division) {
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, result);
        wasm_write_byte(writer, WASM_OPCODE_I32_NE);
        wasm_structured_trap(builder);
        wasm_write_local_instruction(writer, WASM_OPCODE_LOCAL_GET, result);
    }
}

/**
 * Returns the type of C, as the analysis names it, of `type`, a type of C that is not a pointer.
 */
static Constant_Type wasm_c_constant_type(Wasm_Type type) {
    assert(type.is_c);

    if (type.kind == WASM_VALUE_TYPE_BOOL) {
        return CONSTANT_TYPE_C_BOOL;
    }
    if (type.kind == WASM_VALUE_TYPE_F64) {
        return CONSTANT_TYPE_C_DOUBLE;
    }
    if (type.kind == WASM_VALUE_TYPE_F32) {
        return CONSTANT_TYPE_C_FLOAT;
    }
    if (type.kind == WASM_VALUE_TYPE_I32) {
        return CONSTANT_TYPE_C_INT;
    }
    assert(type.kind == WASM_VALUE_TYPE_U32);
    return CONSTANT_TYPE_C_UINT;
}

/**
 * Returns how a message names the type of C of the kind `kind`, with `shape` 0 for the type itself,
 * and 1, 2 and 3 for an array, a dynamic array and an array slice of it.
 */
static Str wasm_c_type_text(Wasm_Value_Type kind, int shape) {
    switch (kind) {
    case WASM_VALUE_TYPE_BOOL:
        if (shape == 0) {
            return STR("C_Bool");
        }
        if (shape == 1) {
            return STR("an array of C_Bool");
        }
        if (shape == 2) {
            return STR("a dynamic array of C_Bool");
        }
        return STR("an array slice of C_Bool");
    case WASM_VALUE_TYPE_F64:
        if (shape == 0) {
            return STR("C_Double");
        }
        if (shape == 1) {
            return STR("an array of C_Double");
        }
        if (shape == 2) {
            return STR("a dynamic array of C_Double");
        }
        return STR("an array slice of C_Double");
    case WASM_VALUE_TYPE_F32:
        if (shape == 0) {
            return STR("C_Float");
        }
        if (shape == 1) {
            return STR("an array of C_Float");
        }
        if (shape == 2) {
            return STR("a dynamic array of C_Float");
        }
        return STR("an array slice of C_Float");
    case WASM_VALUE_TYPE_I32:
        if (shape == 0) {
            return STR("C_Int");
        }
        if (shape == 1) {
            return STR("an array of C_Int");
        }
        if (shape == 2) {
            return STR("a dynamic array of C_Int");
        }
        return STR("an array slice of C_Int");
    case WASM_VALUE_TYPE_U32:
        if (shape == 0) {
            return STR("C_UInt");
        }
        if (shape == 1) {
            return STR("an array of C_UInt");
        }
        if (shape == 2) {
            return STR("a dynamic array of C_UInt");
        }
        return STR("an array slice of C_UInt");
    default:
        break;
    }
    assert(false);
    return STR_EMPTY;
}

/**
 * Returns how a message names `type`: a type that has a name in the program is called by it, and
 * the others by what they are. The text is a literal or a view of the source, so it lives on.
 */
static Str wasm_type_text(Wasm_Builder const *builder, Wasm_Type type) {
    if (type.is_c && type.kind != WASM_VALUE_TYPE_POINTER) {
        return wasm_c_type_text(type.kind, 0);
    }
    if (type.narrow_bytes != 0 && type.kind != WASM_VALUE_TYPE_POINTER) {
        switch (wasm_integer_constant_type(type)) {
        case CONSTANT_TYPE_I8:
            return STR("I8");
        case CONSTANT_TYPE_I16:
            return STR("I16");
        case CONSTANT_TYPE_U8:
            return STR("U8");
        default:
            return STR("U16");
        }
    }
    switch (type.kind) {
    case WASM_VALUE_TYPE_ARRAY:
        return STR("an array");
    case WASM_VALUE_TYPE_BOOL:
        return STR("Bool");
    case WASM_VALUE_TYPE_BYTE:
        return STR("Byte");
    case WASM_VALUE_TYPE_C_STR:
        return STR("C_Str");
    case WASM_VALUE_TYPE_DYNAMIC:
        return STR("a dynamic array");
    case WASM_VALUE_TYPE_ENUM:
    case WASM_VALUE_TYPE_STRUCT:
        // The definition of the type is the node of the struct or the enum, whose name is that of
        // the constant that it is the value of.
        for (size_t i = 0; i < builder->node_count && type.definition != AST_NODE_INDEX_NONE;
             i += 1) {
            if (builder->nodes[i].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
                builder->nodes[i].first_child == type.definition) {
                return ast_definition_name(&builder->nodes[i]);
            }
        }
        return STR("a struct or an enum");
    case WASM_VALUE_TYPE_ENUM_LITERAL:
        return STR("an enum member");
    case WASM_VALUE_TYPE_F32:
        return STR("F32");
    case WASM_VALUE_TYPE_F64:
        return STR("F64");
    case WASM_VALUE_TYPE_I32:
        return STR("I32");
    case WASM_VALUE_TYPE_I64:
        return STR("I64");
    case WASM_VALUE_TYPE_INT:
        return STR("Int");
    case WASM_VALUE_TYPE_NIL:
        return STR("nil");
    case WASM_VALUE_TYPE_NONE:
        return STR("no value");
    case WASM_VALUE_TYPE_POINTER:
        return STR("a pointer");
    case WASM_VALUE_TYPE_PROCEDURE:
        return STR("a pointer to a procedure");
    case WASM_VALUE_TYPE_RUNE:
        return STR("Rune");
    case WASM_VALUE_TYPE_SLICE:
        return STR("an array slice");
    case WASM_VALUE_TYPE_STR:
        return STR("Str");
    case WASM_VALUE_TYPE_U32:
        return STR("U32");
    case WASM_VALUE_TYPE_U64:
        return STR("U64");
    }
    assert(false);
    return STR_EMPTY;
}

/**
 * Records the first error and returns false, so that a caller can report failure in one line.
 */
static bool wasm_fail(Wasm_Builder *builder, Wasm_Build_Status status, Str subject) {
    // Only the first error is kept, and callers return right after it.
    assert(builder->status == WASM_BUILD_STATUS_OK);
    assert(status != WASM_BUILD_STATUS_OK);

    builder->status = status;
    builder->subject = subject;
    return false;
}

/**
 * Writes `count` bytes, or sets the overflow flag when they do not fit.
 */
static void wasm_write_bytes(Wasm_Writer *writer, byte const *bytes, size_t count) {
    assert(writer->length <= writer->capacity);
    assert(bytes != NULL || count == 0);

    if (writer->is_overflowed) {
        return;
    }
    if (count > writer->capacity - writer->length) {
        writer->is_overflowed = true;
        return;
    }

    if (count > 0) {
        memcpy(writer->bytes + writer->length, bytes, count);
    }
    writer->length += count;
}

static void wasm_write_byte(Wasm_Writer *writer, byte content) {
    assert(writer->bytes != NULL);
    assert(writer->length <= writer->capacity);

    wasm_write_bytes(writer, &content, 1);
}

static void wasm_write_unsigned(Wasm_Writer *writer, uint64_t number) {
    assert(writer->bytes != NULL);

    byte encoded[WASM_LEB128_64_BYTES_MAX] = {0};
    size_t size_bytes = wasm_leb128_unsigned_encode(number, encoded);
    assert(size_bytes <= WASM_LEB128_64_BYTES_MAX);

    wasm_write_bytes(writer, encoded, size_bytes);
}

static void wasm_write_signed(Wasm_Writer *writer, int64_t number) {
    assert(writer->bytes != NULL);

    byte encoded[WASM_LEB128_64_BYTES_MAX] = {0};
    size_t size_bytes = wasm_leb128_signed_encode(number, encoded);
    assert(size_bytes <= WASM_LEB128_64_BYTES_MAX);

    wasm_write_bytes(writer, encoded, size_bytes);
}

/**
 * Writes a name: its size in bytes, then the bytes. Mialu identifiers are ASCII, which is valid
 * UTF-8 as WebAssembly requires.
 */
static void wasm_write_text(Wasm_Writer *writer, Str text) {
    assert(text.bytes != NULL);

    wasm_write_unsigned(writer, text.length);
    wasm_write_bytes(writer, (byte const *)text.bytes, text.length);
}

/**
 * Starts a part of the module that is preceded by its own size, which is not known until the
 * part is written. Room for the largest size is reserved, and `wasm_block_end` closes the gap,
 * so that the size takes as few bytes as it can, as the format wants. Returns where the block
 * starts, to pass to `wasm_block_end`. Blocks may nest.
 */
static size_t wasm_block_begin(Wasm_Writer *writer) {
    assert(writer->length <= writer->capacity);

    size_t block_start = writer->length;
    if (not writer->is_overflowed) {
        if (writer->capacity - writer->length < WASM_LEB128_32_BYTES_MAX) {
            writer->is_overflowed = true;
        } else {
            writer->length += WASM_LEB128_32_BYTES_MAX;
        }
    }

    return block_start;
}

static void wasm_block_end(Wasm_Writer *writer, size_t block_start) {
    assert(writer->bytes != NULL);
    assert(block_start <= writer->length);

    if (writer->is_overflowed) {
        return;
    }
    assert(writer->length >= block_start + WASM_LEB128_32_BYTES_MAX);

    size_t content_start = block_start + WASM_LEB128_32_BYTES_MAX;
    size_t content_size_bytes = writer->length - content_start;
    assert(content_size_bytes <= UINT32_MAX);

    byte encoded[WASM_LEB128_64_BYTES_MAX] = {0};
    size_t size_field_bytes = wasm_leb128_unsigned_encode(content_size_bytes, encoded);
    assert(size_field_bytes <= WASM_LEB128_32_BYTES_MAX);

    // Moves the content down over the unused part of the reserved room.
    memmove(writer->bytes + block_start + size_field_bytes, writer->bytes + content_start,
            content_size_bytes);
    memcpy(writer->bytes + block_start, encoded, size_field_bytes);
    writer->length = block_start + size_field_bytes + content_size_bytes;
}

/**
 * A section is the id of its kind followed by a block, which `wasm_block_end` closes.
 */
static size_t wasm_section_begin(Wasm_Writer *writer, byte section_id) {
    wasm_write_byte(writer, section_id);
    return wasm_block_begin(writer);
}

/**
 * Encodes `number` in unsigned LEB128, 7 bits per byte with the high bit set on all but the
 * last, least significant bits first. Returns the number of bytes written to `encoded`, which has
 * room for the longest encoding.
 */
static size_t wasm_leb128_unsigned_encode(uint64_t number, byte *encoded) {
    assert(encoded != NULL);

    size_t size_bytes = 0;
    uint64_t rest = number;
    // 64 bits need at most 10 groups of 7 bits.
    for (size_t i = 0; i < WASM_LEB128_64_BYTES_MAX; i += 1) {
        byte group = (byte)(rest & 0x7F);
        rest >>= 7;
        if (rest != 0) {
            group = (byte)(group | 0x80);
        }
        encoded[size_bytes] = group;
        size_bytes += 1;
        if (rest == 0) {
            break;
        }
    }

    assert(size_bytes >= 1);
    assert(rest == 0);
    return size_bytes;
}

/**
 * Encodes `number` in signed LEB128: like the unsigned form, but it stops when the remaining
 * bits are all copies of the sign bit of the last group. Shifts an unsigned copy and fills in the
 * sign by hand, because right shifts of negative signed numbers are implementation-defined in C.
 */
static size_t wasm_leb128_signed_encode(int64_t number, byte *encoded) {
    assert(encoded != NULL);

    bool is_negative = number < 0;
    uint64_t rest = (uint64_t)number;
    uint64_t const sign_fill = ~(UINT64_MAX >> 7);

    size_t size_bytes = 0;
    bool is_done = false;
    for (size_t i = 0; i < WASM_LEB128_64_BYTES_MAX && not is_done; i += 1) {
        byte group = (byte)(rest & 0x7F);
        rest >>= 7;
        if (is_negative) {
            rest |= sign_fill;
        }

        bool is_sign_bit_set = (group & 0x40) != 0;
        is_done = (rest == 0 && not is_sign_bit_set) ||
                  (rest == UINT64_MAX && is_sign_bit_set);
        if (not is_done) {
            group = (byte)(group | 0x80);
        }
        encoded[size_bytes] = group;
        size_bytes += 1;
    }

    assert(is_done);
    return size_bytes;
}
