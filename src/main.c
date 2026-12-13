#include <assert.h>
#include <inttypes.h>
#include <iso646.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mialu/array_slice.h>
#include <mialu/ast.h>
#include <mialu/build-target-wasm.h>
#include <mialu/build-target-x64.h>
#include <mialu/common_types.h>
#include <mialu/constant.h>
#include <mialu/limits.h>
#include <mialu/name_table.h>
#include <mialu/node-table.h>
#include <mialu/package.h>
#include <mialu/parser.h>
#include <mialu/process.h>
#include <mialu/report.h>
#include <mialu/semantic.h>
#include <mialu/str.h>
#include <mialu/tokenizer.h>
#include <mialu/wasm-text.h>
#include <mialu/x64-text.h>

// The version of the compiler is given by the build, from the file VERSION, see CMakeLists.txt.
#ifndef MIALU_VERSION_STRING
#error "MIALU_VERSION_STRING is not defined: build with CMake, which reads it from the file VERSION."
#endif

enum {
    /**
     * Bounds the text of a string that `dump-types` prints as the value of a constant, in bytes.
     * The rest is left out, so that an editor is not given the whole of a long string for each use
     * of the constant.
     */
    MAIN_VALUE_BYTES_MAX = 400,
    /**
     * Bounds the text of the documentation comment that `dump-types` prints for a name, in bytes.
     * The rest is left out, like that of a value.
     */
    MAIN_DOC_BYTES_MAX = 4000,
    /**
     * Bounds the absolute paths of the source files that a debug build writes into the program,
     * together. It is enough for each of the files to have a long path.
     */
    SOURCE_PATH_SIZE_BYTES_MAX = 1024 * 1024,
};

// Alphabetical, because nothing depends on the order. `COMMAND_MODE_INVALID` is the result of a
// command line that is not understood.
typedef enum {
    COMMAND_MODE_BUILD,
    COMMAND_MODE_DUMP_ASM,
    COMMAND_MODE_DUMP_AST,
    COMMAND_MODE_DUMP_OUTLINE,
    COMMAND_MODE_DUMP_STRUCT_SIZES,
    COMMAND_MODE_DUMP_TYPES,
    COMMAND_MODE_INVALID,
    COMMAND_MODE_RUN,
} Command_Mode;

// Alphabetical, because nothing depends on the order. `COMMAND_TARGET_NONE` is for the mode that
// does not make a program, which is `dump-ast`.
typedef enum {
    COMMAND_TARGET_NONE,
    COMMAND_TARGET_WASM,
    COMMAND_TARGET_WAT,
    COMMAND_TARGET_X64_WIN32,
} Command_Target;

/**
 * What the command line asks for. `output_path` is NULL unless the mode is build, and `target` is
 * `COMMAND_TARGET_NONE` only when the mode is dump-ast. The mode dump-asm has the target that it
 * shows the assembly of. The target of run is the one that runs on
 * this machine. The paths are the C strings of `argv`, because they are only handed to `fopen`.
 * `is_debug` is set for a build that has debug information, which only the target `x64-win32` has.
 * The mode run has the arguments that are given to the program, which come after the source file:
 * `argument_count` C strings from `arguments`, which are the ones of `argv`. `reporter` is how the
 * errors of the command are reported, and goes where the command goes, so that every function that
 * finds an error can report it. `written_nodes` is the tree before the specialization, which
 * an error shows polymorphic definitions from.
 */
typedef struct {
    Reporter reporter;
    Array_Slice written_nodes;
    char const *const *arguments;
    size_t argument_count;
    // The file that is read, and the path that it stands for, which is where the other files of its
    // package are, and what errors and the debug information name. They are the same unless
    // `--source-path` gives another one.
    char const *source_path;
    char const *effective_path;
    // The folder that the imports of packages are relative to, or NULL for the folder of the file.
    char const *root;
    char const *output_path;
    Command_Mode mode;
    Command_Target target;
    bool is_debug;
} Command;

/**
 * The memory that every mode works in. It is allocated once at startup and freed in `main`, so
 * that it is freed in one place on every path.
 */
typedef struct {
    Array_Slice source;
    Array_Slice tokens;
    // The text of the strings that have escape sequences, which the tokens view.
    Array_Slice string_text;
    // The tokens without the comments, which is what the parser takes.
    Array_Slice code_tokens;
    Array_Slice nodes;
    Array_Slice bindings;
    Array_Slice constants;
    // The text of the strings that `++` makes, which the syntax tree views.
    Array_Slice text;
    // The table of the names of the definitions that the analysis makes.
    Array_Slice names;
    Array_Slice output;
    Array_Slice output_text;
    // The places of the code of the x64 target that a jump goes to, one byte for each byte of the
    // program, which the assembly gives labels.
    Array_Slice labels;
    // What the x64 target works out about each node: the types and the places of the variables.
    Array_Slice layouts;
    // The procedures of the program that the x64 target builds, which name its assembly.
    Array_Slice symbols;
    // What the x64 target knows about each constant of the program while it builds it.
    Array_Slice x64_constants;
    // What a target works out about each node of the tree that it builds, see `Node_Table`.
    Array_Slice node_entries;
    // The places of the code that the debug information of the x64 target is about, and the
    // absolute path of the source file that it names.
    Array_Slice debug_rows;
    Array_Slice source_path;
    // What the specialization of polymorphic definitions works in, see `specialize`, and the texts
    // that it writes, which the tree that it makes views.
    Specialize_Buffers specialize;
    Array_Slice specialize_text;
    Array_Slice specialize_entries;
} Buffers;

// The two trees that `dump-types` looks structs up in, the program as it is written and the one
// that the targets build, each with the table of its definitions, while it prints, see
// `main_struct_of_name`.
static struct {
    Ast_Node const *nodes;
    Name_Table definitions;
} main_trees[2];

static Array_Slice  main_buffer_make                       (size_t length,
                                                            size_t element_size_bytes);
static bool         main_buffer_is_missing                 (Array_Slice buffer);
static Command      main_command_parse                     (Array_Slice args);
static Command      main_command_parse_with_options        (Array_Slice args);
static Command_Target main_command_target_parse            (char const *name);
static char const  *main_constant_type_text                (Constant_Type type, bool is_constant);
static bool         main_definition_type_write             (Ast_Node const *nodes,
                                                            Semantic_Binding const *bindings,
                                                            Constant_Value const *constants,
                                                            size_t node_count,
                                                            Ast_Node_Index target,
                                                            size_t depth, char *text,
                                                            size_t text_size_bytes);
static bool         main_array_literal_type_write          (Ast_Node const *nodes,
                                                            Ast_Node_Index literal, char *text,
                                                            size_t text_size_bytes);
static bool         main_expression_type_write             (Ast_Node const *nodes,
                                                            Semantic_Binding const *bindings,
                                                            Constant_Value const *constants,
                                                            size_t node_count,
                                                            Ast_Node_Index expression,
                                                            size_t depth, char *text,
                                                            size_t text_size_bytes);
static Ast_Node_Index main_struct_field                (Ast_Node const *nodes,
                                                            Ast_Node_Index struct_definition,
                                                            Str name);
static void         main_struct_literal_rows_print         (Str source, Ast_Node const *nodes,
                                                            Ast_Node_Index literal);
static Ast_Node_Index main_struct_of_name              (Ast_Node const *nodes, Str name);
static bool        main_constant_value_write              (Ast_Node const *nodes,
                                                            Semantic_Binding const *bindings,
                                                            Constant_Value const *constants,
                                                            size_t node_count,
                                                            Ast_Node_Index target, char *text,
                                                            size_t text_size_bytes);
static void         main_rune_arguments_print              (Str source, Ast_Node const *nodes,
                                                            Semantic_Binding const *bindings,
                                                            Constant_Value const *constants,
                                                            size_t node_count,
                                                            Ast_Node_Index call,
                                                            Ast_Node const *callee_nodes,
                                                            Semantic_Binding const *callee_bindings,
                                                            size_t callee_node_count,
                                                            Ast_Node_Index callee_call);
static void         main_map_types_write                   (char const *type, char *text,
                                                            size_t text_size_bytes);
static void         main_type_row_print                    (Str source, Str name,
                                                            char const *text, char const *note,
                                                            Str value, char const *plain_value,
                                                            Str doc, char const *polymorphic);
static Str          main_doc_comment_write                 (Str source, size_t offset, char *text,
                                                            size_t text_size_bytes);
static Str          main_concatenated_value                (Ast_Node const *nodes,
                                                            Constant_Value const *constants,
                                                            size_t node_count,
                                                            Ast_Node_Index target);
static void         main_iterator_note_write               (Ast_Node const *nodes,
                                                            Semantic_Binding const *bindings,
                                                            Constant_Value const *constants,
                                                            size_t node_count,
                                                            Ast_Node_Index statement, char *note,
                                                            size_t note_size_bytes);
static bool         main_constant_type_is_untyped          (Constant_Type type);
static Ast_Node_Index main_enum_of_access              (Ast_Node const *nodes,
                                                            Semantic_Binding const *bindings,
                                                            Ast_Node_Index access);
static Ast_Node_Index main_enum_of_member              (Ast_Node const *nodes,
                                                            Ast_Node_Index member);
static Ast_Node_Index main_enum_of_member_name         (Ast_Node const *nodes, size_t node_count,
                                                            Str name);
static bool         main_node_type_is_arithmetic          (Ast_Node_Type node_type);
static bool         main_node_type_is_type                 (Ast_Node_Type node_type);
static bool         main_procedure_text_write              (Ast_Node const *nodes,
                                                            Ast_Node_Index procedure, char *text,
                                                            size_t text_size_bytes);
static bool         main_built_in_result_write             (Str name, size_t result_index,
                                                            char *text, size_t text_size_bytes);
static bool         main_result_type_write                 (Ast_Node const *nodes,
                                                            Semantic_Binding const *bindings,
                                                            Ast_Node_Index definition, char *text,
                                                            size_t text_size_bytes);
static bool         main_text_write                        (char *text, size_t text_size_bytes,
                                                            Str part);
static bool         main_type_text_is_string               (char const *type);
static bool         main_type_text_write                   (Ast_Node const *nodes,
                                                            Ast_Node_Index type_node, char *text,
                                                            size_t text_size_bytes);
static int32_t      main_run_command_front                 (Command command,
                                                            Buffers const *buffers,
                                                            Packages *packages);
static int32_t      main_run_command                       (Command command,
                                                            Buffers const *buffers);
static int32_t      main_run_command_build                 (Command command, Buffers const *buffers,
                                                            Str source, Parse_Result parse_result,
                                                            Semantic_Result semantic_result);
static int32_t      main_run_command_build_x64             (Command command, Buffers const *buffers,
                                                            Str source, Parse_Result parse_result,
                                                            Semantic_Result semantic_result);
static void         main_run_command_print_outline         (Str source, Parse_Result parse_result);
static void         main_run_command_print_struct_sizes    (Str source, Parse_Result parse_result,
                                                            Name_Table definitions,
                                                            size_t first_node);
static void         main_run_command_print_tokens          (Array_Slice tokens);
static void         main_run_command_print_types           (Str source, Parse_Result parse_result,
                                                            Semantic_Result semantic_result,
                                                            size_t first_node,
                                                            Parse_Result specialized,
                                                            Semantic_Result specialized_semantic,
                                                            Array_Slice origins,
                                                            Array_Slice copies);
static Str          main_run_command_read_file             (char const *path, Array_Slice buffer);
static bool         main_run_command_write_file            (char const *path, Array_Slice bytes);

/**
 * Has four modes. `run` reads a source file, tokenizes, parses and analyzes it, builds the program
 * for this machine and runs it. `dump-ast` does the same up to the analysis, and prints the tokens
 * and the syntax tree. `dump-asm` builds the program for a target and prints its assembly. `build`
 * builds silently and writes the program for a target.
 * Everything that allocates is in `main` on purpose, so that the buffers are freed in one place on
 * every path.
 */
int main(int argc, char *argv[]) {
    // The cast is needed because `argc` is an `int`, which `main` must declare. It is never
    // negative.
    Array_Slice args = array_slice_make(argv, (size_t)argc);
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("mialuc %s\n", MIALU_VERSION_STRING);
        return 0;
    }
    Command command = main_command_parse_with_options(args);
    command.reporter.is_color = process_standard_error_has_color();
    if (command.mode == COMMAND_MODE_INVALID) {
        fprintf(stderr,
                "Usage: %s run <source file> [arguments of the program]\n"
                "       %s dump-ast <source file>\n"
                "       %s dump-asm --target x64-win32 <source file>\n"
                "       %s dump-outline <source file>\n"
                "       %s dump-struct-sizes <source file>\n"
                "       %s dump-types <source file>\n"
                "       %s build --target wasm -o <output file> <source file>\n"
                "       %s build --target wat -o <output file> <source file>\n"
                "       %s build --target x64-win32 [--debug] -o <output file> <source file>\n"
                "       %s --version\n"
                "Options, right after the command:\n"
                "       --root <folder>         the folder that the imports of packages are "
                "relative to\n"
                "       --source-path <path>    read the source file, but take it to be at this "
                "path\n",
                argv[0], argv[0], argv[0], argv[0], argv[0], argv[0], argv[0], argv[0],
                argv[0], argv[0]);
        return 2;
    }

    // The buffers that only some commands use are large, so they are as long as nothing for the
    // others: the text of a module or of assembly, the labels of the assembly, and the rows of
    // the debug information.
    size_t output_text_size_bytes = 0;
    if (command.mode == COMMAND_MODE_DUMP_ASM || command.target == COMMAND_TARGET_WAT) {
        output_text_size_bytes = OUTPUT_TEXT_SIZE_BYTES_MAX;
    }
    // The code is part of the program, so it is never larger than the program.
    size_t labels_size_bytes = 0;
    if (command.mode == COMMAND_MODE_DUMP_ASM) {
        labels_size_bytes = OUTPUT_SIZE_BYTES_MAX;
    }
    // Only a command that builds for a target works out anything about the nodes.
    size_t node_entry_count = 0;
    if (command.target != COMMAND_TARGET_NONE) {
        node_entry_count = NODE_COUNT_MAX;
    }
    // The most rows that the build notes for each node.
    size_t debug_row_count = 0;
    if (command.is_debug) {
        debug_row_count = (size_t)X64_DEBUG_ROWS_PER_NODE * NODE_COUNT_MAX;
    }

    // Allocated once, here, because the buffers are too large for the default Windows stack.
    Buffers buffers = {
        .source = array_slice_make(malloc(SOURCE_SIZE_BYTES_MAX * sizeof(byte)),
                                   SOURCE_SIZE_BYTES_MAX),
        .tokens = array_slice_make(malloc(TOKEN_COUNT_MAX * sizeof(Token)), TOKEN_COUNT_MAX),
        // An escape sequence is never longer than the text that it stands for is written.
        .string_text = array_slice_make(malloc(SOURCE_SIZE_BYTES_MAX * sizeof(char)),
                                        SOURCE_SIZE_BYTES_MAX),
        .code_tokens = array_slice_make(malloc(TOKEN_COUNT_MAX * sizeof(Token)), TOKEN_COUNT_MAX),
        // The nodes of the program and of the files that it imports.
        .nodes = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Ast_Node)), NODE_COUNT_MAX),
        // The analysis has one binding for each node.
        .bindings = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Semantic_Binding)),
                                     NODE_COUNT_MAX),
        // And one value that is known when the program is compiled for each node.
        .constants = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Constant_Value)),
                                      NODE_COUNT_MAX),
        .text = array_slice_make(malloc(CONSTANT_TEXT_SIZE_BYTES_MAX * sizeof(char)),
                                 CONSTANT_TEXT_SIZE_BYTES_MAX),
        // A table of names has a power of two of places, at least two for each definition, and a
        // definition takes at least two nodes, so as many places as nodes are enough.
        .names = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Name_Table_Entry)),
                                  NODE_COUNT_MAX),
        .output = array_slice_make(malloc(OUTPUT_SIZE_BYTES_MAX * sizeof(byte)),
                                   OUTPUT_SIZE_BYTES_MAX),
        .output_text = main_buffer_make(output_text_size_bytes, sizeof(byte)),
        .labels = main_buffer_make(labels_size_bytes, sizeof(byte)),
        // And one layout of the x64 target for each node.
        .layouts = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(X64_Node_Layout)),
                                    NODE_COUNT_MAX),
        .symbols = array_slice_make(malloc(X64_CONSTANT_COUNT_MAX * sizeof(X64_Symbol)),
                                    X64_CONSTANT_COUNT_MAX),
        .x64_constants = array_slice_make(malloc(X64_CONSTANT_COUNT_MAX * sizeof(X64_Constant)),
                                          X64_CONSTANT_COUNT_MAX),
        .debug_rows = main_buffer_make(debug_row_count, sizeof(X64_Debug_Row)),
        .node_entries = main_buffer_make(node_entry_count, sizeof(Node_Entry)),
        .source_path = array_slice_make(malloc(SOURCE_PATH_SIZE_BYTES_MAX * sizeof(char)),
                                        SOURCE_PATH_SIZE_BYTES_MAX),
        // The trees of the specialization have as many nodes as the one that is parsed, and the
        // copying of a tree needs one more of the places of its nodes, for the end of the tree.
        .specialize =
            {
                .nodes = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Ast_Node)),
                                          NODE_COUNT_MAX),
                .spare_nodes = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Ast_Node)),
                                                NODE_COUNT_MAX),
                .origins = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Ast_Node_Index)),
                                            NODE_COUNT_MAX),
                .spare_origins = array_slice_make(
                    malloc(NODE_COUNT_MAX * sizeof(Ast_Node_Index)), NODE_COUNT_MAX),
                .bindings = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Semantic_Binding)),
                                             NODE_COUNT_MAX),
                .constants = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Constant_Value)),
                                              NODE_COUNT_MAX),
                .text = array_slice_make(malloc(CONSTANT_TEXT_SIZE_BYTES_MAX * sizeof(char)),
                                         CONSTANT_TEXT_SIZE_BYTES_MAX),
                .positions = array_slice_make(
                    malloc((NODE_COUNT_MAX + 1) * sizeof(Ast_Node_Index)), NODE_COUNT_MAX + 1),
                .ends = array_slice_make(malloc((NODE_COUNT_MAX + 1) * sizeof(Ast_Node_Index)),
                                         NODE_COUNT_MAX + 1),
                .marks = array_slice_make(malloc((NODE_COUNT_MAX + 1) * sizeof(uint32_t)),
                                          NODE_COUNT_MAX + 1),
                .rewrites = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Str)),
                                             NODE_COUNT_MAX),
                .requests = array_slice_make(
                    malloc(SPECIALIZE_REQUEST_MAX * sizeof(Specialize_Request)),
                    SPECIALIZE_REQUEST_MAX),
                .names = array_slice_make(malloc(NODE_COUNT_MAX * sizeof(Name_Table_Entry)),
                                          NODE_COUNT_MAX),
            },
        .specialize_text = array_slice_make(malloc(SPECIALIZE_TEXT_SIZE_BYTES_MAX * sizeof(char)),
                                            SPECIALIZE_TEXT_SIZE_BYTES_MAX),
        .specialize_entries = array_slice_make(
            malloc(SPECIALIZE_TEXT_COUNT_MAX * sizeof(Specialize_Text)), SPECIALIZE_TEXT_COUNT_MAX),
    };

    int32_t exit_code = 1;
    bool is_specialize_allocated =
        buffers.specialize.nodes.elements != NULL &&
        buffers.specialize.spare_nodes.elements != NULL &&
        buffers.specialize.origins.elements != NULL &&
        buffers.specialize.spare_origins.elements != NULL &&
        buffers.specialize.bindings.elements != NULL &&
        buffers.specialize.constants.elements != NULL &&
        buffers.specialize.text.elements != NULL && buffers.specialize.positions.elements != NULL &&
        buffers.specialize.ends.elements != NULL && buffers.specialize.marks.elements != NULL &&
        buffers.specialize.rewrites.elements != NULL &&
        buffers.specialize.requests.elements != NULL &&
        buffers.specialize.names.elements != NULL &&
        buffers.specialize_text.elements != NULL && buffers.specialize_entries.elements != NULL;
    if (not is_specialize_allocated || buffers.source.elements == NULL ||
        buffers.tokens.elements == NULL ||
        buffers.string_text.elements == NULL || buffers.code_tokens.elements == NULL || buffers.nodes.elements == NULL ||
        buffers.bindings.elements == NULL || buffers.constants.elements == NULL ||
        buffers.text.elements == NULL || buffers.names.elements == NULL ||
        buffers.output.elements == NULL || main_buffer_is_missing(buffers.output_text) ||
        main_buffer_is_missing(buffers.labels) ||
        buffers.layouts.elements == NULL || buffers.symbols.elements == NULL ||
        buffers.x64_constants.elements == NULL ||
        main_buffer_is_missing(buffers.debug_rows) ||
        main_buffer_is_missing(buffers.node_entries) ||
        buffers.source_path.elements == NULL) {
        report_general(&command.reporter, ERROR_CODE_OUT_OF_MEMORY, NULL, 0);
    } else {
        exit_code = main_run_command(command, &buffers);
    }

    free(buffers.specialize_entries.elements);
    free(buffers.specialize_text.elements);
    free(buffers.specialize.names.elements);
    free(buffers.specialize.requests.elements);
    free(buffers.specialize.rewrites.elements);
    free(buffers.specialize.marks.elements);
    free(buffers.specialize.ends.elements);
    free(buffers.specialize.positions.elements);
    free(buffers.specialize.text.elements);
    free(buffers.specialize.constants.elements);
    free(buffers.specialize.bindings.elements);
    free(buffers.specialize.spare_origins.elements);
    free(buffers.specialize.origins.elements);
    free(buffers.specialize.spare_nodes.elements);
    free(buffers.specialize.nodes.elements);
    free(buffers.source_path.elements);
    free(buffers.node_entries.elements);
    free(buffers.debug_rows.elements);
    free(buffers.x64_constants.elements);
    free(buffers.symbols.elements);
    free(buffers.layouts.elements);
    free(buffers.labels.elements);
    free(buffers.output_text.elements);
    free(buffers.output.elements);
    free(buffers.names.elements);
    free(buffers.text.elements);
    free(buffers.constants.elements);
    free(buffers.bindings.elements);
    free(buffers.nodes.elements);
    free(buffers.code_tokens.elements);
    free(buffers.string_text.elements);
    free(buffers.tokens.elements);
    free(buffers.source.elements);
    return exit_code;
}

/**
 * Returns a buffer of `length` elements of `element_size_bytes` each, which the caller frees. A
 * buffer of no elements has no memory.
 */
static Array_Slice main_buffer_make(size_t length, size_t element_size_bytes) {
    assert(element_size_bytes > 0);

    void *elements = NULL;
    if (length > 0) {
        elements = malloc(length * element_size_bytes);
    }
    return array_slice_make(elements, length);
}

/**
 * Returns whether the memory of `buffer`, which `main_buffer_make` made, could not be provided.
 */
static bool main_buffer_is_missing(Array_Slice buffer) {
    return buffer.length > 0 && buffer.elements == NULL;
}

/**
 * Takes the options that come right after the command, `--root <folder>` and
 * `--source-path <path>`, out of the command line, and understands the rest as
 * `main_command_parse` does. The arguments of `args` are moved, so that the rest are together.
 */
static Command main_command_parse_with_options(Array_Slice args) {
    char const **argv = args.elements;
    char const *root = NULL;
    char const *source_path = NULL;
    size_t skipped = 0;
    // Each option takes two arguments, so there are fewer options than arguments.
    for (size_t i = 0; i < args.length && 3 + skipped < args.length; i += 1) {
        char const *option = argv[2 + skipped];
        if (strcmp(option, "--root") == 0 && root == NULL) {
            root = argv[3 + skipped];
        } else if (strcmp(option, "--source-path") == 0 && source_path == NULL) {
            source_path = argv[3 + skipped];
        } else {
            break;
        }
        skipped += 2;
    }
    if (skipped > 0) {
        argv[skipped + 1] = argv[1];
        argv[skipped] = argv[0];
    }
    Command command = main_command_parse(
        array_slice_make(argv + skipped, args.length - skipped));
    command.root = root;
    command.effective_path = command.source_path;
    if (source_path != NULL) {
        command.effective_path = source_path;
    }
    return command;
}

/**
 * Understands the command line:
 *
 *     mialuc run <source file> [arguments of the program]
 *     mialuc dump-ast <source file>
 *     mialuc dump-asm --target x64-win32 <source file>
 *     mialuc dump-outline <source file>
 *     mialuc dump-struct-sizes <source file>
 *     mialuc dump-types <source file>
 *     mialuc build --target wasm -o <output file> <source file>
 *     mialuc build --target wat -o <output file> <source file>
 *     mialuc build --target x64-win32 [--debug] -o <output file> <source file>
 *
 * `mialuc --version` is answered in `main`, before the command is parsed. The output file of a
 * build can also be written without `-o`, right after the target or `--debug`, which is how it was
 * written before there was a flag for it. `--debug` comes right after the target, and only the
 * target `x64-win32` has debug information. Returns a command with mode `COMMAND_MODE_INVALID` when
 * it is anything else.
 */
static Command main_command_parse(Array_Slice args) {
    assert(args.elements != NULL);
    assert(args.length >= 1);

    char const *const *argv = args.elements;

    Command invalid = {
        .arguments = NULL,
        .argument_count = 0,
        .source_path = NULL,
        .output_path = NULL,
        .mode = COMMAND_MODE_INVALID,
        .target = COMMAND_TARGET_NONE,
        .is_debug = false,
    };
    if (args.length < 2) {
        return invalid;
    }

    if (strcmp(argv[1], "run") == 0) {
        if (args.length < 3) {
            return invalid;
        }
        // Only a program for the processor can be run, and it is not run in WebAssembly. Windows
        // on x64 is the only machine that a program can run on for now. What comes after the source
        // file is for the program, as if it had been called with them after its name.
        return (Command){
            .arguments = argv + 3,
            .argument_count = args.length - 3,
            .source_path = argv[2],
            .output_path = NULL,
            .mode = COMMAND_MODE_RUN,
            .target = COMMAND_TARGET_X64_WIN32,
            .is_debug = false,
        };
    }

    if (strcmp(argv[1], "dump-asm") == 0) {
        // The assembly is shown for the target that has it, which is the one for the processor.
        if (args.length != 5 || strcmp(argv[2], "--target") != 0 ||
            main_command_target_parse(argv[3]) != COMMAND_TARGET_X64_WIN32) {
            return invalid;
        }
        return (Command){
            .source_path = argv[4],
            .output_path = NULL,
            .mode = COMMAND_MODE_DUMP_ASM,
            .target = COMMAND_TARGET_X64_WIN32,
            .is_debug = false,
        };
    }

    if (strcmp(argv[1], "dump-struct-sizes") == 0) {
        if (args.length != 3) {
            return invalid;
        }
        return (Command){
            .source_path = argv[2],
            .output_path = NULL,
            .mode = COMMAND_MODE_DUMP_STRUCT_SIZES,
            .target = COMMAND_TARGET_NONE,
            .is_debug = false,
        };
    }

    if (strcmp(argv[1], "dump-outline") == 0) {
        if (args.length != 3) {
            return invalid;
        }
        return (Command){
            .source_path = argv[2],
            .output_path = NULL,
            .mode = COMMAND_MODE_DUMP_OUTLINE,
            .target = COMMAND_TARGET_NONE,
            .is_debug = false,
        };
    }

    if (strcmp(argv[1], "dump-types") == 0) {
        if (args.length != 3) {
            return invalid;
        }
        return (Command){
            .source_path = argv[2],
            .output_path = NULL,
            .mode = COMMAND_MODE_DUMP_TYPES,
            .target = COMMAND_TARGET_NONE,
            .is_debug = false,
        };
    }

    if (strcmp(argv[1], "dump-ast") == 0) {
        if (args.length != 3) {
            return invalid;
        }
        return (Command){
            .source_path = argv[2],
            .output_path = NULL,
            .mode = COMMAND_MODE_DUMP_AST,
            .target = COMMAND_TARGET_NONE,
            .is_debug = false,
        };
    }

    if (strcmp(argv[1], "build") == 0) {
        if (args.length < 4 || strcmp(argv[2], "--target") != 0) {
            return invalid;
        }
        Command_Target target = main_command_target_parse(argv[3]);
        if (target == COMMAND_TARGET_NONE) {
            return invalid;
        }

        // `--debug` is right after the target, and the debug information is of the program for
        // the processor.
        size_t next = 4;
        bool is_debug = false;
        if (args.length > next && strcmp(argv[next], "--debug") == 0) {
            if (target != COMMAND_TARGET_X64_WIN32) {
                return invalid;
            }
            is_debug = true;
            next += 1;
        }

        // The output file is after `-o`, or directly after the target or `--debug`.
        if (args.length == next + 3) {
            if (strcmp(argv[next], "-o") != 0) {
                return invalid;
            }
            next += 1;
        }
        if (args.length != next + 2) {
            return invalid;
        }
        return (Command){
            .source_path = argv[next + 1],
            .output_path = argv[next],
            .mode = COMMAND_MODE_BUILD,
            .target = target,
            .is_debug = is_debug,
        };
    }

    return invalid;
}

/**
 * Returns the target that `name` stands for, or `COMMAND_TARGET_NONE` if there is none. `wat` is
 * the WebAssembly text format, which is the same module as `wasm` in a form that a person can
 * read, and `x64-win32` is a program for Windows on x64.
 */
static Command_Target main_command_target_parse(char const *name) {
    assert(name != NULL);

    if (strcmp(name, "wasm") == 0) {
        return COMMAND_TARGET_WASM;
    }
    if (strcmp(name, "wat") == 0) {
        return COMMAND_TARGET_WAT;
    }
    if (strcmp(name, "x64-win32") == 0) {
        return COMMAND_TARGET_X64_WIN32;
    }
    return COMMAND_TARGET_NONE;
}

/**
 * Does what the command says. Returns the exit code, which is 0 on success.
 */
// The files that the program imports, while a command is run, so that an error about one of them
// is told with its path and its lines. It is NULL when no command is.
static Packages const *main_packages = NULL;

static int32_t main_run_command(Command command, Buffers const *buffers) {
    assert(buffers != NULL);
    assert(command.source_path != NULL);
    assert(command.mode != COMMAND_MODE_INVALID);

    // The directory of the standard library of this project is where the build was made from, which
    // is what a build from the sources uses, and a release has the directory `lib` next to the
    // compiler instead, see `packages_make`.
    Packages packages = packages_make(MIALU_STD_DIRECTORY);
    main_packages = &packages;
    command.reporter.packages = &packages;
    int32_t exit_code = main_run_command_front(command, buffers, &packages);
    main_packages = NULL;
    packages_free(&packages);
    return exit_code;
}

/**
 * Runs `command`, with the files that it imports in `packages`, which the caller frees.
 */
static int32_t main_run_command_front(Command command, Buffers const *buffers,
                                      Packages *packages) {

    // What is read is the source file, and errors are about the path that it stands for.
    char const *path = command.effective_path;
    Str source = main_run_command_read_file(command.source_path, buffers->source);

    // An unreadable source is `bytes == NULL`. An empty file gives a non-NULL `Str` of length
    // zero.
    if (source.bytes == NULL) {
        report_general(&command.reporter, ERROR_CODE_SOURCE_UNREADABLE, path,
                       SOURCE_SIZE_BYTES_MAX);
        return 1;
    }

    Tokenize_Result result = tokenize(source, buffers->tokens, buffers->string_text);
    if (result.status != TOKENIZE_STATUS_OK) {
        report_tokenize_error(&command.reporter, path, source, result);
        return 1;
    }
    assert(result.tokens.length <= TOKEN_COUNT_MAX);

    // Dumping the syntax tree shows what the front end made. Running the program has its output
    // as the only output.
    bool is_inspection = command.mode == COMMAND_MODE_DUMP_AST;
    if (is_inspection) {
        main_run_command_print_tokens(result.tokens);
    }

    // The comments are tokens for the sake of tools, but the parser does not look at them.
    Array_Slice code_tokens = tokens_without_comments(result.tokens, buffers->code_tokens);

    // The outline is of the definitions that are written in this file, so its syntax is all that is
    // needed. An editor has an outline then also of a file that has a name that is not found, or
    // whose imports cannot be loaded on their own, as a file of the standard library.
    if (command.mode == COMMAND_MODE_DUMP_OUTLINE) {
        packages_outline_tokens_qualify(&code_tokens);
        Parse_Result outline = parse_at(code_tokens, buffers->nodes, 0);
        if (outline.status != PARSE_STATUS_OK) {
            report_parse_error(&command.reporter, path, source, code_tokens, outline);
            return 1;
        }
        main_run_command_print_outline(source, outline);
        return 0;
    }

    // The files that the program imports come first, in the same nodes, and the package of the
    // program after them.
    Package_Load load = {
        .path = path,
        .root = command.root,
        .source = source,
        .code_tokens = &code_tokens,
        .nodes = buffers->nodes,
        .table = buffers->names,
        .source_size_bytes_max = SOURCE_SIZE_BYTES_MAX,
        .token_count_max = TOKEN_COUNT_MAX,
    };
    Package_Result imported = packages_load(packages, &load);
    if (imported.status != PACKAGE_STATUS_OK) {
        report_package_error(&command.reporter, path, source, imported);
        return 1;
    }
    Parse_Result parse_result = parse_at(code_tokens, buffers->nodes, packages->imported_end);
    if (parse_result.status != PARSE_STATUS_OK) {
        report_parse_error(&command.reporter, path, source, code_tokens, parse_result);
        return 1;
    }

    // The tree is printed before it is analyzed, so that a program with a bad name can be looked
    // at. It is the one of the program: the imported files are put together after.
    if (is_inspection) {
        printf("\n");
        ast_print(parse_result.nodes, parse_result.root);
    }
    Package_Result program = packages_parse_program(packages, &load, &parse_result);
    if (program.status != PACKAGE_STATUS_OK) {
        report_package_error(&command.reporter, path, source, program);
        return 1;
    }
    packages_merge(packages, parse_result.nodes.elements, parse_result.root);

    Semantic_Result semantic_result = semantic_analyze(parse_result.nodes, parse_result.root,
                                                       packages->imported_end, buffers->bindings,
                                                       buffers->constants, buffers->text,
                                                       buffers->names);
    if (semantic_result.status != SEMANTIC_STATUS_OK) {
        report_semantic_error(&command.reporter, path, source, semantic_result);
        return 1;
    }

    // The polymorphic definitions become copies for the types that they are used with, which the
    // targets build. `dump-types` finds the errors of it too, but shows the program as it is
    // written, and the outline and the sizes of the structs are of the program as it is written.
    Specialize_Texts texts = {
        .bytes = buffers->specialize_text.elements,
        .entries = buffers->specialize_entries.elements,
        .size_bytes = buffers->specialize_text.length,
        .length = 0,
        .entry_count = 0,
        .entry_count_max = buffers->specialize_entries.length,
    };
    command.reporter.texts = &texts;
    command.written_nodes = parse_result.nodes;
    Parse_Result specialized_parse = parse_result;
    Semantic_Result specialized_semantic = semantic_result;
    Array_Slice specialized_origins = array_slice_make(NULL, 0);
    bool is_specialized = command.mode == COMMAND_MODE_BUILD ||
                          command.mode == COMMAND_MODE_DUMP_ASM ||
                          command.mode == COMMAND_MODE_DUMP_TYPES ||
                          command.mode == COMMAND_MODE_RUN;
    if (is_specialized) {
        Specialize_Result specialized =
            specialize(parse_result.nodes, parse_result.root, packages->imported_end,
                       semantic_result, buffers->specialize, &texts);
        if (specialized.status == SPECIALIZE_STATUS_SEMANTIC) {
            report_semantic_error(&command.reporter, path, source, specialized.semantic);
            return 1;
        }
        if (specialized.status != SPECIALIZE_STATUS_OK) {
            report_specialize_error(&command.reporter, path, source, specialized);
            return 1;
        }
        specialized_parse.nodes = specialized.nodes;
        specialized_parse.root = specialized.root;
        specialized_semantic = specialized.semantic;
        specialized_origins = specialized.origins;
    }

    switch (command.mode) {
    case COMMAND_MODE_BUILD:
        return main_run_command_build(command, buffers, source, specialized_parse,
                                      specialized_semantic);
    case COMMAND_MODE_DUMP_ASM:
        return main_run_command_build_x64(command, buffers, source, specialized_parse,
                                          specialized_semantic);
    case COMMAND_MODE_DUMP_AST:
        return 0;
    case COMMAND_MODE_DUMP_OUTLINE:
        // Printed above, before the packages are loaded.
        assert(false);
        return 1;
    case COMMAND_MODE_DUMP_STRUCT_SIZES:
        main_run_command_print_struct_sizes(source, parse_result, semantic_result.definitions,
                                            packages->imported_end);
        return 0;
    case COMMAND_MODE_DUMP_TYPES:
        main_run_command_print_types(source, parse_result, semantic_result,
                                     packages->imported_end, specialized_parse,
                                     specialized_semantic, specialized_origins,
                                     buffers->specialize.positions);
        return 0;
    case COMMAND_MODE_INVALID:
        assert(false);
        return 1;
    case COMMAND_MODE_RUN:
        return main_run_command_build_x64(command, buffers, source, specialized_parse,
                                          specialized_semantic);
    }

    assert(false);
    return 1;
}

/**
 * Prints a line of `dump-outline`: the depth, the kind, and the line and column of the name, both
 * counted from 1 with columns that count bytes, the length of the name in bytes and the name,
 * separated by tabs. Nothing is printed for a name that is not in the source.
 */
static void main_outline_row_print(Str source, int depth, char const *kind, Str name) {
    if (name.bytes < source.bytes || name.bytes >= source.bytes + source.length) {
        return;
    }
    // The rows are about definitions that are further on in the source one after the other.
    static Str_Cursor cursor = {.offset = 0, .line = 1};
    Str_Position position = str_position_move(source, &cursor, (size_t)(name.bytes - source.bytes));
    printf("%d\t%s\t%zu\t%zu\t%zu\t%.*s\n", depth, kind, position.line, position.column,
           name.length, (int)name.length, (char const *)name.bytes);
}

/**
 * Prints a line for each definition of the module in the order of the source, and below a struct
 * a line for each of its fields and below an enum a line for each of its members, which is what an
 * editor shows as the outline of a file. The kind is `procedure`, `struct`, `enum`, `attribute`,
 * `constant` or `variable` for a definition, and `field` or `member` for what is in a struct or an enum.
 */
static void main_run_command_print_outline(Str source, Parse_Result parse_result) {
    assert(parse_result.status == PARSE_STATUS_OK);

    Ast_Node const *nodes = parse_result.nodes.elements;
    Ast_Node_Index definition = nodes[parse_result.root].first_child;
    for (size_t i = 0; i < parse_result.nodes.length && definition != AST_NODE_INDEX_NONE; i += 1) {
        Ast_Node const *node = &nodes[definition];
        definition = node->next_sibling;

        if (node->node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION) {
            main_outline_row_print(source, 0, "variable", ast_definition_name(node));
            continue;
        }
        if (node->node_type != AST_NODE_TYPE_CONSTANT_DEFINITION) {
            continue;
        }

        Ast_Node_Type value_type = nodes[node->first_child].node_type;
        char const *kind = "constant";
        char const *child_kind = NULL;
        if (value_type == AST_NODE_TYPE_PROCEDURE ||
            value_type == AST_NODE_TYPE_PROCEDURE_GROUP) {
            // An editor shows a group like the procedures that it is made of.
            kind = "procedure";
        } else if (value_type == AST_NODE_TYPE_STRUCT_TYPE) {
            kind = "struct";
            child_kind = "field";
        } else if (value_type == AST_NODE_TYPE_ENUM_TYPE) {
            kind = "enum";
            child_kind = "member";
        } else if (value_type == AST_NODE_TYPE_ATTRIBUTE_TYPE) {
            kind = "attribute";
        }
        main_outline_row_print(source, 0, kind, ast_definition_name(node));

        if (child_kind == NULL) {
            continue;
        }
        for (Ast_Node_Index child = nodes[node->first_child].first_child;
             child != AST_NODE_INDEX_NONE; child = nodes[child].next_sibling) {
            if (nodes[child].node_type == AST_NODE_TYPE_FIELD) {
                main_outline_row_print(source, 1, child_kind, nodes[child].payload.field.name);
            } else if (nodes[child].node_type == AST_NODE_TYPE_ENUM_MEMBER) {
                main_outline_row_print(source, 1, child_kind,
                                       nodes[child].payload.enum_member.name);
            }
        }
    }
}

/**
 * Prints a line for each struct that is defined as a constant of the module, in the order of the
 * source: the line of its definition, counted from 1, its name, its size in bytes and its
 * alignment in bytes, separated by tabs. The sizes are those of the program for the processor, see
 * `x64_struct_size_bytes`. This is what an editor shows above the definition of a struct. A struct
 * that has no size, because it contains itself or it has type parameters, is left out.
 */
static void main_run_command_print_struct_sizes(Str source, Parse_Result parse_result,
                                               Name_Table definitions, size_t first_node) {
    assert(parse_result.status == PARSE_STATUS_OK);

    Ast_Node const *nodes = parse_result.nodes.elements;
    Ast_Node_Index definition = nodes[parse_result.root].first_child;
    Str_Cursor cursor = {.offset = 0, .line = 1};
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < parse_result.nodes.length && definition != AST_NODE_INDEX_NONE; i += 1) {
        Ast_Node const *node = &nodes[definition];
        Ast_Node_Index current = definition;
        definition = node->next_sibling;
        // A polymorphic struct has the size of the types that a use gives it, which it does not
        // have itself.
        if (current < first_node || node->file != 0 ||
            node->node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
            nodes[node->first_child].node_type != AST_NODE_TYPE_STRUCT_TYPE ||
            ast_definition_is_context_type(node) ||
            ast_definition_is_polymorphic(nodes, current)) {
            continue;
        }

        size_t alignment_bytes = 0;
        size_t size_bytes = x64_struct_size_bytes(parse_result.nodes, definitions,
                                                  parse_result.root, node->first_child,
                                                  &alignment_bytes);
        if (size_bytes == SIZE_MAX) {
            continue;
        }
        Str name = node->payload.constant_definition.name;
        Str_Position position = str_position_move(source, &cursor, node->source_offset);
        printf("%zu\t%.*s\t%zu\t%zu\n", position.line, (int)name.length, name.bytes, size_bytes,
               alignment_bytes);
    }
}

/**
 * Writes `part`, a view of the source, to `text` as a zero-terminated string. Returns false when
 * they do not fit in `text_size_bytes`.
 */
static bool main_text_write(char *text, size_t text_size_bytes, Str part) {
    int written = snprintf(text, text_size_bytes, "%.*s", (int)part.length,
                           (char const *)part.bytes);
    return written >= 0 && (size_t)written < text_size_bytes;
}

/**
 * Returns whether `node_type` is a type that `main_type_text_write` writes.
 */
static bool main_node_type_is_type(Ast_Node_Type node_type) {
    return node_type == AST_NODE_TYPE_TYPE_NAME || node_type == AST_NODE_TYPE_POINTER_TYPE ||
           node_type == AST_NODE_TYPE_ARRAY_TYPE;
}

/**
 * Returns the constant definition of the enum that has the member `member`, an
 * `AST_NODE_TYPE_ENUM_MEMBER`, or `AST_NODE_INDEX_NONE`. An enum is always the value of a constant
 * of the module, whose nodes come after it, so it is the first constant definition before the
 * member.
 */
static Ast_Node_Index main_enum_of_member(Ast_Node const *nodes, Ast_Node_Index member) {
    for (Ast_Node_Index index = member; index > 0; index -= 1) {
        if (nodes[index - 1].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION) {
            continue;
        }
        if (nodes[nodes[index - 1].first_child].node_type != AST_NODE_TYPE_ENUM_TYPE) {
            return AST_NODE_INDEX_NONE;
        }
        return index - 1;
    }
    return AST_NODE_INDEX_NONE;
}

/**
 * Returns the constant definition of the only enum that has a member called `name`, for the
 * literal `.RED` whose enum is not written and depends on the place it is given to, which this
 * does not know. Returns `AST_NODE_INDEX_NONE` when no enum has such a member or more than one has,
 * since the literal could be any of them.
 */
static Ast_Node_Index main_enum_of_member_name(Ast_Node const *nodes, size_t node_count,
                                               Str name) {
    Ast_Node_Index found = AST_NODE_INDEX_NONE;
    for (Ast_Node_Index index = 0; index < node_count; index += 1) {
        if (nodes[index].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
            nodes[nodes[index].first_child].node_type != AST_NODE_TYPE_ENUM_TYPE) {
            continue;
        }
        for (Ast_Node_Index child = nodes[nodes[index].first_child].first_child;
             child != AST_NODE_INDEX_NONE; child = nodes[child].next_sibling) {
            if (str_equals(nodes[child].payload.enum_member.name, name)) {
                if (found != AST_NODE_INDEX_NONE) {
                    return AST_NODE_INDEX_NONE;
                }
                found = index;
            }
        }
    }
    return found;
}

/**
 * Returns the constant definition of the enum that `access`, an `AST_NODE_TYPE_FIELD_ACCESS`, is a
 * member of, as in `Color.RED`, or `AST_NODE_INDEX_NONE` when it is not the member of an enum.
 */
static Ast_Node_Index main_enum_of_access(Ast_Node const *nodes, Semantic_Binding const *bindings,
                                          Ast_Node_Index access) {
    assert(nodes[access].node_type == AST_NODE_TYPE_FIELD_ACCESS);

    Ast_Node_Index base = nodes[access].first_child;
    if (nodes[base].node_type != AST_NODE_TYPE_IDENTIFIER ||
        bindings[base].kind != SEMANTIC_BINDING_KIND_CONSTANT) {
        return AST_NODE_INDEX_NONE;
    }
    Ast_Node_Index definition = bindings[base].target;
    if (nodes[nodes[definition].first_child].node_type != AST_NODE_TYPE_ENUM_TYPE) {
        return AST_NODE_INDEX_NONE;
    }
    return definition;
}

/**
 * Returns whether `node_type` is an operator of arithmetic, a bitwise one or a shift, whose type
 * is that of its operands, which for a shift is the left one.
 */
static bool main_node_type_is_arithmetic(Ast_Node_Type node_type) {
    return node_type == AST_NODE_TYPE_ADDITION || node_type == AST_NODE_TYPE_SUBTRACTION ||
           node_type == AST_NODE_TYPE_MULTIPLICATION || node_type == AST_NODE_TYPE_DIVISION ||
           ast_node_type_is_remainder(node_type) ||
           ast_node_type_is_bitwise(node_type) || ast_node_type_is_shift(node_type);
}

/**
 * Returns whether `type` is one of a literal, which becomes the type of the place that uses it.
 */
static bool main_constant_type_is_untyped(Constant_Type type) {
    return type == CONSTANT_TYPE_UNTYPED_BOOL || type == CONSTANT_TYPE_UNTYPED_FLOAT ||
           type == CONSTANT_TYPE_UNTYPED_INTEGER || type == CONSTANT_TYPE_UNTYPED_RUNE ||
           type == CONSTANT_TYPE_UNTYPED_STRING;
}

/**
 * Writes the type of the value at `result_index` that the built-in procedure `name` gives, to
 * `text`: `Byte` for the first value of `try_int_to_byte` and `Bool` for the second, `Int` and
 * `Bool` for `try_str_to_int`, the type of C and `Bool` for a
 * conversion to one, and the one type of the others,
 * which have one value. Returns false when
 * `name` is not a built-in procedure, or it has no value at `result_index`, or the text does not
 * fit.
 */
static bool main_built_in_result_write(Str name, size_t result_index, char *text,
                                       size_t text_size_bytes) {
    char const *type = NULL;
    Constant_C_Conversion const *conversion = constant_c_conversion_find(name);
    Constant_Type converted = CONSTANT_TYPE_INT;
    if (conversion != NULL && result_index < 2) {
        type = result_index == 0 ? conversion->result_name : "Bool";
    } else if (str_equals(name, STR("try_int_to_byte")) && result_index < 2) {
        type = result_index == 0 ? "Byte" : "Bool";
    } else if (str_equals(name, STR("try_str_to_int")) && result_index < 2) {
        type = result_index == 0 ? "Int" : "Bool";
    } else if (result_index == 0) {
        if (str_equals(name, STR("length_of")) || str_equals(name, STR("last_index_of"))) {
            type = "Int";
        } else if (constant_int_conversion_find(name, &converted)) {
            type = main_constant_type_text(converted, false);
        } else if (str_equals(name, STR("int_to_str")) || str_equals(name, STR("bytes_to_str"))) {
            type = "Str";
        } else if (str_equals(name, STR("str_to_c_str"))) {
            type = "C_Str";
        }
    }
    if (type == NULL) {
        return false;
    }
    return main_text_write(text, text_size_bytes, str_make(type, strlen(type)));
}

/**
 * Writes the type of the variable `definition`, a name of the values of a call that is not the
 * first, to `text`: the one that the procedure returns at its place. Such a definition has no
 * children, and its leader has the call. Returns false when the call is not one of a procedure of
 * the program, or does not fit.
 */
static bool main_result_type_write(Ast_Node const *nodes, Semantic_Binding const *bindings,
                                   Ast_Node_Index definition, char *text, size_t text_size_bytes) {
    Ast_Node const *node = &nodes[definition];
    if (node->node_type != AST_NODE_TYPE_VARIABLE_DEFINITION || node->result_index == 0) {
        return false;
    }
    Ast_Node_Index call = nodes[ast_variable_leader(nodes, definition)].first_child;
    Semantic_Binding binding = bindings[call];
    if (nodes[call].node_type == AST_NODE_TYPE_CALL && binding.kind == SEMANTIC_BINDING_KIND_NONE) {
        // A built-in procedure has no definition, so the types of its values are known by name.
        return main_built_in_result_write(nodes[call].payload.call.name, node->result_index, text,
                                          text_size_bytes);
    }
    if (nodes[call].node_type != AST_NODE_TYPE_CALL ||
        binding.kind != SEMANTIC_BINDING_KIND_CONSTANT) {
        return false;
    }
    Ast_Node const *procedure = &nodes[nodes[binding.target].first_child];
    if (procedure->node_type != AST_NODE_TYPE_PROCEDURE ||
        ast_procedure_return_count(procedure) <= node->result_index) {
        return false;
    }
    return main_text_write(text, text_size_bytes,
                           ast_procedure_return_type_at(procedure, node->result_index));
}

/**
 * Writes the text of the type `type_node`, an `AST_NODE_TYPE_TYPE_NAME`, a pointer type or an array
 * type, to `text` as it is in the source, such as `^Int` or `[3]Int`. Returns false when it is
 * another node, or the text does not fit in `text_size_bytes`, which includes the terminating zero.
 */
static bool main_type_text_write(Ast_Node const *nodes, Ast_Node_Index type_node, char *text,
                                 size_t text_size_bytes) {
    assert(nodes != NULL);
    assert(text != NULL);
    assert(text_size_bytes > 0);

    size_t length = 0;
    // A pointer type and an array type have the type that they are made of as their only child, so
    // the prefixes are written one after the other down to the name, without calling itself. A
    // type that is deeper than the blocks can be inside each other is not worth showing.
    for (size_t depth = 0; depth < AST_BLOCK_DEPTH_MAX; depth += 1) {
        Ast_Node const *node = &nodes[type_node];
        int written = 0;
        if (node->node_type == AST_NODE_TYPE_POINTER_TYPE) {
            written = snprintf(text + length, text_size_bytes - length, "^");
        } else if (node->node_type == AST_NODE_TYPE_ARRAY_TYPE) {
            if (node->payload.array_type.length_kind == AST_ARRAY_LENGTH_FIXED) {
                written = snprintf(text + length, text_size_bytes - length, "[%lld]",
                                   (long long)node->payload.array_type.length);
            } else if (node->payload.array_type.length_kind == AST_ARRAY_LENGTH_INFERRED) {
                written = snprintf(text + length, text_size_bytes - length, "[const]");
            } else if (node->payload.array_type.length_kind == AST_ARRAY_LENGTH_DYNAMIC) {
                written = snprintf(text + length, text_size_bytes - length, "[dynamic]");
            } else {
                written = snprintf(text + length, text_size_bytes - length, "[]");
            }
        } else if (node->node_type == AST_NODE_TYPE_TYPE_NAME) {
            // The `$` that declares a type parameter, as in `values: []$T`, is not part of the
            // type, which is `[]T`.
            Str name = node->payload.type_name.name;
            size_t written_length = 0;
            for (size_t i = 0; i < name.length; i += 1) {
                if (name.bytes[i] == '$') {
                    continue;
                }
                if (length + written_length + 1 >= text_size_bytes) {
                    return false;
                }
                text[length + written_length] = name.bytes[i];
                written_length += 1;
            }
            text[length + written_length] = '\0';
            return true;
        } else {
            return false;
        }
        if (written < 0 || length + (size_t)written >= text_size_bytes ||
            node->first_child == AST_NODE_INDEX_NONE) {
            return false;
        }
        length += (size_t)written;
        type_node = node->first_child;
    }
    return false;
}

/**
 * Returns the name of the type of a value that is known when the program is compiled. A literal
 * has no type of its own, so a variable that is given one deduces the usual type, and a constant
 * says that it is untyped, because the place that uses it can want another size.
 */
static char const *main_constant_type_text(Constant_Type type, bool is_constant) {
    switch (type) {
    case CONSTANT_TYPE_BOOL:
        return "Bool";
    case CONSTANT_TYPE_BYTE:
        return "Byte";
    case CONSTANT_TYPE_C_BOOL:
        return "C_Bool";
    case CONSTANT_TYPE_C_DOUBLE:
        return "C_Double";
    case CONSTANT_TYPE_C_FLOAT:
        return "C_Float";
    case CONSTANT_TYPE_C_INT:
        return "C_Int";
    case CONSTANT_TYPE_C_UINT:
        return "C_UInt";
    case CONSTANT_TYPE_F32:
        return "F32";
    case CONSTANT_TYPE_F64:
        return "F64";
    case CONSTANT_TYPE_I8:
        return "I8";
    case CONSTANT_TYPE_I16:
        return "I16";
    case CONSTANT_TYPE_U8:
        return "U8";
    case CONSTANT_TYPE_U16:
        return "U16";
    case CONSTANT_TYPE_I32:
        return "I32";
    case CONSTANT_TYPE_I64:
        return "I64";
    case CONSTANT_TYPE_INT:
        return "Int";
    case CONSTANT_TYPE_RUNE:
        return "Rune";
    case CONSTANT_TYPE_STR:
        return "Str";
    case CONSTANT_TYPE_U32:
        return "U32";
    case CONSTANT_TYPE_U64:
        return "U64";
    case CONSTANT_TYPE_UNTYPED_BOOL:
        return is_constant ? "untyped Bool" : "Bool";
    case CONSTANT_TYPE_UNTYPED_FLOAT:
        return is_constant ? "untyped float" : "F64";
    case CONSTANT_TYPE_UNTYPED_INTEGER:
        return is_constant ? "untyped Int" : "Int";
    case CONSTANT_TYPE_UNTYPED_RUNE:
        return is_constant ? "untyped Rune" : "Rune";
    case CONSTANT_TYPE_UNTYPED_STRING:
        return is_constant ? "untyped Str" : "Str";
    }
    assert(false);
    return "";
}

/**
 * Writes the signature of `procedure`, an `AST_NODE_TYPE_PROCEDURE`, to `text`, such as
 * `proc(a: Int, b: ^Int) Int`. Returns false when it does not fit.
 */
static bool main_procedure_text_write(Ast_Node const *nodes, Ast_Node_Index procedure, char *text,
                                      size_t text_size_bytes) {
    assert(nodes != NULL);
    assert(nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    // The mark of a contextless procedure is part of its signature. A foreign one has no context
    // either, but no mark.
    bool is_marked = not ast_signature_takes_context(nodes, procedure) &&
                     not ast_procedure_is_foreign(nodes, procedure);
    int written = snprintf(text, text_size_bytes, is_marked ? "proc #(contextless) (" : "proc(");
    if (written < 0 || (size_t)written >= text_size_bytes) {
        return false;
    }
    size_t length = (size_t)written;

    bool is_first = true;
    for (Ast_Node_Index child = nodes[procedure].first_child; child != AST_NODE_INDEX_NONE;
         child = nodes[child].next_sibling) {
        // The parameters are the first children, and the statements of the body follow them.
        if (nodes[child].node_type != AST_NODE_TYPE_PARAMETER) {
            break;
        }
        // The hidden context is not written in the source, so it is not part of the signature.
        if (ast_parameter_is_context(&nodes[child])) {
            continue;
        }
        // A type parameter that is given as a type, `$T: type_id`, has the `$` that declares it,
        // which is not part of its name.
        Str name = nodes[child].payload.parameter.name;
        char const *declaration = "";
        if (ast_parameter_is_type(nodes, child)) {
            declaration = "$";
        }
        written = snprintf(text + length, text_size_bytes - length, "%s%s%.*s: ",
                           is_first ? "" : ", ", declaration, (int)name.length,
                           (char const *)name.bytes);
        if (written < 0 || length + (size_t)written >= text_size_bytes) {
            return false;
        }
        length += (size_t)written;
        if (not main_type_text_write(nodes, nodes[child].first_child, text + length,
                                     text_size_bytes - length)) {
            return false;
        }
        length += strlen(text + length);
        is_first = false;
    }

    Str return_type = nodes[procedure].payload.procedure.return_type;
    if (return_type.bytes == NULL) {
        written = snprintf(text + length, text_size_bytes - length, ")");
    } else {
        written = snprintf(text + length, text_size_bytes - length, ") %.*s",
                           (int)return_type.length, (char const *)return_type.bytes);
    }
    return written >= 0 && length + (size_t)written < text_size_bytes;
}

/**
 * Writes what `group`, an `AST_NODE_TYPE_PROCEDURE_GROUP`, is to `text`, such as
 * `proc { bool_to_string, int_to_string }`. Returns false when it does not fit.
 */
static bool main_group_text_write(Ast_Node const *nodes, Ast_Node_Index group, char *text,
                                  size_t text_size_bytes) {
    size_t length = 0;
    char const *separator = "proc { ";
    // Every member is a distinct node, so the list ends.
    for (Ast_Node_Index member = nodes[group].first_child; member != AST_NODE_INDEX_NONE;
         member = nodes[member].next_sibling) {
        Str name = nodes[member].payload.identifier.name;
        int written = snprintf(text + length, text_size_bytes - length, "%s%.*s", separator,
                               (int)name.length, name.bytes);
        if (written < 0 || (size_t)written >= text_size_bytes - length) {
            return false;
        }
        length += (size_t)written;
        separator = ", ";
    }
    int written = snprintf(text + length, text_size_bytes - length, " }");
    return written >= 0 && (size_t)written < text_size_bytes - length;
}

/**
 * Writes what `attribute`, an `AST_NODE_TYPE_ATTRIBUTE_TYPE`, is to `text`, such as
 * `attr(name: Str)`. Returns false when it does not fit.
 */
static bool main_group_text_write(Ast_Node const *nodes, Ast_Node_Index group, char *text,
                                  size_t text_size_bytes);
static bool main_attribute_text_write(Ast_Node const *nodes, Ast_Node_Index attribute,
                                      char *text, size_t text_size_bytes) {
    assert(nodes != NULL);
    assert(nodes[attribute].node_type == AST_NODE_TYPE_ATTRIBUTE_TYPE);

    int written = snprintf(text, text_size_bytes, "attr(");
    if (written < 0 || (size_t)written >= text_size_bytes) {
        return false;
    }
    size_t length = (size_t)written;

    for (Ast_Node_Index child = nodes[attribute].first_child; child != AST_NODE_INDEX_NONE;
         child = nodes[child].next_sibling) {
        Str name = nodes[child].payload.parameter.name;
        written = snprintf(text + length, text_size_bytes - length, "%s%.*s: ",
                           child == nodes[attribute].first_child ? "" : ", ", (int)name.length,
                           (char const *)name.bytes);
        if (written < 0 || length + (size_t)written >= text_size_bytes) {
            return false;
        }
        length += (size_t)written;
        if (not main_type_text_write(nodes, nodes[child].first_child, text + length,
                                     text_size_bytes - length)) {
            return false;
        }
        length += strlen(text + length);
    }

    written = snprintf(text + length, text_size_bytes - length, ")");
    return written >= 0 && length + (size_t)written < text_size_bytes;
}

/**
 * Writes the type of what the definition `target` declares to `text`: the type that the
 * definition gives, otherwise the type that its value has. For a value, the names that it is made
 * of are followed, and so are the operands of arithmetic and a call of a procedure that returns one
 * value, and a value of any other shape has no type here. Returns false when the type is not known
 * or does not fit. A struct and an enum are types and not values, so they have none. `depth` is
 * how many definitions and expressions the type has been followed through, see
 * `main_expression_type_write`, which this one and it call each other for.
 */
static bool main_definition_type_write(Ast_Node const *nodes, Semantic_Binding const *bindings,
                                       Constant_Value const *constants, size_t node_count,
                                       Ast_Node_Index target, size_t depth, char *text,
                                       size_t text_size_bytes) {
    assert(nodes != NULL);
    assert(bindings != NULL);
    assert(constants != NULL);
    assert(target < node_count);

    // A variable that is given another name is followed to its definition. That definition is
    // always above, since a variable cannot be used before it is defined, so the chain is shorter
    // than the number of nodes.
    for (size_t step = 0; step < node_count; step += 1) {
        Ast_Node const *node = &nodes[target];
        // The expression that gives the value, and whether the name that is defined is a constant.
        Ast_Node_Index value = AST_NODE_INDEX_NONE;
        bool is_constant = false;

        if (node->node_type == AST_NODE_TYPE_PARAMETER) {
            return main_type_text_write(nodes, node->first_child, text, text_size_bytes);
        } else if (node->node_type == AST_NODE_TYPE_FOR_STATEMENT) {
            // The iterator of a range is an `Int`, the one of a string is one of its characters,
            // a `Rune`, and the one of an array or a slice is one of its elements, so it has the
            // type that the brackets of the array leave.
            if (nodes[node->first_child].node_type == AST_NODE_TYPE_RANGE) {
                return main_text_write(text, text_size_bytes, STR("Int"));
            }
            char sequence[256] = "";
            if (not main_expression_type_write(nodes, bindings, constants, node_count,
                                               node->first_child, depth + 1, sequence,
                                               sizeof(sequence))) {
                return false;
            }
            if (main_type_text_is_string(sequence)) {
                return main_text_write(text, text_size_bytes, STR("Rune"));
            }
            char const *close = sequence[0] == '[' ? strchr(sequence, ']') : NULL;
            return close != NULL &&
                   main_text_write(text, text_size_bytes, str_make(close + 1, strlen(close + 1)));
        } else if (node->node_type == AST_NODE_TYPE_CONSTANT_DEFINITION) {
            value = node->first_child;
            if (nodes[value].node_type == AST_NODE_TYPE_PROCEDURE) {
                return main_procedure_text_write(nodes, value, text, text_size_bytes);
            }
            if (nodes[value].node_type == AST_NODE_TYPE_ATTRIBUTE_TYPE) {
                return main_attribute_text_write(nodes, value, text, text_size_bytes);
            }
            if (nodes[value].node_type == AST_NODE_TYPE_PROCEDURE_GROUP) {
                return main_group_text_write(nodes, value, text, text_size_bytes);
            }
            if (nodes[value].node_type == AST_NODE_TYPE_STRUCT_TYPE ||
                nodes[value].node_type == AST_NODE_TYPE_ENUM_TYPE) {
                return false;
            }
            // The type of a typed constant comes after the value.
            if (nodes[value].next_sibling != AST_NODE_INDEX_NONE) {
                return main_type_text_write(nodes, nodes[value].next_sibling, text,
                                            text_size_bytes);
            }
            is_constant = true;
        } else if (node->node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION ||
                   node->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION) {
            value = node->first_child;
            // The attributes of a global variable come before its type.
            while (value != AST_NODE_INDEX_NONE &&
                   nodes[value].node_type == AST_NODE_TYPE_ATTRIBUTE) {
                value = nodes[value].next_sibling;
            }
            if (value == AST_NODE_INDEX_NONE) {
                return main_result_type_write(nodes, bindings, target, text, text_size_bytes);
            }
            if (main_node_type_is_type(nodes[value].node_type)) {
                // A type that leaves the length to the value, `[const]Int`, gets the length of
                // the array literal that gives the value.
                Ast_Node_Index literal = nodes[value].next_sibling;
                if (nodes[value].node_type == AST_NODE_TYPE_ARRAY_TYPE &&
                    nodes[value].payload.array_type.length_kind == AST_ARRAY_LENGTH_INFERRED &&
                    literal != AST_NODE_INDEX_NONE &&
                    nodes[literal].node_type == AST_NODE_TYPE_ARRAY_LITERAL) {
                    return main_array_literal_type_write(nodes, literal, text, text_size_bytes);
                }
                return main_type_text_write(nodes, value, text, text_size_bytes);
            }
        } else {
            return false;
        }

        // Arithmetic has the type of its operands, which agree, so the left one tells it, unless
        // that is a literal, which takes the type of the other. The depth is bounded as the
        // evaluation of constants is, since the expression is nested that deep at the most.
        for (size_t depth = 0; depth < CONSTANT_EXPRESSION_DEPTH_MAX &&
                               constants[value].status != CONSTANT_STATUS_OK &&
                               main_node_type_is_arithmetic(nodes[value].node_type);
             depth += 1) {
            Ast_Node_Index left = nodes[value].first_child;
            Ast_Node_Index right = nodes[left].next_sibling;
            // A member of an enum that is written with a dot only takes the enum of the other.
            bool is_left_literal = (constants[left].status == CONSTANT_STATUS_OK &&
                                    main_constant_type_is_untyped(constants[left].type)) ||
                                   nodes[left].node_type == AST_NODE_TYPE_ENUM_LITERAL;
            if (ast_node_type_is_shift(nodes[value].node_type)) {
                is_left_literal = false;
            }
            value = is_left_literal ? right : left;
        }
        if (nodes[value].node_type == AST_NODE_TYPE_COMPARISON ||
            nodes[value].node_type == AST_NODE_TYPE_AND ||
            nodes[value].node_type == AST_NODE_TYPE_OR ||
            nodes[value].node_type == AST_NODE_TYPE_NOT) {
            return main_text_write(text, text_size_bytes, STR("Bool"));
        }

        if (nodes[value].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
            // A member of an enum, such as `Color.RED`, has the enum as its type.
            Ast_Node_Index enum_definition = main_enum_of_access(nodes, bindings, value);
            if (enum_definition != AST_NODE_INDEX_NONE) {
                return main_text_write(text, text_size_bytes,
                                       nodes[enum_definition].payload.constant_definition.name);
            }
        }

        if (nodes[value].node_type == AST_NODE_TYPE_CAST ||
            nodes[value].node_type == AST_NODE_TYPE_TRANSMUTE) {
            // A cast has the type that it names, also when its operand is a constant.
            return main_text_write(text, text_size_bytes, nodes[value].payload.cast.type_name);
        }

        if (nodes[value].node_type == AST_NODE_TYPE_ARRAY_LITERAL ||
            nodes[value].node_type == AST_NODE_TYPE_FIELD_ACCESS ||
            nodes[value].node_type == AST_NODE_TYPE_DEREFERENCE ||
            nodes[value].node_type == AST_NODE_TYPE_SLICE ||
            nodes[value].node_type == AST_NODE_TYPE_SUBSCRIPT) {
            return main_expression_type_write(nodes, bindings, constants, node_count, value,
                                              depth + 1, text, text_size_bytes);
        }

        Constant_Value known = constants[value];
        if (known.status == CONSTANT_STATUS_OK) {
            int written = snprintf(text, text_size_bytes, "%s",
                                   main_constant_type_text(known.type, is_constant));
            return written >= 0 && (size_t)written < text_size_bytes;
        }

        Ast_Node const *value_node = &nodes[value];
        Semantic_Binding binding = bindings[value];
        if (value_node->node_type == AST_NODE_TYPE_STRUCT_LITERAL &&
            value_node->payload.struct_literal.name.bytes != NULL) {
            return main_text_write(text, text_size_bytes, value_node->payload.struct_literal.name);
        }
        if (value_node->node_type == AST_NODE_TYPE_IDENTIFIER &&
            binding.kind != SEMANTIC_BINDING_KIND_NONE &&
            binding.kind != SEMANTIC_BINDING_KIND_JUMP_TARGET && binding.target != target) {
            target = binding.target;
            continue;
        }
        if (value_node->node_type == AST_NODE_TYPE_CALL &&
            binding.kind == SEMANTIC_BINDING_KIND_NONE) {
            // `last_element_of` gives an element of its argument.
            if (str_equals(value_node->payload.call.name, STR("last_element_of"))) {
                return main_expression_type_write(nodes, bindings, constants, node_count, value,
                                                  depth + 1, text, text_size_bytes);
            }
            // `make` gives a value of the type that it is given as its first argument.
            if (str_equals(value_node->payload.call.name, STR("make")) &&
                value_node->first_child != AST_NODE_INDEX_NONE) {
                return main_type_text_write(nodes, value_node->first_child, text,
                                            text_size_bytes);
            }
            // The first value of a built-in procedure.
            return main_built_in_result_write(value_node->payload.call.name, 0, text,
                                              text_size_bytes);
        }
        if (value_node->node_type == AST_NODE_TYPE_CALL &&
            binding.kind == SEMANTIC_BINDING_KIND_CONSTANT) {
            Ast_Node const *procedure = &nodes[nodes[binding.target].first_child];
            // The first of several names of the values of a call has the first type that the
            // procedure returns, as the others have theirs, see `main_result_type_write`. A call
            // that gives several values and is the value of one name has no type of one value.
            bool is_first_of_several = nodes[target].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
                                       nodes[target].result_count > 1 &&
                                       nodes[target].result_index == 0;
            if (procedure->node_type != AST_NODE_TYPE_PROCEDURE ||
                (ast_procedure_return_count(procedure) != 1 &&
                 not (is_first_of_several && ast_procedure_return_count(procedure) > 1))) {
                return false;
            }
            return main_text_write(text, text_size_bytes,
                                   ast_procedure_return_type_at(procedure, 0));
        }
        return false;
    }
    return false;
}

/**
 * Writes the type of the array literal `literal` to `text`, such as `[5]Int`. A literal that starts
 * with `[const]Int`, which leaves the length to the elements, has the number of its elements as the
 * length, which is known when the program is compiled, so it is written as the length. Returns
 * false when the type of the elements cannot be written or it does not fit.
 */
static bool main_array_literal_type_write(Ast_Node const *nodes, Ast_Node_Index literal,
                                          char *text, size_t text_size_bytes) {
    assert(nodes[literal].node_type == AST_NODE_TYPE_ARRAY_LITERAL);

    // The first child is the type that starts the literal, and the elements follow it.
    Ast_Node_Index type_node = nodes[literal].first_child;
    if (nodes[type_node].node_type != AST_NODE_TYPE_ARRAY_TYPE) {
        return false;
    }
    if (nodes[type_node].payload.array_type.length_kind != AST_ARRAY_LENGTH_INFERRED) {
        return main_type_text_write(nodes, type_node, text, text_size_bytes);
    }

    size_t element_count = 0;
    for (Ast_Node_Index element = nodes[type_node].next_sibling; element != AST_NODE_INDEX_NONE;
         element = nodes[element].next_sibling) {
        element_count += 1;
    }
    int written = snprintf(text, text_size_bytes, "[%zu]", element_count);
    if (written < 0 || (size_t)written >= text_size_bytes) {
        return false;
    }
    // The type of the elements is the child of the array type, written the way any type is.
    return main_type_text_write(nodes, nodes[type_node].first_child, text + written,
                                text_size_bytes - (size_t)written);
}

/**
 * Returns the constant definition of the struct called `name` of the tree `nodes`, or
 * `AST_NODE_INDEX_NONE`. A struct is always the value of a constant of the module, so it is found
 * in the table of the definitions of the tree, which is one of `main_trees`.
 */
static Ast_Node_Index main_struct_of_name(Ast_Node const *nodes, Str name) {
    Name_Table definitions = main_trees[0].definitions;
    if (nodes != main_trees[0].nodes) {
        assert(nodes == main_trees[1].nodes);
        definitions = main_trees[1].definitions;
    }
    Name_Table_Entry const *entry = name_table_find(definitions, name);
    if (entry == NULL || nodes[entry->value].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
        nodes[nodes[entry->value].first_child].node_type != AST_NODE_TYPE_STRUCT_TYPE) {
        return AST_NODE_INDEX_NONE;
    }
    return entry->value;
}

/**
 * Returns the `AST_NODE_TYPE_FIELD` called `name` of the struct that the constant definition
 * `struct_definition` defines, or `AST_NODE_INDEX_NONE`.
 */
static Ast_Node_Index main_struct_field(Ast_Node const *nodes, Ast_Node_Index struct_definition,
                                        Str name) {
    Ast_Node_Index struct_type = nodes[struct_definition].first_child;
    for (Ast_Node_Index field = nodes[struct_type].first_child; field != AST_NODE_INDEX_NONE;
         field = nodes[field].next_sibling) {
        if (str_equals(nodes[field].payload.field.name, name)) {
            return field;
        }
    }
    return AST_NODE_INDEX_NONE;
}

/**
 * Writes the type of the value that `expression` has to `text`, for the shapes whose type follows
 * from the types of the names in it: a name, a field of a struct, a pointer that is dereferenced,
 * an element of an array and a struct literal. A field is looked up in the struct that its base
 * has, which may be behind a pointer, since a field is read through one as well. Returns false for
 * any other shape, or when a type is not known.
 *
 * It and `main_definition_type_write` call each other, because the type of a name is the type of
 * its value. A definition is above its uses, so that ends, but `depth` bounds it anyway, at the
 * depth that a constant expression is allowed to have.
 */
static bool main_expression_type_write(Ast_Node const *nodes, Semantic_Binding const *bindings,
                                       Constant_Value const *constants, size_t node_count,
                                       Ast_Node_Index expression, size_t depth, char *text,
                                       size_t text_size_bytes) {
    assert(expression < node_count);

    if (depth >= CONSTANT_EXPRESSION_DEPTH_MAX) {
        return false;
    }
    Ast_Node const *node = &nodes[expression];
    Semantic_Binding binding = bindings[expression];
    switch (node->node_type) {
    case AST_NODE_TYPE_IDENTIFIER:
        if (binding.kind == SEMANTIC_BINDING_KIND_NONE ||
            binding.kind == SEMANTIC_BINDING_KIND_JUMP_TARGET) {
            return false;
        }
        return main_definition_type_write(nodes, bindings, constants, node_count, binding.target,
                                          depth + 1, text, text_size_bytes);
    case AST_NODE_TYPE_CAST:
    case AST_NODE_TYPE_TRANSMUTE:
        return main_text_write(text, text_size_bytes, node->payload.cast.type_name);
    case AST_NODE_TYPE_STRUCT_LITERAL:
        return node->payload.struct_literal.name.bytes != NULL &&
               main_text_write(text, text_size_bytes, node->payload.struct_literal.name);
    case AST_NODE_TYPE_ARRAY_LITERAL:
        return main_array_literal_type_write(nodes, expression, text, text_size_bytes);
    case AST_NODE_TYPE_CALL:
        // A constant, such as the text that `int_to_str` makes, has the type of its value.
        if (constants[expression].status == CONSTANT_STATUS_OK) {
            break;
        }
        if (binding.kind == SEMANTIC_BINDING_KIND_NONE) {
            if (str_equals(node->payload.call.name, STR("last_element_of"))) {
                char sequence[256] = "";
                if (node->first_child == AST_NODE_INDEX_NONE ||
                    not main_expression_type_write(nodes, bindings, constants, node_count,
                                                   node->first_child, depth + 1, sequence,
                                                   sizeof(sequence))) {
                    return false;
                }
                char const *close = sequence[0] == '[' ? strchr(sequence, ']') : NULL;
                return close != NULL &&
                       main_text_write(text, text_size_bytes,
                                       str_make(close + 1, strlen(close + 1)));
            }
            return main_built_in_result_write(node->payload.call.name, 0, text, text_size_bytes);
        }
        if (binding.kind == SEMANTIC_BINDING_KIND_CONSTANT) {
            // A call that is a part of an expression gives one value.
            Ast_Node const *procedure = &nodes[nodes[binding.target].first_child];
            return procedure->node_type == AST_NODE_TYPE_PROCEDURE &&
                   ast_procedure_return_count(procedure) == 1 &&
                   main_text_write(text, text_size_bytes,
                                   ast_procedure_return_type_at(procedure, 0));
        }
        return false;
    case AST_NODE_TYPE_DEREFERENCE:
    case AST_NODE_TYPE_SLICE:
    case AST_NODE_TYPE_SUBSCRIPT:
    case AST_NODE_TYPE_FIELD_ACCESS: {
        char base[256] = "";
        if (not main_expression_type_write(nodes, bindings, constants, node_count,
                                           node->first_child, depth + 1, base, sizeof(base))) {
            return false;
        }
        if (node->node_type == AST_NODE_TYPE_DEREFERENCE) {
            // The pointer type has the caret first, and what is pointed to is the rest.
            return base[0] == '^' &&
                   main_text_write(text, text_size_bytes, str_make(base + 1, strlen(base + 1)));
        }
        if (node->node_type == AST_NODE_TYPE_SUBSCRIPT ||
            node->node_type == AST_NODE_TYPE_SLICE) {
            // A subscript of a string is one of its characters, and a range of it is a string.
            if (main_type_text_is_string(base)) {
                return main_text_write(text, text_size_bytes,
                                       node->node_type == AST_NODE_TYPE_SUBSCRIPT ? STR("Rune")
                                                                                  : STR("Str"));
            }
            // The type of an array or a slice has the brackets first, and the element is the rest.
            char const *close = base[0] == '[' ? strchr(base, ']') : NULL;
            if (close == NULL) {
                return false;
            }
            if (node->node_type == AST_NODE_TYPE_SLICE) {
                // A range of the elements views them, and its length is known only when the
                // program runs, whatever the array has.
                int written = snprintf(text, text_size_bytes, "[]%s", close + 1);
                return written >= 0 && (size_t)written < text_size_bytes;
            }
            return main_text_write(text, text_size_bytes, str_make(close + 1, strlen(close + 1)));
        }
        char const *struct_name = base[0] == '^' ? base + 1 : base;
        Ast_Node_Index struct_definition =
            main_struct_of_name(nodes, str_make(struct_name, strlen(struct_name)));
        if (struct_definition == AST_NODE_INDEX_NONE) {
            return false;
        }
        Ast_Node_Index field = main_struct_field(nodes, struct_definition,
                                                 node->payload.field_access.name);
        return field != AST_NODE_INDEX_NONE &&
               main_type_text_write(nodes, nodes[field].first_child, text, text_size_bytes);
    }
    default:
        break;
    }
    // A literal, and anything else that is known when the program is compiled, such as the text
    // that `++` joins, has the type of its value.
    Constant_Value known = constants[expression];
    if (known.status != CONSTANT_STATUS_OK) {
        return false;
    }
    int written = snprintf(text, text_size_bytes, "%s",
                           main_constant_type_text(known.type, false));
    return written >= 0 && (size_t)written < text_size_bytes;
}

/**
 * Returns whether `type`, a type as `dump-types` writes it, is the one of a string, also of a
 * constant that has no type of its own.
 */
static bool main_type_text_is_string(char const *type) {
    return strcmp(type, "Str") == 0 || strcmp(type, "untyped Str") == 0;
}

/**
 * Returns the text of the constant that `target` defines when its value is a string that `++`
 * joined, so that an editor can show what the constants are joined to, or `STR_EMPTY` when it is
 * not one, also when the target is not a constant. The string of a `++` is the literal that comes
 * right after it in the tree, which is how it is told from a string that is written out, so a
 * constant that is given another constant that is joined has it as well.
 */
static Str main_concatenated_value(Ast_Node const *nodes, Constant_Value const *constants,
                                   size_t node_count, Ast_Node_Index target) {
    if (target >= node_count || nodes[target].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
        constants[target].status != CONSTANT_STATUS_OK) {
        return STR_EMPTY;
    }
    Ast_Node_Index literal = constants[target].string;
    if (literal == AST_NODE_INDEX_NONE || literal == 0 || literal >= node_count ||
        (nodes[literal - 1].node_type != AST_NODE_TYPE_CONCATENATION &&
         nodes[literal - 1].node_type != AST_NODE_TYPE_CALL)) {
        return STR_EMPTY;
    }
    assert(nodes[literal].node_type == AST_NODE_TYPE_STRING_LITERAL);
    return nodes[literal].payload.string_literal.text;
}

/**
 * Writes the value of the constant that `target` defines to `text` as it is written in a program,
 * when it is a number, a truth value or a rune, which the compiler worked out: `4096` for the
 * constant that `SIZE :: 64 * 64` is, and `2147483648 (0x80000000)` for a number that is written
 * more clearly in hexadecimal too, which is every one from 256 up. A float is written with the
 * fewest digits that read back as the same float. A string is left to
 * `main_concatenated_value`, and a constant that is not a value, such as a procedure or a member
 * of an enum, has none. Returns false when there is none to show.
 */
static bool main_constant_value_write(Ast_Node const *nodes, Semantic_Binding const *bindings,
                                      Constant_Value const *constants, size_t node_count,
                                      Ast_Node_Index target, char *text, size_t text_size_bytes) {
    if (target >= node_count || nodes[target].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
        constants[target].status != CONSTANT_STATUS_OK ||
        constants[target].string != AST_NODE_INDEX_NONE) {
        return false;
    }
    Ast_Node_Index value_node = nodes[target].first_child;
    // The member of an enum has the number of the member, which is not what it is to a reader.
    if (nodes[value_node].node_type == AST_NODE_TYPE_FIELD_ACCESS &&
        main_enum_of_access(nodes, bindings, value_node) != AST_NODE_INDEX_NONE) {
        return false;
    }

    Constant_Value value = constants[target];
    int written = -1;
    switch (value.type) {
    case CONSTANT_TYPE_BOOL:
    case CONSTANT_TYPE_C_BOOL:
    case CONSTANT_TYPE_UNTYPED_BOOL:
        written = snprintf(text, text_size_bytes, "%s", value.integer != 0 ? "true" : "false");
        break;
    case CONSTANT_TYPE_C_DOUBLE:
    case CONSTANT_TYPE_C_FLOAT:
    case CONSTANT_TYPE_F32:
    case CONSTANT_TYPE_F64:
    case CONSTANT_TYPE_UNTYPED_FLOAT: {
        // The fewest digits that read back as the same number, which is also what the program means.
        int digits = 15;
        for (; digits < 17; digits += 1) {
            char probe[64];
            (void)snprintf(probe, sizeof(probe), "%.*g", digits, value.floating);
            if (strtod(probe, NULL) == value.floating) {
                break;
            }
        }
        written = snprintf(text, text_size_bytes, "%.*g", digits, value.floating);
        break;
    }
    case CONSTANT_TYPE_BYTE:
    case CONSTANT_TYPE_C_INT:
    case CONSTANT_TYPE_C_UINT:
    case CONSTANT_TYPE_I8:
    case CONSTANT_TYPE_I16:
    case CONSTANT_TYPE_U8:
    case CONSTANT_TYPE_U16:
    case CONSTANT_TYPE_I32:
    case CONSTANT_TYPE_I64:
    case CONSTANT_TYPE_INT:
    case CONSTANT_TYPE_U32:
    case CONSTANT_TYPE_U64:
    case CONSTANT_TYPE_UNTYPED_INTEGER:
        if (value.integer >= 256) {
            written = snprintf(text, text_size_bytes, "%" PRId64 " (0x%" PRIX64 ")", value.integer,
                               (uint64_t)value.integer);
        } else {
            written = snprintf(text, text_size_bytes, "%" PRId64, value.integer);
        }
        break;
    case CONSTANT_TYPE_RUNE:
    case CONSTANT_TYPE_UNTYPED_RUNE:
        if (value.integer >= 0x20 && value.integer < 0x7F && value.integer != '\'' &&
            value.integer != '\\') {
            written = snprintf(text, text_size_bytes, "'%c' (%" PRId64 ")", (int)value.integer,
                               value.integer);
        } else {
            written = snprintf(text, text_size_bytes, "U+%04" PRIX64, (uint64_t)value.integer);
        }
        break;
    case CONSTANT_TYPE_STR:
    case CONSTANT_TYPE_UNTYPED_STRING:
        return false;
    }
    return written >= 0 && (size_t)written < text_size_bytes;
}

/**
 * Writes the documentation comment of the definition that starts at `offset` in `source` to `text`
 * and returns it, or returns `STR_EMPTY` when there is none. It is the lines of `///` right above
 * the line of the definition, which a blank line or any other line ends: each has the `///` and a
 * space after it taken off, and they are joined with line feeds. The text that does not fit is cut
 * before a character.
 */
static Str main_doc_comment_write(Str source, size_t offset, char *text, size_t text_size_bytes) {
    if (offset > source.length) {
        return STR_EMPTY;
    }

    // The lines are found from the line of the definition upwards, and written from the top.
    enum { DOC_LINES_MAX = 128 };
    size_t starts[DOC_LINES_MAX];
    size_t ends[DOC_LINES_MAX];
    size_t count = 0;
    size_t line_start = offset;
    while (line_start > 0 && source.bytes[line_start - 1] != '\n') {
        line_start -= 1;
    }
    while (line_start > 0 && count < DOC_LINES_MAX) {
        size_t end = line_start - 1;
        size_t start = end;
        while (start > 0 && source.bytes[start - 1] != '\n') {
            start -= 1;
        }
        // The line without its indentation and its carriage return.
        size_t first = start;
        while (first < end && (source.bytes[first] == ' ' || source.bytes[first] == '\t')) {
            first += 1;
        }
        size_t last = end;
        if (last > first && source.bytes[last - 1] == '\r') {
            last -= 1;
        }
        if (last - first < 3 || memcmp(source.bytes + first, "///", 3) != 0) {
            break;
        }
        // `////` and more is a line of decoration and not a documentation comment.
        if (last - first > 3 && source.bytes[first + 3] == '/') {
            break;
        }
        first += 3;
        if (first < last && source.bytes[first] == ' ') {
            first += 1;
        }
        starts[count] = first;
        ends[count] = last;
        count += 1;
        line_start = start;
    }
    if (count == 0) {
        return STR_EMPTY;
    }

    size_t length = 0;
    for (size_t i = count; i > 0; i -= 1) {
        size_t line_length = ends[i - 1] - starts[i - 1];
        size_t needed = line_length + (length > 0 ? 1 : 0);
        if (length + needed >= text_size_bytes) {
            break;
        }
        if (length > 0) {
            text[length] = '\n';
            length += 1;
        }
        memcpy(text + length, source.bytes + starts[i - 1], line_length);
        length += line_length;
    }
    // A text cut in the middle of a character is cut before it.
    while (length > 0 && length < text_size_bytes && count > 0 &&
           ((unsigned char)text[length - 1] & 0xC0u) == 0x80u) {
        length -= 1;
    }
    return str_make(text, length);
}

/**
 * Prints `value` as a string in double quotes on one line, which is the seventh field of a line of
 * `dump-types`: a backslash, a double quote and the control characters, a tab and a line break
 * among them, are written with a backslash, as `\t` and `\n`, and the rest as it is, since
 * it is UTF-8. A value of more than `bytes_max` bytes is cut before a character, and
 * three dots follow the closing quote.
 */
static void main_value_print(Str value, size_t bytes_max) {
    size_t length = value.length;
    if (length > bytes_max) {
        length = bytes_max;
        // A byte that is `10` in its high bits goes on a character that started before it.
        while (length > 0 && ((unsigned char)value.bytes[length] & 0xC0u) == 0x80u) {
            length -= 1;
        }
    }

    putchar('"');
    for (size_t i = 0; i < length; i += 1) {
        unsigned char byte = (unsigned char)value.bytes[i];
        switch (byte) {
        case '\\':
            fputs("\\\\", stdout);
            break;
        case '"':
            fputs("\\\"", stdout);
            break;
        case '\n':
            fputs("\\n", stdout);
            break;
        case '\r':
            fputs("\\r", stdout);
            break;
        case '\t':
            fputs("\\t", stdout);
            break;
        default:
            if (byte < 0x20 || byte == 0x7F) {
                printf("\\x%02X", (unsigned)byte);
            } else {
                putchar(byte);
            }
            break;
        }
    }
    putchar('"');
    if (length < value.length) {
        fputs("...", stdout);
    }
}

/**
 * Prints a line of `dump-types` for each argument of `call` that is a rune known when the program
 * is compiled and in the ASCII range, and is given to a parameter of the type `Byte`, which makes
 * it the byte that it is without a cast: the line is for the argument, whose type is `Byte`, with
 * the note `implicit cast`, so that an editor can show the `cast(Byte)` that is not in the code.
 * `callee_call` is the call in `callee_nodes`, the program that the targets build, whose binding
 * has the procedure that is called, which for a polymorphic procedure is the specialization whose
 * parameters have the types that were deduced, or `AST_NODE_INDEX_NONE` for a call that has no copy
 * there, which `nodes` then holds.
 */
static void main_rune_arguments_print(Str source, Ast_Node const *nodes,
                                      Semantic_Binding const *bindings,
                                      Constant_Value const *constants, size_t node_count,
                                      Ast_Node_Index call, Ast_Node const *callee_nodes,
                                      Semantic_Binding const *callee_bindings,
                                      size_t callee_node_count, Ast_Node_Index callee_call) {
    // The procedure as it is written says which parameter each argument is for, and the one that
    // the call calls, which for a polymorphic procedure is its specialization without the type
    // parameters, says the types that the values are given.
    Semantic_Binding binding = bindings[call];
    if (binding.kind != SEMANTIC_BINDING_KIND_CONSTANT || binding.target >= node_count ||
        nodes[binding.target].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
        nodes[nodes[binding.target].first_child].node_type != AST_NODE_TYPE_PROCEDURE) {
        return;
    }
    Ast_Node_Index written = nodes[binding.target].first_child;
    Ast_Node const *definition_nodes = nodes;
    Ast_Node_Index procedure = written;
    if (callee_call != AST_NODE_INDEX_NONE) {
        Semantic_Binding callee = callee_bindings[callee_call];
        if (callee.kind != SEMANTIC_BINDING_KIND_CONSTANT ||
            callee.target >= callee_node_count ||
            callee_nodes[callee.target].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
            callee_nodes[callee_nodes[callee.target].first_child].node_type !=
                AST_NODE_TYPE_PROCEDURE) {
            return;
        }
        definition_nodes = callee_nodes;
        procedure = callee_nodes[callee.target].first_child;
    }

    // A type parameter that the call does not give, because it is deduced, is no argument.
    size_t parameter_count = 0;
    size_t value_count = 0;
    for (Ast_Node_Index parameter = nodes[written].first_child;
         parameter != AST_NODE_INDEX_NONE && nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER;
         parameter = nodes[parameter].next_sibling) {
        parameter_count += 1;
        if (not ast_parameter_is_type(nodes, parameter)) {
            value_count += 1;
        }
    }
    size_t argument_count = 0;
    for (Ast_Node_Index argument = nodes[call].first_child; argument != AST_NODE_INDEX_NONE;
         argument = nodes[argument].next_sibling) {
        argument_count += 1;
    }
    bool is_skipping_types = argument_count == value_count && value_count != parameter_count;

    Ast_Node_Index parameter = nodes[written].first_child;
    size_t value_index = 0;
    for (Ast_Node_Index argument = nodes[call].first_child; argument != AST_NODE_INDEX_NONE;
         argument = nodes[argument].next_sibling) {
        while (is_skipping_types && parameter != AST_NODE_INDEX_NONE &&
               ast_parameter_is_type(nodes, parameter)) {
            parameter = nodes[parameter].next_sibling;
        }
        if (parameter == AST_NODE_INDEX_NONE ||
            nodes[parameter].node_type != AST_NODE_TYPE_PARAMETER) {
            return;
        }
        bool is_type = ast_parameter_is_type(nodes, parameter);
        Ast_Node_Index written_parameter = parameter;
        parameter = nodes[parameter].next_sibling;
        if (is_type) {
            continue;
        }
        // The parameter of the same place among the values, in the procedure that is called.
        Ast_Node_Index parameter_here = definition_nodes[procedure].first_child;
        for (size_t i = 0; i < value_index && parameter_here != AST_NODE_INDEX_NONE; i += 1) {
            parameter_here = definition_nodes[parameter_here].next_sibling;
        }
        value_index += 1;
        if (callee_call == AST_NODE_INDEX_NONE) {
            parameter_here = written_parameter;
        }
        if (parameter_here == AST_NODE_INDEX_NONE ||
            definition_nodes[parameter_here].node_type != AST_NODE_TYPE_PARAMETER) {
            return;
        }

        Constant_Value constant = constants[argument];
        bool is_rune = constant.status == CONSTANT_STATUS_OK &&
                       (constant.type == CONSTANT_TYPE_RUNE ||
                        constant.type == CONSTANT_TYPE_UNTYPED_RUNE);
        if (not is_rune || constant.integer < 0 || constant.integer > 0x7F) {
            continue;
        }
        char type[32] = "";
        if (not main_type_text_write(definition_nodes, definition_nodes[parameter_here].first_child,
                                     type, sizeof(type)) ||
            strcmp(type, "Byte") != 0) {
            continue;
        }

        // The text of the argument, which is a view of the source.
        Str text = STR_EMPTY;
        if (nodes[argument].node_type == AST_NODE_TYPE_IDENTIFIER) {
            text = nodes[argument].payload.identifier.name;
        } else if (nodes[argument].node_type == AST_NODE_TYPE_RUNE_LITERAL &&
                   nodes[argument].source_offset < source.length &&
                   source.bytes[nodes[argument].source_offset] == '\'') {
            size_t start = nodes[argument].source_offset;
            size_t end = start + 1;
            while (end < source.length && source.bytes[end] != '\'' &&
                   source.bytes[end] != '\n') {
                end += source.bytes[end] == '\\' ? 2 : 1;
            }
            if (end < source.length && source.bytes[end] == '\'') {
                text = str_make(source.bytes + start, end + 1 - start);
            }
        }
        if (text.bytes != NULL) {
            main_type_row_print(source, text, "Byte", "implicit cast", STR_EMPTY, "", STR_EMPTY,
                                "");
        }
    }
}

/**
 * Writes `type` to `text`, which has room for `text_size_bytes` bytes, with the type of a map as it
 * is written in the source: specialization makes `map[Str]Int` the struct `mu.Map(Str, Int)` of the
 * library, which is not what the program says. A text that does not fit is cut.
 */
static void main_map_types_write(char const *type, char *text, size_t text_size_bytes) {
    assert(type != NULL);
    assert(text_size_bytes > 0);

    static char const prefix[] = "mu.Map(";
    size_t const prefix_length = sizeof(prefix) - 1;
    (void)snprintf(text, text_size_bytes, "%s", type);

    // Each turn rewrites the first one, so a map that is a value of a map is rewritten in a later
    // one. The text only becomes shorter, so it is rewritten where it is.
    for (char *start = strstr(text, prefix); start != NULL; start = strstr(text, prefix)) {
        char *comma = NULL;
        char *end = NULL;
        size_t depth = 0;
        for (char *at = start + prefix_length; *at != '\0' && end == NULL; at += 1) {
            if (*at == '(' || *at == '[') {
                depth += 1;
            } else if (depth > 0 && (*at == ')' || *at == ']')) {
                depth -= 1;
            } else if (depth == 0 && *at == ',') {
                comma = at;
            } else if (depth == 0 && *at == ')') {
                end = at;
            }
        }
        if (comma == NULL || end == NULL || comma[1] != ' ') {
            return;
        }
        // `mu.Map(K, V)` becomes `map[K]V`, which is moved piece by piece towards the start.
        size_t key_length = (size_t)(comma - (start + prefix_length));
        size_t value_length = (size_t)(end - (comma + 2));
        memcpy(start, "map[", 4);
        memmove(start + 4, start + prefix_length, key_length);
        start[4 + key_length] = ']';
        memmove(start + 5 + key_length, comma + 2, value_length);
        memmove(start + 5 + key_length + value_length, end + 1, strlen(end + 1) + 1);
    }
}

/**
 * Prints the line of `dump-types` for the name `name`, a view of the source, with `text` as the
 * type, see `main_run_command_print_types`. A `note` that is not empty is a sixth field, and a
 * `value` that is not empty is a seventh, after a sixth that is then empty when there is no note,
 * `doc` an eighth and a `polymorphic` signature that is not empty a ninth, with the fields before
 * them empty when there are none.
 */
static void main_type_row_print(Str source, Str name, char const *text, char const *note,
                                Str value, char const *plain_value, Str doc,
                                char const *polymorphic) {
    // The names are views of the source, so the offset of a name is where its bytes are. A member
    // after a dot is not where its node starts, which is why the node is not used.
    // A name that the compiler made up and that is not in the source has no place to show.
    if (name.bytes < source.bytes || name.bytes >= source.bytes + source.length) {
        return;
    }
    size_t name_offset = (size_t)(name.bytes - source.bytes);
    // The rows are about names that are close to each other, mostly further on in the source.
    static Str_Cursor cursor = {.offset = 0, .line = 1};
    Str_Position position = str_position_move(source, &cursor, name_offset);
    char shown[1024];
    main_map_types_write(text, shown, sizeof(shown));
    printf("%zu\t%zu\t%zu\t%.*s\t%s", position.line, position.column, name.length,
           (int)name.length, (char const *)name.bytes, shown);
    bool has_polymorphic = polymorphic[0] != '\0';
    if (note[0] != '\0' || value.bytes != NULL || plain_value[0] != '\0' || doc.bytes != NULL ||
        has_polymorphic) {
        main_map_types_write(note, shown, sizeof(shown));
        printf("\t%s", shown);
    }
    if (value.bytes != NULL) {
        printf("\t");
        main_value_print(value, MAIN_VALUE_BYTES_MAX);
    } else if (plain_value[0] != '\0') {
        printf("\t%s", plain_value);
    } else if (doc.bytes != NULL || has_polymorphic) {
        printf("\t");
    }
    if (doc.bytes != NULL) {
        printf("\t");
        main_value_print(doc, MAIN_DOC_BYTES_MAX);
    } else if (has_polymorphic) {
        printf("\t");
    }
    if (has_polymorphic) {
        main_map_types_write(polymorphic, shown, sizeof(shown));
        printf("\t%s", shown);
    }
    printf("\n");
}

/**
 * Writes the array or slice that the for statement `statement` goes over, which the iterator is an
 * element of, to `note` as it is declared, such as `people: []Person`: its name, when it is a
 * name, and its type. Only the type is written for any other expression, such as `[]Person`. The
 * note is empty for a range, whose iterator is no element, and when the type is not known.
 */
static void main_iterator_note_write(Ast_Node const *nodes, Semantic_Binding const *bindings,
                                     Constant_Value const *constants, size_t node_count,
                                     Ast_Node_Index statement, char *note,
                                     size_t note_size_bytes) {
    assert(statement < node_count);
    assert(note_size_bytes > 0);

    note[0] = '\0';
    Ast_Node_Index sequence = nodes[statement].first_child;
    if (nodes[sequence].node_type == AST_NODE_TYPE_RANGE) {
        return;
    }
    char type[256] = "";
    if (not main_expression_type_write(nodes, bindings, constants, node_count, sequence, 0, type,
                                       sizeof(type))) {
        return;
    }
    // Only a name can be said as it is, since the names are views of the source and an expression
    // is not.
    int written = 0;
    if (nodes[sequence].node_type == AST_NODE_TYPE_IDENTIFIER) {
        Str name = nodes[sequence].payload.identifier.name;
        written = snprintf(note, note_size_bytes, "%.*s: %s", (int)name.length,
                           (char const *)name.bytes, type);
    } else {
        written = snprintf(note, note_size_bytes, "%s", type);
    }
    // A note that does not fit is left out whole and not cut.
    if (written < 0 || (size_t)written >= note_size_bytes) {
        note[0] = '\0';
    }
}

/**
 * Prints the lines of `dump-types` for the fields that the struct literal `literal` gives a value,
 * each with the type of the field in the struct that the literal names. A literal without a name,
 * and a field that the struct does not have, print nothing.
 */
static void main_struct_literal_rows_print(Str source, Ast_Node const *nodes,
                                           Ast_Node_Index literal) {
    Str struct_name = nodes[literal].payload.struct_literal.name;
    if (struct_name.bytes == NULL) {
        return;
    }
    Ast_Node_Index struct_definition = main_struct_of_name(nodes, struct_name);
    if (struct_definition == AST_NODE_INDEX_NONE) {
        return;
    }
    for (Ast_Node_Index initializer = nodes[literal].first_child;
         initializer != AST_NODE_INDEX_NONE; initializer = nodes[initializer].next_sibling) {
        Str name = nodes[initializer].payload.field_initializer.name;
        Ast_Node_Index field = main_struct_field(nodes, struct_definition, name);
        char text[256] = "";
        if (field != AST_NODE_INDEX_NONE &&
            main_type_text_write(nodes, nodes[field].first_child, text, sizeof(text))) {
            main_type_row_print(source, name, text, "", STR_EMPTY, "", STR_EMPTY, "");
        }
    }
}

/**
 * Returns the signature of the built-in procedure `name`, written like the type of a procedure
 * that is defined in a program, or NULL when `name` is not one. The types of the parameters that a
 * built-in takes in more than one way are written with `|` between them, which no type of the
 * source is, and a built-in that gives two values has them between parentheses.
 */
static char const *main_built_in_signature(Str name) {
    Constant_C_Conversion const *conversion = constant_c_conversion_find(name);
    if (conversion != NULL) {
        return conversion->signature;
    }
    if (str_equals(name, STR("append"))) {
        return "proc(array: ^[dynamic]T, value: T, ...)";
    }
    if (str_equals(name, STR("last_element_of"))) {
        return "proc(elements: [N]T | [dynamic]T | []T) T";
    }
    if (str_equals(name, STR("last_index_of"))) {
        return "proc(elements: [N]T | [dynamic]T | []T) Int";
    }
    if (str_equals(name, STR("length_of"))) {
        return "proc(elements: [N]T | [dynamic]T | []T | Str | map[K]V) Int";
    }
    if (str_equals(name, STR("try_int_to_byte"))) {
        return "proc(number: Int) (Byte, Bool)";
    }
    if (str_equals(name, STR("int_to_i8"))) {
        return "proc(number: Int | I64) I8";
    }
    if (str_equals(name, STR("int_to_i16"))) {
        return "proc(number: Int | I64) I16";
    }
    if (str_equals(name, STR("int_to_i32"))) {
        return "proc(number: Int | I64) I32";
    }
    if (str_equals(name, STR("int_to_u8"))) {
        return "proc(number: Int | I64) U8";
    }
    if (str_equals(name, STR("int_to_u16"))) {
        return "proc(number: Int | I64) U16";
    }
    if (str_equals(name, STR("int_to_str"))) {
        return "proc(number: Int | I32 | I64) Str";
    }
    if (str_equals(name, STR("str_to_c_str"))) {
        return "proc(text: Str) C_Str";
    }
    if (str_equals(name, STR("try_str_to_int"))) {
        return "proc(text: Str) (Int, Bool)";
    }
    if (str_equals(name, STR("bytes_to_str"))) {
        return "proc(bytes: [N]Byte | []Byte) Str";
    }
    if (str_equals(name, STR("type_member_get_attr"))) {
        return "proc(member: member_id, attribute: attr) (values of the attribute)";
    }
    if (str_equals(name, STR("make"))) {
        return "proc(type: []T | [dynamic]T, count: Int, allocator: ^Allocator) []T | [dynamic]T";
    }
    if (str_equals(name, STR("destroy"))) {
        return "proc(elements: []T | [dynamic]T | map[K]V)";
    }
    if (str_equals(name, STR("delete_key"))) {
        return "proc(entries: ^map[K]V, key: K)";
    }
    return NULL;
}

/**
 * Prints a line for each place where a constant, a global variable, a parameter or a variable is
 * defined or used, and whose type is known: the line and the column of its name, both counted from
 * 1, the length of the name in bytes, the name, and the type as it is written in the source,
 * separated by tabs. The columns count bytes, as the other tools of the compiler do. A for
 * statement's iterator has the array or slice that it is an element of as a sixth field, and a
 * constant that is a string that `++` joined has the joined text as a seventh, and one that is a
 * number, a truth value or a rune has its value, see `main_type_row_print`. This is what an editor
 * shows when the cursor rests on a name.
 *
 * The lines are of the program as it is written, `parse_result` with `semantic_result`, and the
 * types are worked out in the program that the targets build, `specialized`, see `specialize`,
 * whose nodes have their origins in `origins`, for every node that is copied there. So the call of
 * a polymorphic procedure has the signature of the specialization that it calls, and a name that
 * is given what it returns has the type that it returns for the types of the call, which is the
 * type that is deduced. A polymorphic definition has no copy of its own, so its names have the
 * types that are written, with the type parameters. `copies` holds an `Ast_Node_Index` for each
 * node of the program as it is written, which is filled here.
 */
static void main_run_command_print_types(Str source, Parse_Result parse_result,
                                         Semantic_Result semantic_result, size_t first_node,
                                         Parse_Result specialized,
                                         Semantic_Result specialized_semantic, Array_Slice origins,
                                         Array_Slice copies) {
    assert(parse_result.status == PARSE_STATUS_OK);
    assert(semantic_result.status == SEMANTIC_STATUS_OK);
    assert(specialized_semantic.status == SEMANTIC_STATUS_OK);
    assert(origins.length == specialized.nodes.length);
    assert(copies.length >= parse_result.nodes.length);

    Ast_Node const *nodes = parse_result.nodes.elements;
    Semantic_Binding const *bindings = semantic_result.bindings.elements;
    Constant_Value const *constants = semantic_result.constants.elements;
    Ast_Node const *copy_nodes = specialized.nodes.elements;
    Semantic_Binding const *copy_bindings = specialized_semantic.bindings.elements;
    Constant_Value const *copy_constants = specialized_semantic.constants.elements;
    size_t copy_count = specialized.nodes.length;
    main_trees[0].nodes = nodes;
    main_trees[0].definitions = semantic_result.definitions;
    main_trees[1].nodes = copy_nodes;
    main_trees[1].definitions = specialized_semantic.definitions;

    // Where each node of the program as it is written is in the program that the targets build.
    Ast_Node_Index *copy_of = copies.elements;
    Ast_Node_Index const *origin_of = origins.elements;
    for (size_t i = 0; i < parse_result.nodes.length; i += 1) {
        copy_of[i] = AST_NODE_INDEX_NONE;
    }
    for (size_t i = 0; i < copy_count; i += 1) {
        if (origin_of[i] != AST_NODE_INDEX_NONE) {
            assert(origin_of[i] < parse_result.nodes.length);
            copy_of[origin_of[i]] = (Ast_Node_Index)i;
        }
    }

    // The nodes of the imported files are before the ones of the program, whose file that is
    // compiled is first.
    for (Ast_Node_Index index = (Ast_Node_Index)first_node;
         index < parse_result.nodes.length && nodes[index].file == 0; index += 1) {
        Ast_Node const *node = &nodes[index];
        if (node->node_type == AST_NODE_TYPE_CALL) {
            main_rune_arguments_print(source, nodes, bindings, constants, parse_result.nodes.length,
                                      index, copy_nodes, copy_bindings, copy_count,
                                      copy_of[index]);
        }
        Str name = STR_EMPTY;
        Ast_Node_Index target = AST_NODE_INDEX_NONE;
        // The enum that a member belongs to, for the names whose type is that.
        Ast_Node_Index enum_definition = AST_NODE_INDEX_NONE;
        // The expression whose type is the type of the name, for a field that is read.
        Ast_Node_Index expression = AST_NODE_INDEX_NONE;
        // The type that the name is given as it is, for a field that is defined.
        Ast_Node_Index type_node = AST_NODE_INDEX_NONE;
        switch (node->node_type) {
        case AST_NODE_TYPE_CONSTANT_DEFINITION:
            name = node->payload.constant_definition.name;
            target = index;
            break;
        case AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION:
            name = node->payload.global_variable_definition.name;
            target = index;
            break;
        case AST_NODE_TYPE_PARAMETER:
            name = node->payload.parameter.name;
            target = index;
            break;
        case AST_NODE_TYPE_FOR_STATEMENT:
            // The iterator is a variable that the statement defines.
            name = node->payload.for_statement.name;
            target = index;
            break;
        case AST_NODE_TYPE_VARIABLE_DEFINITION:
            name = node->payload.variable_definition.name;
            target = index;
            break;
        case AST_NODE_TYPE_IDENTIFIER:
        case AST_NODE_TYPE_CALL:
            name = node->node_type == AST_NODE_TYPE_IDENTIFIER ? node->payload.identifier.name
                                                               : node->payload.call.name;
            // A built-in procedure and a jump have no definition to take the type from.
            if (bindings[index].kind != SEMANTIC_BINDING_KIND_NONE &&
                bindings[index].kind != SEMANTIC_BINDING_KIND_JUMP_TARGET) {
                target = bindings[index].target;
            }
            break;
        case AST_NODE_TYPE_ATTRIBUTE_USE:
            // An attribute of a field is a use of the attribute that is defined.
            name = node->payload.attribute.name;
            if (bindings[index].kind == SEMANTIC_BINDING_KIND_CONSTANT) {
                target = bindings[index].target;
            }
            break;
        case AST_NODE_TYPE_ENUM_MEMBER:
            // The type of a member is its enum. It has no definition to take it from, so the
            // enum is the one that is the target.
            name = node->payload.enum_member.name;
            enum_definition = main_enum_of_member(nodes, index);
            break;
        case AST_NODE_TYPE_ENUM_LITERAL:
            name = node->payload.enum_literal.name;
            enum_definition = main_enum_of_member_name(nodes, parse_result.nodes.length, name);
            break;
        case AST_NODE_TYPE_FIELD_ACCESS:
            name = node->payload.field_access.name;
            enum_definition = main_enum_of_access(nodes, bindings, index);
            if (enum_definition == AST_NODE_INDEX_NONE) {
                expression = index;
            }
            break;
        case AST_NODE_TYPE_FIELD:
            // The type of a field is its first child. A field that is a struct of its own has no
            // type that can be written.
            name = node->payload.field.name;
            type_node = node->first_child;
            break;
        case AST_NODE_TYPE_STRUCT_LITERAL:
            // The fields that are given a value have the type that the field of the struct has,
            // which a literal without the name of its struct does not tell. The struct of a
            // polymorphic struct with its types is a specialization, which only the program that
            // the targets build has.
            if (copy_of[index] != AST_NODE_INDEX_NONE) {
                main_struct_literal_rows_print(source, copy_nodes, copy_of[index]);
            } else {
                main_struct_literal_rows_print(source, nodes, index);
            }
            continue;
        default:
            break;
        }
        // The name `_` takes the place of a value that is not wanted, and is no variable.
        if (name.bytes == NULL || (name.length == 1 && name.bytes[0] == '_')) {
            continue;
        }

        // A call of a built-in procedure shows its signature, which no definition has.
        char const *built_in = NULL;
        if (node->node_type == AST_NODE_TYPE_CALL &&
            bindings[index].kind == SEMANTIC_BINDING_KIND_NONE) {
            built_in = main_built_in_signature(name);
        }

        char text[256] = "";
        if (built_in != NULL) {
            if (not main_text_write(text, sizeof(text), str_make(built_in, strlen(built_in)))) {
                continue;
            }
        } else if (target != AST_NODE_INDEX_NONE &&
                   nodes[target].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
                   (nodes[nodes[target].first_child].node_type == AST_NODE_TYPE_STRUCT_TYPE ||
                    nodes[nodes[target].first_child].node_type == AST_NODE_TYPE_ENUM_TYPE)) {
            // A struct and an enum are types, which have no type of a value to show, so the hover
            // says what kind of type it is, with the documentation of it below.
            Ast_Node const *type = &nodes[nodes[target].first_child];
            int written = snprintf(text, sizeof(text), "%s", "struct");
            if (type->node_type == AST_NODE_TYPE_ENUM_TYPE) {
                written = snprintf(text, sizeof(text), "enum %.*s",
                                   (int)type->payload.enum_type.value_type.length,
                                   type->payload.enum_type.value_type.bytes);
            }
            if (written < 0 || (size_t)written >= sizeof(text)) {
                continue;
            }
        } else if (enum_definition != AST_NODE_INDEX_NONE) {
            if (not main_text_write(text, sizeof(text),
                                    nodes[enum_definition].payload.constant_definition.name)) {
                continue;
            }
        } else {
            // The type is worked out in the program that the targets build when the node is in it,
            // see above, and else in the program as it is written.
            Ast_Node const *type_nodes = nodes;
            Semantic_Binding const *type_bindings = bindings;
            Constant_Value const *type_constants = constants;
            size_t type_node_count = parse_result.nodes.length;
            Ast_Node_Index type_target = target;
            Ast_Node_Index type_expression = expression;
            Ast_Node_Index type_written = type_node;
            Ast_Node_Index copy = copy_of[index];
            if (copy != AST_NODE_INDEX_NONE) {
                type_nodes = copy_nodes;
                type_bindings = copy_bindings;
                type_constants = copy_constants;
                type_node_count = copy_count;
                if (expression != AST_NODE_INDEX_NONE) {
                    type_expression = copy;
                }
                if (type_node != AST_NODE_INDEX_NONE) {
                    type_written = copy_nodes[copy].first_child;
                }
                // A definition is its own target, and a use of a name or a call has the target of
                // its copy, which is a specialization for the call of a polymorphic procedure.
                if (target == index) {
                    type_target = copy;
                } else if (target != AST_NODE_INDEX_NONE) {
                    type_target = copy_bindings[copy].target;
                }
            }
            bool is_known = false;
            if (type_written != AST_NODE_INDEX_NONE) {
                is_known = main_type_text_write(type_nodes, type_written, text, sizeof(text));
            } else if (type_expression != AST_NODE_INDEX_NONE) {
                is_known = main_expression_type_write(type_nodes, type_bindings, type_constants,
                                                      type_node_count, type_expression, 0, text,
                                                      sizeof(text));
            } else if (type_target != AST_NODE_INDEX_NONE) {
                is_known = main_definition_type_write(type_nodes, type_bindings, type_constants,
                                                      type_node_count, type_target, 0, text,
                                                      sizeof(text));
            }
            if (not is_known) {
                continue;
            }
        }
        // The iterator of a for statement says what it is an element of, which is worked out where
        // its type is.
        char note[256] = "";
        if (target != AST_NODE_INDEX_NONE &&
            nodes[target].node_type == AST_NODE_TYPE_FOR_STATEMENT) {
            if (copy_of[target] != AST_NODE_INDEX_NONE) {
                main_iterator_note_write(copy_nodes, copy_bindings, copy_constants, copy_count,
                                         copy_of[target], note, sizeof(note));
            } else {
                main_iterator_note_write(nodes, bindings, constants, parse_result.nodes.length,
                                         target, note, sizeof(note));
            }
        }
        // A constant that is a string that `++` joined shows the text that it joined.
        Str value = main_concatenated_value(nodes, constants, parse_result.nodes.length, target);
        // A constant that is a number, a truth value or a rune shows the value that was worked out.
        char plain_value[64] = "";
        if (value.bytes == NULL) {
            (void)main_constant_value_write(nodes, bindings, constants, parse_result.nodes.length,
                                            target, plain_value, sizeof(plain_value));
        }
        // The documentation comment above the definition of the name, which is the description of
        // the item that is defined, where it is defined and where it is used.
        Ast_Node_Index doc_node = AST_NODE_INDEX_NONE;
        if (target != AST_NODE_INDEX_NONE &&
            (nodes[target].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION ||
             nodes[target].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION)) {
            doc_node = target;
        } else if (node->node_type == AST_NODE_TYPE_FIELD ||
                   node->node_type == AST_NODE_TYPE_ENUM_MEMBER) {
            doc_node = index;
        } else if (enum_definition != AST_NODE_INDEX_NONE) {
            // A use of a member of an enum has the documentation of the member that is defined.
            for (Ast_Node_Index member = nodes[nodes[enum_definition].first_child].first_child;
                 member != AST_NODE_INDEX_NONE; member = nodes[member].next_sibling) {
                if (nodes[member].node_type == AST_NODE_TYPE_ENUM_MEMBER &&
                    str_equals(nodes[member].payload.enum_member.name, name)) {
                    doc_node = member;
                }
            }
        }
        char doc_text[MAIN_DOC_BYTES_MAX + 1];
        Str doc = STR_EMPTY;
        if (doc_node != AST_NODE_INDEX_NONE) {
            // The nodes of an imported file have their offsets in the source of that file.
            Str doc_source = source;
            if (nodes[doc_node].file != 0) {
                assert(main_packages != NULL);
                doc_source = packages_file(main_packages, nodes[doc_node].file)->source;
            }
            doc = main_doc_comment_write(doc_source, nodes[doc_node].source_offset, doc_text,
                                         sizeof(doc_text));
        }
        // A call of a polymorphic procedure has the signature of its specialization as its
        // type, and the signature of the procedure as it is written, with its type parameters.
        char polymorphic[256] = "";
        if (node->node_type == AST_NODE_TYPE_CALL && target != AST_NODE_INDEX_NONE &&
            bindings[index].kind == SEMANTIC_BINDING_KIND_CONSTANT &&
            ast_definition_is_polymorphic(nodes, target) &&
            not main_procedure_text_write(nodes, nodes[target].first_child, polymorphic,
                                          sizeof(polymorphic))) {
            polymorphic[0] = '\0';
        }
        main_type_row_print(source, name, text, note, value, plain_value, doc, polymorphic);
    }
}

/**
 * Builds the parsed and analyzed program for the target of `command`, and writes it to the output
 * file. Returns the exit code, which is 0 on success. The text is formatted from the binary module
 * rather than written from the syntax tree, so that it always shows exactly what `wasm` writes.
 */
static int32_t main_run_command_build(Command command, Buffers const *buffers, Str source,
                                      Parse_Result parse_result, Semantic_Result semantic_result) {
    assert(command.mode == COMMAND_MODE_BUILD);
    assert(command.output_path != NULL);
    assert(parse_result.status == PARSE_STATUS_OK);
    assert(semantic_result.status == SEMANTIC_STATUS_OK);

    if (command.target == COMMAND_TARGET_X64_WIN32) {
        return main_run_command_build_x64(command, buffers, source, parse_result,
                                          semantic_result);
    }

    char const *path = command.source_path;
    Wasm_Build_Result build_result =
        wasm_build(parse_result.nodes, semantic_result.bindings, semantic_result.constants,
                   semantic_result.definitions, parse_result.root, buffers->node_entries,
                   buffers->output);
    if (build_result.status != WASM_BUILD_STATUS_OK) {
        if (build_result.status == WASM_BUILD_STATUS_CALL_ARGUMENT_COUNT_MISMATCH) {
            Specialize_Call call;
            specialize_call_describe(parse_result.nodes, semantic_result, build_result.subject,
                                     &call);
            report_call_count_error(&command.reporter, path, source, build_result.subject, &call);
        } else if (build_result.status == WASM_BUILD_STATUS_RESULT_COUNT_MISMATCH) {
            Specialize_Call call;
            specialize_results_describe(parse_result.nodes, semantic_result, command.written_nodes,
                                        build_result.subject,
                                        &call);
            report_result_count_error(&command.reporter, path, source, build_result.subject,
                                      &call);
        } else if (build_result.status == WASM_BUILD_STATUS_STRUCT_FIELD_MISSING) {
            Specialize_Fields fields;
            specialize_fields_describe(parse_result.nodes, command.written_nodes,
                                       build_result.missing, &fields);
            report_fields_error(&command.reporter, ERROR_CODE_WASM_STRUCT_FIELD_MISSING, path,
                                source, build_result.subject, &fields);
        } else {
            report_wasm_error(&command.reporter, path, source, build_result);
        }
        return 1;
    }

    Array_Slice output = build_result.bytes;
    switch (command.target) {
    case COMMAND_TARGET_NONE:
    case COMMAND_TARGET_X64_WIN32:
        assert(false);
        return 1;
    case COMMAND_TARGET_WASM:
        break;
    case COMMAND_TARGET_WAT: {
        Wasm_Text_Result text_result = wasm_text_format(build_result.bytes, buffers->output_text);
        if (text_result.status != WASM_TEXT_STATUS_OK) {
            report_wasm_text_error(&command.reporter, path, text_result);
            return 1;
        }
        // The text is the filled start of the text buffer, which is writable, unlike the `Str`.
        output = array_slice_make(buffers->output_text.elements, text_result.text.length);
        break;
    }
    }

    if (not main_run_command_write_file(command.output_path, output)) {
        report_general(&command.reporter, ERROR_CODE_OUTPUT_UNWRITABLE, command.output_path, 0);
        return 1;
    }
    return 0;
}

/**
 * Builds the parsed and analyzed program for Windows on x64. A build writes the executable file to
 * the output file, a dump-asm prints its assembly, and a run writes it to a temporary file and runs
 * it, and its exit code is the exit code of the compiler. Returns the exit code, which is 0 on
 * success.
 */
static int32_t main_run_command_build_x64(Command command, Buffers const *buffers, Str source,
                                          Parse_Result parse_result,
                                          Semantic_Result semantic_result) {
    assert(command.target == COMMAND_TARGET_X64_WIN32);
    assert(parse_result.status == PARSE_STATUS_OK);
    assert(semantic_result.status == SEMANTIC_STATUS_OK);

    char const *path = command.effective_path;

    // The debug information names the source files by their absolute paths, which is how a
    // debugger finds them whatever directory it runs in.
    X64_Debug_File files[PACKAGE_FILE_COUNT_MAX + 1];
    X64_Debug debug = {
        .files = files,
        .file_count = 0,
        .row_buffer = buffers->debug_rows,
    };
    if (command.is_debug) {
        assert(main_packages != NULL);
        // The paths are one after the other in the buffer of the paths.
        size_t used = 0;
        for (size_t i = 0; i <= main_packages->file_count; i += 1) {
            char const *file_path = path;
            Str file_source = source;
            if (i > 0) {
                file_path = packages_file(main_packages, i)->path;
                file_source = packages_file(main_packages, i)->source;
            }
            Str absolute = process_path_absolute(
                file_path, array_slice_make((char *)buffers->source_path.elements + used,
                                            buffers->source_path.length - used));
            if (absolute.bytes == NULL) {
                report_general(&command.reporter, ERROR_CODE_PATH_ABSOLUTE_UNKNOWN, file_path, 0);
                return 1;
            }
            // On a system that cannot make a path absolute, the path itself is what is named, and
            // it is not in the buffer.
            if (absolute.bytes == (char *)buffers->source_path.elements + used) {
                used += absolute.length + 1;
            }
            files[i] = (X64_Debug_File){.path = absolute, .source = file_source};
            debug.file_count += 1;
        }
    }
    X64_Debug const *build_debug = NULL;
    if (command.is_debug) {
        build_debug = &debug;
    }
    X64_Build_Result build_result =
        x64_build(parse_result.nodes, semantic_result.bindings, semantic_result.constants,
                  semantic_result.definitions, parse_result.root, buffers->layouts, buffers->output, buffers->symbols,
                  buffers->x64_constants, buffers->node_entries, build_debug);
    if (build_result.status != X64_BUILD_STATUS_OK) {
        if (build_result.status == X64_BUILD_STATUS_CALL_ARGUMENT_COUNT_MISMATCH) {
            Specialize_Call call;
            specialize_call_describe(parse_result.nodes, semantic_result, build_result.subject,
                                     &call);
            report_call_count_error(&command.reporter, path, source, build_result.subject, &call);
        } else if (build_result.status == X64_BUILD_STATUS_RESULT_COUNT_MISMATCH) {
            Specialize_Call call;
            specialize_results_describe(parse_result.nodes, semantic_result, command.written_nodes,
                                        build_result.subject,
                                        &call);
            report_result_count_error(&command.reporter, path, source, build_result.subject,
                                      &call);
        } else if (build_result.status == X64_BUILD_STATUS_STRUCT_FIELD_MISSING) {
            Specialize_Fields fields;
            specialize_fields_describe(parse_result.nodes, command.written_nodes,
                                       build_result.missing, &fields);
            report_fields_error(&command.reporter, ERROR_CODE_X64_STRUCT_FIELD_MISSING, path,
                                source, build_result.subject, &fields);
        } else {
            report_x64_error(&command.reporter, path, source, build_result);
        }
        return 1;
    }

    if (command.mode == COMMAND_MODE_DUMP_ASM) {
        // The assembly is formatted from the executable file rather than written from the syntax
        // tree, so that it always shows exactly what the build wrote.
        X64_Text_Result text_result = x64_text_format(build_result.bytes, build_result.symbols,
                                                      buffers->labels, buffers->output_text);
        if (text_result.status != X64_TEXT_STATUS_OK) {
            report_x64_text_error(&command.reporter, path, text_result);
            return 1;
        }
        if (fwrite(text_result.text.bytes, sizeof(byte), text_result.text.length, stdout) !=
            text_result.text.length) {
            report_general(&command.reporter, ERROR_CODE_ASSEMBLY_WRITE_FAILED, path, 0);
            return 1;
        }
        return 0;
    }

    if (command.mode == COMMAND_MODE_BUILD) {
        if (not main_run_command_write_file(command.output_path, build_result.bytes)) {
            report_general(&command.reporter, ERROR_CODE_OUTPUT_UNWRITABLE, command.output_path, 0);
            return 1;
        }
        return 0;
    }

    assert(command.mode == COMMAND_MODE_RUN);
    // The program writes through the C library, which buffers, and the compiler may too.
    (void)fflush(stdout);
    Process_Result process_result =
        process_run_executable(build_result.bytes, command.arguments, command.argument_count);
    switch (process_result.status) {
    case PROCESS_STATUS_FILE_FAILED:
        report_general(&command.reporter, ERROR_CODE_PROGRAM_FILE_FAILED, path, 0);
        return 1;
    case PROCESS_STATUS_OK:
        return process_result.exit_code;
    case PROCESS_STATUS_START_FAILED:
        report_general(&command.reporter, ERROR_CODE_PROGRAM_START_FAILED, path, 0);
        return 1;
    case PROCESS_STATUS_ARGUMENTS_TOO_LONG:
        report_general(&command.reporter, ERROR_CODE_PROGRAM_ARGUMENTS_TOO_LONG, path, 0);
        return 1;
    case PROCESS_STATUS_UNSUPPORTED:
        report_general(&command.reporter, ERROR_CODE_RUN_UNSUPPORTED, path, 0);
        return 1;
    }

    assert(false);
    return 1;
}

/**
 * Reads the whole file into `buffer`, and returns its content as a view of the buffer. Returns
 * an empty `Str` (`bytes == NULL`) when the file cannot be opened or read, or does not fit.
 */
static Str main_run_command_read_file(char const *path, Array_Slice buffer) {
    assert(path != NULL);
    assert(buffer.elements != NULL);

    // Binary mode so that Windows does not translate line endings and shift offsets.
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return STR_EMPTY;
    }

    size_t size_bytes = fread(buffer.elements, sizeof(byte), buffer.length, file);
    bool is_read_error = ferror(file) != 0;
    // Reading one more byte after a full buffer tells "exactly full" apart from "too large".
    bool is_at_end = fgetc(file) == EOF;
    bool is_close_error = fclose(file) != 0;

    if (is_read_error || is_close_error || not is_at_end) {
        return STR_EMPTY;
    }

    assert(size_bytes <= buffer.length);
    return str_make(buffer.elements, size_bytes);
}

/**
 * Writes `bytes`, which holds `byte` elements, to a new file at `path`. Returns false when the
 * file cannot be written completely.
 */
static bool main_run_command_write_file(char const *path, Array_Slice bytes) {
    assert(path != NULL);
    assert(bytes.elements != NULL);

    // Binary mode so that Windows does not turn the byte 0x0A into a line ending.
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return false;
    }

    size_t written = fwrite(bytes.elements, sizeof(byte), bytes.length, file);
    bool is_close_error = fclose(file) != 0;

    return written == bytes.length && not is_close_error;
}

/**
 * Prints one token per line, for the dump-ast mode.
 */
static void main_run_command_print_tokens(Array_Slice tokens) {
    assert(tokens.elements != NULL);
    assert(tokens.length >= 1);

    Token const *token_elements = tokens.elements;
    for (size_t i = 0; i < tokens.length; i += 1) {
        Token token = token_elements[i];

        switch (token.kind) {
        case TOKEN_KIND_AMPERSAND_TILDE:
            printf("AMPERSAND_TILDE\n");
            break;
        case TOKEN_KIND_ARROW:
            printf("ARROW\n");
            break;
        case TOKEN_KIND_AMPERSAND:
            printf("AMPERSAND\n");
            break;
        case TOKEN_KIND_ASTERISK:
            printf("ASTERISK\n");
            break;
        case TOKEN_KIND_ASTERISK_EQUALS:
            printf("ASTERISK_EQUALS\n");
            break;
        case TOKEN_KIND_BRACE_LEFT:
            printf("BRACE_LEFT\n");
            break;
        case TOKEN_KIND_BRACE_RIGHT:
            printf("BRACE_RIGHT\n");
            break;
        case TOKEN_KIND_BRACKET_LEFT:
            printf("BRACKET_LEFT\n");
            break;
        case TOKEN_KIND_BRACKET_RIGHT:
            printf("BRACKET_RIGHT\n");
            break;
        case TOKEN_KIND_CARET:
            printf("CARET\n");
            break;
        case TOKEN_KIND_COMMA:
            printf("COMMA\n");
            break;
        case TOKEN_KIND_DOT:
            printf("DOT\n");
            break;
        case TOKEN_KIND_DOT_DOT:
            printf("DOT_DOT\n");
            break;
        case TOKEN_KIND_COMMENT:
            printf("COMMENT %.*s\n", (int)token.payload.comment.text.length,
                   token.payload.comment.text.bytes);
            break;
        case TOKEN_KIND_DOCUMENTATION_COMMENT:
            printf("DOCUMENTATION_COMMENT %.*s\n", (int)token.payload.comment.text.length,
                   token.payload.comment.text.bytes);
            break;
        case TOKEN_KIND_ELLIPSIS:
            printf("ELLIPSIS\n");
            break;
        case TOKEN_KIND_END:
            printf("END\n");
            break;
        case TOKEN_KIND_EQUALS:
            printf("EQUALS\n");
            break;
        case TOKEN_KIND_EQUALS_EQUALS:
            printf("EQUALS_EQUALS\n");
            break;
        case TOKEN_KIND_GREATER:
            printf("GREATER\n");
            break;
        case TOKEN_KIND_FLOAT_LITERAL:
            printf("FLOAT_LITERAL %.17g\n", token.payload.float_literal.value);
            break;
        case TOKEN_KIND_GREATER_EQUALS:
            printf("GREATER_EQUALS\n");
            break;
        case TOKEN_KIND_HASH:
            printf("HASH\n");
            break;
        case TOKEN_KIND_IDENTIFIER:
            // The cast is needed because `%.*s` takes an `int` precision.
            printf("IDENTIFIER %.*s\n", (int)token.payload.identifier.text.length,
                   token.payload.identifier.text.bytes);
            break;
        case TOKEN_KIND_INDENTATION:
            printf("INDENTATION %" PRIu32 "\n", token.payload.indentation.level);
            break;
        case TOKEN_KIND_INTEGER_LITERAL:
            printf("INTEGER_LITERAL %" PRId64 "\n", token.payload.integer_literal.value);
            break;
        case TOKEN_KIND_KEYWORD_ATTR:
            printf("KEYWORD_ATTR\n");
            break;
        case TOKEN_KIND_KEYWORD_BREAK:
            printf("KEYWORD_BREAK\n");
            break;
        case TOKEN_KIND_KEYWORD_CASE:
            printf("KEYWORD_CASE\n");
            break;
        case TOKEN_KIND_KEYWORD_CAST:
            printf("KEYWORD_CAST\n");
            break;
        case TOKEN_KIND_KEYWORD_CONST:
            printf("KEYWORD_CONST\n");
            break;
        case TOKEN_KIND_KEYWORD_CONTEXT:
            printf("KEYWORD_CONTEXT\n");
            break;
        case TOKEN_KIND_KEYWORD_CONTINUE:
            printf("KEYWORD_CONTINUE\n");
            break;
        case TOKEN_KIND_KEYWORD_DEFER:
            printf("KEYWORD_DEFER\n");
            break;
        case TOKEN_KIND_KEYWORD_DYNAMIC:
            printf("KEYWORD_DYNAMIC\n");
            break;
        case TOKEN_KIND_KEYWORD_ELSE:
            printf("KEYWORD_ELSE\n");
            break;
        case TOKEN_KIND_KEYWORD_ENUM:
            printf("KEYWORD_ENUM\n");
            break;
        case TOKEN_KIND_KEYWORD_FALSE:
            printf("KEYWORD_FALSE\n");
            break;
        case TOKEN_KIND_KEYWORD_AND:
            printf("KEYWORD_AND\n");
            break;
        case TOKEN_KIND_KEYWORD_FOR:
            printf("KEYWORD_FOR\n");
            break;
        case TOKEN_KIND_KEYWORD_FOREIGN:
            printf("KEYWORD_FOREIGN\n");
            break;
        case TOKEN_KIND_KEYWORD_IF:
            printf("KEYWORD_IF\n");
            break;
        case TOKEN_KIND_KEYWORD_IMPORT:
            printf("KEYWORD_IMPORT\n");
            break;
        case TOKEN_KIND_KEYWORD_IN:
            printf("KEYWORD_IN\n");
            break;
        case TOKEN_KIND_KEYWORD_MATCH:
            printf("KEYWORD_MATCH\n");
            break;
        case TOKEN_KIND_KEYWORD_MAP:
            printf("KEYWORD_MAP\n");
            break;
        case TOKEN_KIND_KEYWORD_NIL:
            printf("KEYWORD_NIL\n");
            break;
        case TOKEN_KIND_KEYWORD_NOT:
            printf("KEYWORD_NOT\n");
            break;
        case TOKEN_KIND_KEYWORD_OR:
            printf("KEYWORD_OR\n");
            break;
        case TOKEN_KIND_KEYWORD_PACKAGE:
            printf("KEYWORD_PACKAGE\n");
            break;
        case TOKEN_KIND_KEYWORD_PROC:
            printf("KEYWORD_PROC\n");
            break;
        case TOKEN_KIND_KEYWORD_RETURN:
            printf("KEYWORD_RETURN\n");
            break;
        case TOKEN_KIND_KEYWORD_STRUCT:
            printf("KEYWORD_STRUCT\n");
            break;
        case TOKEN_KIND_KEYWORD_TRANSMUTE:
            printf("KEYWORD_TRANSMUTE\n");
            break;
        case TOKEN_KIND_KEYWORD_TRUE:
            printf("KEYWORD_TRUE\n");
            break;
        case TOKEN_KIND_KEYWORD_TYPE_ID:
            printf("KEYWORD_TYPE_ID\n");
            break;
        case TOKEN_KIND_KEYWORD_TYPE_INFO_OF:
            printf("KEYWORD_TYPE_INFO_OF\n");
            break;
        case TOKEN_KIND_KEYWORD_TYPE_OF:
            printf("KEYWORD_TYPE_OF\n");
            break;
        case TOKEN_KIND_KEYWORD_UNION:
            printf("KEYWORD_UNION\n");
            break;
        case TOKEN_KIND_LABEL:
            printf("LABEL %.*s\n", (int)token.payload.identifier.text.length,
                   token.payload.identifier.text.bytes);
            break;
        case TOKEN_KIND_LESS:
            printf("LESS\n");
            break;
        case TOKEN_KIND_LESS_EQUALS:
            printf("LESS_EQUALS\n");
            break;
        case TOKEN_KIND_MINUS:
            printf("MINUS\n");
            break;
        case TOKEN_KIND_MINUS_EQUALS:
            printf("MINUS_EQUALS\n");
            break;
        case TOKEN_KIND_NOT_EQUALS:
            printf("NOT_EQUALS\n");
            break;
        case TOKEN_KIND_PARENTHESIS_LEFT:
            printf("PARENTHESIS_LEFT\n");
            break;
        case TOKEN_KIND_PARENTHESIS_RIGHT:
            printf("PARENTHESIS_RIGHT\n");
            break;
        case TOKEN_KIND_AT:
            printf("AT\n");
            break;
        case TOKEN_KIND_PIPE:
            printf("PIPE\n");
            break;
        case TOKEN_KIND_PLUS:
            printf("PLUS\n");
            break;
        case TOKEN_KIND_PLUS_EQUALS:
            printf("PLUS_EQUALS\n");
            break;
        case TOKEN_KIND_PLUS_PLUS:
            printf("PLUS_PLUS\n");
            break;
        case TOKEN_KIND_RANGE_EXCLUSIVE:
            printf("RANGE_EXCLUSIVE\n");
            break;
        case TOKEN_KIND_RANGE_INCLUSIVE:
            printf("RANGE_INCLUSIVE\n");
            break;
        case TOKEN_KIND_SLASH:
            printf("SLASH\n");
            break;
        case TOKEN_KIND_PERCENT:
            printf("PERCENT\n");
            break;
        case TOKEN_KIND_PERCENT_PERCENT:
            printf("PERCENT_PERCENT\n");
            break;
        case TOKEN_KIND_SHIFT_LEFT:
            printf("SHIFT_LEFT\n");
            break;
        case TOKEN_KIND_SHIFT_RIGHT:
            printf("SHIFT_RIGHT\n");
            break;
        case TOKEN_KIND_SLASH_EQUALS:
            printf("SLASH_EQUALS\n");
            break;
        case TOKEN_KIND_RUNE_LITERAL:
            printf("RUNE_LITERAL U+%04" PRIX32 "\n", token.payload.rune_literal.value);
            break;
        case TOKEN_KIND_STRING_LITERAL:
            printf("STRING_LITERAL \"%.*s\"\n", (int)token.payload.string_literal.text.length,
                   token.payload.string_literal.text.bytes);
            break;
        case TOKEN_KIND_TYPE_PARAMETER:
            printf("TYPE_PARAMETER %.*s\n", (int)token.payload.identifier.text.length,
                   token.payload.identifier.text.bytes);
            break;
        case TOKEN_KIND_TILDE:
            printf("TILDE\n");
            break;
        case TOKEN_KIND_TYPE_SEPARATOR:
            printf("TYPE_SEPARATOR\n");
            break;
        }
    }
}
