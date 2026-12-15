#include <assert.h>
#include <iso646.h>
#include <stdbool.h>

#include <mialu/parser.h>
#include <mialu/tokenizer.h>

// The indentation level of a line that is not indented. Definitions at this level are the
// top-level ones, and their bodies are one level deeper.
static uint32_t const INDENTATION_LEVEL_TOP = 0;

/**
 * A block that is open while the lines of a procedure body are parsed: the node that the
 * statements of the block are appended to, which is the procedure for the body of the procedure,
 * and the indentation level of the lines of the block.
 */
typedef struct {
    Ast_Node_Index node;
    uint32_t level;
} Parse_Block;

// Alphabetical, because nothing depends on the order.
typedef enum {
    /**
     * The fields below a `case` of a union match.
     * They become fields of the struct that the union match is in.
     */
    PARSE_STRUCT_FRAME_KIND_CASE,
    /**
     * The fields of a struct, and its union matches.
     */
    PARSE_STRUCT_FRAME_KIND_STRUCT,
    /**
     * The cases below `union match kind ->`.
     */
    PARSE_STRUCT_FRAME_KIND_UNION,
} Parse_Struct_Frame_Kind;

/**
 * A part of a struct definition that is open while its lines are parsed, which is a struct, a union
 * match or a case of one. The lines of a frame are indented to its `level`. `node` is the struct
 * that the fields are appended to: for a union match and for its cases that is the struct that the
 * union match is in, because the fields of the cases are fields of that struct. `discriminant` and
 * `member` are the name of the field that is matched and the member of the case, for the frames
 * that are inside a union match. `item_count` is how many fields (or cases, for a union match)
 * the frame has had, because each one needs at least one.
 */
typedef struct {
    Str discriminant;
    Str member;
    Ast_Node_Index node;
    size_t item_count;
    uint32_t level;
    Parse_Struct_Frame_Kind kind;
} Parse_Struct_Frame;

enum {
    /**
     * The most values that a call can return and that one definition can name, see
     * `parse_results_definition`.
     */
    PARSE_RESULT_COUNT_MAX = 8,
};

enum {
    /**
     * The most libraries of the system that a program can import, each with its own name.
     */
    PARSE_SYSTEM_LIBRARY_MAX = 16,
    // How many attributes one field of a struct can have.
    PARSE_FIELD_ATTRIBUTE_COUNT_MAX = 16,
};

enum {
    /**
     * The most parentheses that can be open at once in an expression, which is far more than a
     * person reads, and bounds the recursion that they need.
     */
    PARSE_PARENTHESIS_DEPTH_MAX = 32,
};

/**
 * The state shared by the parsing functions. A parsing function returns the index of the node it
 * made, or `AST_NODE_INDEX_NONE` after it recorded an error here, and its caller then returns
 * `AST_NODE_INDEX_NONE` too without recording anything more. So only the first error is kept.
 */
typedef struct {
    Token const *tokens;
    Ast_Node *nodes;
    Str expected;
    // The procedure whose body is being parsed, which is where a `return` gets what it returns.
    Ast_Node_Index procedure;
    // How many array literals and struct literals are open, which are inside each other because
    // their elements and fields are expressions. It is bounded by `AST_BLOCK_DEPTH_MAX`, so that
    // the recursion that this needs cannot go on without end.
    size_t literal_depth;
    // How many lists of type arguments are open, as in `Stack(Pair(Int))`, which are inside each
    // other because an argument is a type. It is bounded like `literal_depth`.
    size_t type_argument_depth;
    // The first of the statements that give the last map literal its entries, linked by their next
    // siblings, which `parse_procedure_body` puts after its definition, or `AST_NODE_INDEX_NONE`.
    Ast_Node_Index map_entry_first;
    // How many parentheses that group an expression are open, see `PARSE_PARENTHESIS_DEPTH_MAX`.
    size_t parenthesis_depth;
    // Whether `type_info_of` was parsed, which makes the module get the types of the information,
    // see `parse_reflection_types_append`.
    bool has_type_info;
    // Whether the parameters of a foreign procedure are being parsed: the procedure types in them
    // are the ones of C, which have no context, see `parse_procedure_type`.
    bool is_foreign_signature;
    // The libraries of the system that `import foreign name "text"` gave a name to so far: the
    // names, and the texts between the quotes, which the procedures of a `foreign name ->` block
    // take. They view the source text.
    Str system_aliases[PARSE_SYSTEM_LIBRARY_MAX];
    Str system_libraries[PARSE_SYSTEM_LIBRARY_MAX];
    size_t system_library_count;
    size_t token_count;
    size_t token_index;
    size_t node_count;
    size_t node_count_max;
    size_t error_token_index;
    Parse_Status status;
} Parser;

static Ast_Node_Index parse_array_literal       (Parser *parser);
static Ast_Node_Index parse_assignment          (Parser *parser);
static bool           parse_attributes          (Parser *parser, Ast_Node_Index definition);
static Ast_Node_Index parse_attribute_type      (Parser *parser);
static Ast_Node_Index parse_attribute_use       (Parser *parser);
static bool           parse_block_close         (Parser *parser, Ast_Node_Index block);
static Ast_Node_Index parse_block_open          (Parser *parser, Ast_Node_Index statement);
static Ast_Node_Index parse_branch              (Parser *parser, Ast_Node_Index statement);
static Ast_Node_Index parse_defer_statement     (Parser *parser, Ast_Node_Index parent);
static Ast_Node_Index parse_definition          (Parser *parser);
static Ast_Node_Index parse_enum_type           (Parser *parser, uint32_t indentation_level);
static bool           parse_foreign_block       (Parser *parser, Ast_Node_Index module);
static bool           parse_foreign_calling_convention(Parser *parser);
static Ast_Node_Index parse_foreign_import      (Parser *parser);
static Ast_Node_Index parse_import_statement    (Parser *parser);
static Ast_Foreign_Target parse_foreign_target_expect(Parser *parser, Str *name);
static Ast_Node_Index parse_else_branch         (Parser *parser, Ast_Node_Index parent);
static Ast_Node_Index parse_if_statement        (Parser *parser, Ast_Node_Index parent);
static Ast_Node_Index parse_bool_literal        (Parser *parser);
static Ast_Node_Index parse_operand             (Parser *parser);
static Ast_Node_Index parse_operand_value       (Parser *parser);
static Ast_Node_Index parse_call                (Parser *parser);
static Ast_Node_Index parse_call_statement      (Parser *parser);
static Ast_Node_Index parse_comparison          (Parser *parser);
static Ast_Node_Index parse_conjunction         (Parser *parser);
static Ast_Node_Index parse_disjunction         (Parser *parser);
static Ast_Node_Index parse_expression          (Parser *parser);
static Ast_Node_Index parse_negation            (Parser *parser);
static Ast_Node_Index parse_sum                 (Parser *parser);
static Ast_Node_Index parse_fail                (Parser *parser, Str expected);
static Ast_Node_Index parse_for_statement       (Parser *parser, Ast_Node_Index parent);
static Ast_Node_Index parse_global_variable_definition(Parser *parser);
static Ast_Node_Index parse_group               (Parser *parser);
static bool           parse_typed_constant_is_next(Parser const *parser);
static Ast_Node_Index parse_jump_statement      (Parser *parser);
static bool           parse_line_has_range      (Parser const *parser);
static Ast_Node_Index parse_scope_statement     (Parser *parser, Ast_Node_Index parent);
static Ast_Node_Index parse_identifier          (Parser *parser);
static Ast_Node_Index parse_integer_literal     (Parser *parser);
static Ast_Node_Index parse_float_literal       (Parser *parser);
static Ast_Node_Index parse_rune_literal        (Parser *parser);
static Ast_Node_Index parse_negative_number_literal(Parser *parser);
static Ast_Node_Index parse_procedure_group(Parser *parser);
static bool           parse_line_end_expect     (Parser *parser);
static bool           parse_match_case          (Parser *parser, Ast_Node_Index match);
static Ast_Node_Index parse_match_statement     (Parser *parser, Ast_Node_Index parent);
static Ast_Node_Index parse_module              (Parser *parser);
static bool           parse_package_definition  (Parser *parser, Ast_Node_Index module);
static void           parse_node_append_child   (Parser *parser, Ast_Node_Index parent,
                                                 Ast_Node_Index child);
static Ast_Node_Index parse_node_make           (Parser *parser, Ast_Node_Type node_type);
static Ast_Node_Index parse_parameter           (Parser *parser);
static Ast_Node_Index parse_procedure           (Parser *parser, uint32_t indentation_level,
                                                 bool is_foreign, Ast_Foreign_Target target,
                                                 Str library);
static bool           parse_procedure_body     (Parser *parser, Ast_Node_Index procedure,
                                                 uint32_t indentation_level);
static bool           parse_procedure_return_type(Parser *parser, Ast_Node_Index procedure);
static bool           parse_procedure_parameters(Parser *parser, Ast_Node_Index procedure);
static bool           parse_context_types_append(Parser *parser, Ast_Node_Index module);
static bool           parse_vector_types_append (Parser *parser, Ast_Node_Index module);
static bool           parse_vector_components   (Parser *parser, Ast_Node_Index literal,
                                                 size_t dimension);
static Ast_Node_Index parse_context_argument_make(Parser *parser);
static bool parse_link_name_argument(Parser *parser, Str *link_name);
static bool parse_procedure_attributes(Parser *parser, uint32_t *attributes, Str *link_name);
static Ast_Node_Index parse_context_parameter_make(Parser *parser);
static Ast_Node_Index parse_context_pointer_type_make(Parser *parser);
static bool           parse_reflection_types_append(Parser *parser, Ast_Node_Index module);
static Ast_Node_Index parse_return_statement    (Parser *parser);
static Ast_Node_Index parse_statement           (Parser *parser);
static Ast_Node_Index parse_string_literal      (Parser *parser);
static void           parse_skip_indentation    (Parser *parser);
static Ast_Node_Index parse_struct_literal      (Parser *parser);
static Str            parse_source_byte         (Parser const *parser, size_t token_index);
static bool           parse_map_parts           (Parser *parser, Ast_Node_Index parent,
                                                 char const **end);
static Ast_Node_Index parse_map_type            (Parser *parser);
static bool           parse_map_literal         (Parser *parser, Ast_Node_Index definition,
                                                 Str name);
static bool           parse_allocator_literal_complete(Parser *parser, Ast_Node_Index literal);
static bool           parse_allocator_procedure_type_append(Parser *parser, Ast_Node_Index field,
                                                            bool is_allocate);
static Ast_Node_Index parse_type_node_append    (Parser *parser, Ast_Node_Index parent,
                                                 bool is_slice);
static bool           parse_type_name_append    (Parser *parser, Ast_Node_Index parent, Str name);
static bool           parse_struct_literal_is_polymorphic(Parser const *parser);
static Ast_Node_Index parse_struct_type         (Parser *parser, uint32_t indentation_level,
                                                 Ast_Node_Index *type_parameters,
                                                 size_t *type_parameter_count);
static Str            parse_struct_type_frame_expected(Parse_Struct_Frame_Kind kind);
static Parse_Struct_Frame parse_struct_type_union_line(Parser *parser,
                                                 Parse_Struct_Frame const *parent);
static bool           parse_struct_type_union_tag(Parser *parser, Ast_Node_Index field,
                                                 Parse_Struct_Frame const *frame);
static Ast_Node_Index parse_subscripts          (Parser *parser, Ast_Node_Index operand);
static Ast_Node_Index parse_term                (Parser *parser);
static Ast_Node_Index parse_type_info_of        (Parser *parser);
static Ast_Node_Index parse_type_of             (Parser *parser);
static void           parse_token_advance       (Parser *parser);
static Token const *  parse_token_current       (Parser const *parser);
static bool           parse_token_expect        (Parser *parser, Token_Kind token_kind,
                                                 Str expected);
static Ast_Node_Index parse_type                (Parser *parser, Str expected);
static bool           parse_type_arguments      (Parser *parser, Ast_Node_Index type_name,
                                                 Token const *name);
static Ast_Node_Index parse_type_name           (Parser *parser, Str expected,
                                                 bool is_procedure_allowed);
static Ast_Node_Index parse_procedure_type      (Parser *parser);
static Ast_Node_Index parse_range_or_expression (Parser *parser);
static Ast_Node_Index parse_variable_definition (Parser *parser);
static Ast_Node_Index parse_results_definition  (Parser *parser);

Parse_Result parse(Array_Slice tokens, Array_Slice node_buffer) {
    return parse_at(tokens, node_buffer, 0);
}

Parse_Result parse_at(Array_Slice tokens, Array_Slice node_buffer, size_t node_start) {
    assert(tokens.elements != NULL);
    assert(node_buffer.elements != NULL);
    assert(tokens.length >= 1);
    assert(node_start <= node_buffer.length);

    Token const *token_elements = tokens.elements;
    assert(token_elements[tokens.length - 1].kind == TOKEN_KIND_END);

    Parser parser = {
        .tokens = token_elements,
        .nodes = node_buffer.elements,
        .expected = STR(""),
        .literal_depth = 0,
        .type_argument_depth = 0,
        .map_entry_first = AST_NODE_INDEX_NONE,
        .parenthesis_depth = 0,
        .has_type_info = false,
        .is_foreign_signature = false,
        .procedure = AST_NODE_INDEX_NONE,
        .system_aliases = {{0}},
        .system_libraries = {{0}},
        .system_library_count = 0,
        .token_count = tokens.length,
        .token_index = 0,
        .node_count = node_start,
        .node_count_max = node_buffer.length,
        .error_token_index = 0,
        .status = PARSE_STATUS_OK,
    };

    Ast_Node_Index root = parse_module(&parser);

    // The root exists exactly when parsing succeeded.
    assert((root == AST_NODE_INDEX_NONE) == (parser.status != PARSE_STATUS_OK));
    assert(parser.node_count <= node_buffer.length);
    return (Parse_Result){
        .nodes = array_slice_make(node_buffer.elements, parser.node_count),
        .expected = parser.expected,
        .error_token_index = parser.error_token_index,
        .root = root,
        .status = parser.status,
    };
}

static Ast_Node_Index parse_module(Parser *parser) {
    assert(parser->token_index == 0);
    assert(parser->status == PARSE_STATUS_OK);

    Ast_Node_Index module = parse_node_make(parser, AST_NODE_TYPE_MODULE);
    if (module == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    if (not parse_package_definition(parser, module)) {
        return AST_NODE_INDEX_NONE;
    }

    // Every definition consumes at least its indentation token, and the last token, `END`, is
    // never consumed. So there are fewer definitions than tokens, which bounds the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (parse_token_current(parser)->kind == TOKEN_KIND_END) {
            break;
        }

        // A `foreign` block declares several procedures at once, so it appends them itself. The
        // token after the indentation tells it from any other definition.
        if (parse_token_current(parser)->kind == TOKEN_KIND_INDENTATION &&
            parser->token_index + 1 < parser->token_count &&
            parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_KEYWORD_FOREIGN) {
            if (not parse_foreign_block(parser, module)) {
                return AST_NODE_INDEX_NONE;
            }
            continue;
        }

        Ast_Node_Index definition = parse_definition(parser);
        if (definition == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, module, definition);
    }

    assert(parse_token_current(parser)->kind == TOKEN_KIND_END);
    if (parser->has_type_info && not parse_reflection_types_append(parser, module)) {
        return AST_NODE_INDEX_NONE;
    }
    if (not parse_context_types_append(parser, module)) {
        return AST_NODE_INDEX_NONE;
    }
    return module;
}

/**
 * Appends the definitions of the types that `type_info_of` gives information in to `module`, as if
 * the program had them at its end:
 *
 *     Enum_Member_Type_Info :: struct ->
 *         name: Str
 *         value: Int
 *
 * They are made only when the program uses `type_info_of`, so that other programs have the same
 * tree as before. They are ordinary structs from here on, so the analysis and the target need no
 * special case for the elements of `members`. Their names and fields are views of string literals
 * and not of the source, so an error about them, which only a program that defines the same name
 * can cause, has no place in the source. Returns false after it recorded an error.
 */
static bool parse_reflection_types_append(Parser *parser, Ast_Node_Index module) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(module < parser->node_count);

    Ast_Node_Index definition = parse_node_make(parser, AST_NODE_TYPE_CONSTANT_DEFINITION);
    if (definition == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[definition].payload.constant_definition.name = ast_reflection_type_name();
    parse_node_append_child(parser, module, definition);

    Ast_Node_Index struct_type = parse_node_make(parser, AST_NODE_TYPE_STRUCT_TYPE);
    if (struct_type == AST_NODE_INDEX_NONE) {
        return false;
    }
    parse_node_append_child(parser, definition, struct_type);

    Str const field_names[] = {STR("name"), STR("value")};
    Str const field_types[] = {STR("Str"), STR("Int")};
    for (size_t i = 0; i < 2; i += 1) {
        Ast_Node_Index field = parse_node_make(parser, AST_NODE_TYPE_FIELD);
        if (field == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[field].payload.field.name = field_names[i];
        parse_node_append_child(parser, struct_type, field);

        Ast_Node_Index type_name = parse_node_make(parser, AST_NODE_TYPE_TYPE_NAME);
        if (type_name == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[type_name].payload.type_name.name = field_types[i];
        parse_node_append_child(parser, field, type_name);
    }

    return true;
}

/**
 * Appends the definitions of the types of the hidden context to `module`, as if the program had
 * them at its end:
 *
 *     Allocator :: struct ->
 *         allocate: ^proc(^Allocator, Int) ([]Byte, Bool)
 *         deallocate: ^proc(^Allocator, []Byte)
 *
 *     Arena_Allocator :: struct ->
 *         allocator: Allocator
 *         memory: []Byte
 *         used: Int
 *
 *     General_Purpose_Allocator :: struct ->
 *         allocator: Allocator
 *         allocation_count: Int
 *
 *     Context :: struct ->
 *         allocator: ^Allocator
 *
 * Every allocator starts with an `Allocator`, so that a pointer to it is a pointer to an
 * `Allocator`, whose procedures know what it is.
 *
 * Every procedure besides the foreign ones has a parameter `context` of the type `^Context`, see
 * `parse_context_parameter_make`, so every program needs them, and they are built in: no import
 * brings them. Like the types of `type_info_of` they are ordinary structs from here on, whose names
 * and fields are views of string literals, and the file that is put together after this one keeps
 * only the first of them, see `packages_merge`. Returns false after it recorded an error.
 */
static bool parse_context_types_append(Parser *parser, Ast_Node_Index module) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(module < parser->node_count);

    // The fields of a struct, in the order of the source: the name of the field, and the way that
    // its type is written. 0 is a type name, 1 a pointer to one, 2 a slice of one, 3 the type of
    // `allocate` and 4 the type of `deallocate`.
    struct Field {
        Str name;
        Str type_name;
        int kind;
    };
    static struct Field const ALLOCATOR_FIELDS[] = {
        {{"allocate", 8}, {"Byte", 4}, 3},
        {{"deallocate", 10}, {"Byte", 4}, 4},
    };
    static struct Field const ARENA_FIELDS[] = {
        {{"allocator", 9}, {"Allocator", 9}, 0},
        {{"memory", 6}, {"Byte", 4}, 2},
        {{"used", 4}, {"Int", 3}, 0},
    };
    static struct Field const GENERAL_FIELDS[] = {
        {{"allocator", 9}, {"Allocator", 9}, 0},
        {{"allocation_count", 16}, {"Int", 3}, 0},
    };
    static struct Field const CONTEXT_FIELDS[] = {
        {{"allocator", 9}, {"Allocator", 9}, 1},
    };
    Str const names[] = {ast_allocator_type_name(), ast_arena_allocator_type_name(),
                         ast_general_purpose_allocator_type_name(), ast_context_type_name()};
    struct Field const *const fields[] = {ALLOCATOR_FIELDS, ARENA_FIELDS, GENERAL_FIELDS,
                                          CONTEXT_FIELDS};
    size_t const field_counts[] = {2, 3, 2, 1};

    for (size_t definition_index = 0; definition_index < 4; definition_index += 1) {
        Ast_Node_Index definition = parse_node_make(parser, AST_NODE_TYPE_CONSTANT_DEFINITION);
        if (definition == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[definition].payload.constant_definition.name = names[definition_index];
        parse_node_append_child(parser, module, definition);

        Ast_Node_Index struct_type = parse_node_make(parser, AST_NODE_TYPE_STRUCT_TYPE);
        if (struct_type == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, definition, struct_type);

        for (size_t i = 0; i < field_counts[definition_index]; i += 1) {
            struct Field const *source = &fields[definition_index][i];
            Ast_Node_Index field = parse_node_make(parser, AST_NODE_TYPE_FIELD);
            if (field == AST_NODE_INDEX_NONE) {
                return false;
            }
            parser->nodes[field].payload.field.name = source->name;
            parse_node_append_child(parser, struct_type, field);

            if (source->kind >= 3) {
                if (not parse_allocator_procedure_type_append(parser, field, source->kind == 3)) {
                    return false;
                }
                continue;
            }
            Ast_Node_Index parent = field;
            if (source->kind != 0) {
                parent = parse_type_node_append(parser, field, source->kind == 2);
                if (parent == AST_NODE_INDEX_NONE) {
                    return false;
                }
            }
            if (not parse_type_name_append(parser, parent, source->type_name)) {
                return false;
            }
        }
    }

    return parse_vector_types_append(parser, module);
}

/**
 * Appends the definitions of the vector types, `Vec2`, `Vec3` and `Vec4`, to `module`. Each is a
 * struct with an `F64` for each component, so that a vector is a value: it is copied when it is
 * assigned, passed or returned, and laid out as a C struct of doubles. Returns false after it
 * recorded an error.
 */
static bool parse_vector_types_append(Parser *parser, Ast_Node_Index module) {
    for (size_t dimension = AST_VECTOR_DIMENSION_MIN; dimension <= AST_VECTOR_DIMENSION_MAX;
         dimension += 1) {
        Ast_Node_Index definition = parse_node_make(parser, AST_NODE_TYPE_CONSTANT_DEFINITION);
        if (definition == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[definition].payload.constant_definition.name =
            ast_vector_type_name(dimension);
        parse_node_append_child(parser, module, definition);

        Ast_Node_Index struct_type = parse_node_make(parser, AST_NODE_TYPE_STRUCT_TYPE);
        if (struct_type == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, definition, struct_type);

        for (size_t i = 0; i < dimension; i += 1) {
            Ast_Node_Index field = parse_node_make(parser, AST_NODE_TYPE_FIELD);
            if (field == AST_NODE_INDEX_NONE) {
                return false;
            }
            parser->nodes[field].payload.field.name = ast_vector_field_name(i);
            parse_node_append_child(parser, struct_type, field);
            if (not parse_type_name_append(parser, field, STR("F64"))) {
                return false;
            }
        }
    }

    return true;
}

/**
 * Parses the components of a vector literal, `Vec3 { 1.0, 2.0, 3.0 }`, from after the brace up to
 * the closing brace, which is not consumed. Each becomes the initializer of its component, and
 * there are as many as the vector has. Returns false after it recorded an error.
 */
static bool parse_vector_components(Parser *parser, Ast_Node_Index literal, size_t dimension) {
    size_t count = 0;
    // Every component consumes a token, so there are fewer of them than tokens.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind == TOKEN_KIND_BRACE_RIGHT) {
            break;
        }
        if (count == dimension) {
            parse_fail(parser, STR("'}', as the vector has no more components"));
            return false;
        }
        Ast_Node_Index initializer = parse_node_make(parser, AST_NODE_TYPE_FIELD_INITIALIZER);
        if (initializer == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[initializer].payload.field_initializer.name = ast_vector_field_name(count);
        parse_node_append_child(parser, literal, initializer);
        Ast_Node_Index value = parse_expression(parser);
        if (value == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, initializer, value);
        count += 1;

        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }
    // A literal of no components has all of them zero, as an empty struct literal does.
    if (count > 0 && count < dimension) {
        parse_skip_indentation(parser);
        parse_fail(parser, STR("a value for every component of the vector"));
        return false;
    }
    return true;
}

/**
 * Appends a pointer type, or the type of an array slice with `is_slice`, to `parent`, and returns
 * it, or `AST_NODE_INDEX_NONE` after it recorded an error.
 */
static Ast_Node_Index parse_type_node_append(Parser *parser, Ast_Node_Index parent,
                                             bool is_slice) {
    Ast_Node_Index node = parse_node_make(parser, is_slice ? AST_NODE_TYPE_ARRAY_TYPE
                                                           : AST_NODE_TYPE_POINTER_TYPE);
    if (node == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    if (is_slice) {
        parser->nodes[node].payload.array_type.length = 0;
        parser->nodes[node].payload.array_type.length_kind = AST_ARRAY_LENGTH_OMITTED;
    }
    parse_node_append_child(parser, parent, node);
    return node;
}

/**
 * Appends the type name `name` to `parent`. Returns false after it recorded an error.
 */
static bool parse_type_name_append(Parser *parser, Ast_Node_Index parent, Str name) {
    Ast_Node_Index node = parse_node_make(parser, AST_NODE_TYPE_TYPE_NAME);
    if (node == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[node].payload.type_name.name = name;
    parse_node_append_child(parser, parent, node);
    return true;
}

/**
 * Appends to `field` the type `^proc(^Allocator, Int) ([]Byte, Bool)` with `is_allocate`, and
 * `^proc(^Allocator, []Byte)` without it, as `parse_procedure_type` makes them, with the context
 * first. Returns false after it recorded an error.
 */
static bool parse_allocator_procedure_type_append(Parser *parser, Ast_Node_Index field,
                                                  bool is_allocate) {
    Ast_Node_Index pointer = parse_type_node_append(parser, field, false);
    if (pointer == AST_NODE_INDEX_NONE) {
        return false;
    }
    Ast_Node_Index procedure = parse_node_make(parser, AST_NODE_TYPE_PROCEDURE_TYPE);
    if (procedure == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[procedure].payload.procedure.return_type =
        is_allocate ? STR("([]Byte, Bool)") : STR("proc");
    parse_node_append_child(parser, pointer, procedure);

    Ast_Node_Index context = parse_context_pointer_type_make(parser);
    if (context == AST_NODE_INDEX_NONE) {
        return false;
    }
    parse_node_append_child(parser, procedure, context);
    Ast_Node_Index self = parse_type_node_append(parser, procedure, false);
    if (self == AST_NODE_INDEX_NONE ||
        not parse_type_name_append(parser, self, ast_allocator_type_name())) {
        return false;
    }
    if (is_allocate) {
        return parse_type_name_append(parser, procedure, STR("Int"));
    }
    Ast_Node_Index slice = parse_type_node_append(parser, procedure, true);
    return slice != AST_NODE_INDEX_NONE && parse_type_name_append(parser, slice, STR("Byte"));
}

/**
 * Makes the type `^Context`: a pointer type, whose child is the name of the type of the hidden
 * context. The name is a view of a string literal, so it is not in the source. Returns
 * `AST_NODE_INDEX_NONE` after it recorded an error.
 */
static Ast_Node_Index parse_context_pointer_type_make(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    Ast_Node_Index pointer = parse_node_make(parser, AST_NODE_TYPE_POINTER_TYPE);
    if (pointer == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    Ast_Node_Index type_name = parse_node_make(parser, AST_NODE_TYPE_TYPE_NAME);
    if (type_name == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[type_name].payload.type_name.name = ast_context_type_name();
    parse_node_append_child(parser, pointer, type_name);
    return pointer;
}

/**
 * Makes the hidden first parameter of a procedure, `context: ^Context`. Its name is the keyword
 * `context`, so no parameter of the source can have it, and the use of the keyword in the body is
 * the use of this parameter. Returns `AST_NODE_INDEX_NONE` after it recorded an error.
 */
static Ast_Node_Index parse_context_parameter_make(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    Ast_Node_Index parameter = parse_node_make(parser, AST_NODE_TYPE_PARAMETER);
    if (parameter == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[parameter].payload.parameter.name = ast_context_name();
    Ast_Node_Index type = parse_context_pointer_type_make(parser);
    if (type == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, parameter, type);
    return parameter;
}

/**
 * Makes the hidden first argument of a call, the use of the name `context`, which is the context of
 * the procedure that makes the call. The analysis takes it out again of a call of a procedure that
 * has no context, see `ast_call_hidden_context_take`. Returns `AST_NODE_INDEX_NONE` after it
 * recorded an error.
 */
static Ast_Node_Index parse_context_argument_make(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    Ast_Node_Index argument = parse_node_make(parser, AST_NODE_TYPE_IDENTIFIER);
    if (argument == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[argument].payload.identifier.name = ast_context_name();
    parser->nodes[argument].result_count = AST_CONTEXT_ARGUMENT_MARK;
    return argument;
}

/**
 * Returns whether the definition whose name is the current token is a typed constant,
 * `name : Type : value`: a single `:` after the name, and another one later on the line, before
 * any `=`. A global variable has an `=` after its type, `name : Type = value`, and a type has no
 * `:` in it, so the second `:` tells them apart. The tokens are only looked at, not consumed.
 */
static bool parse_typed_constant_is_next(Parser const *parser) {
    assert(parser->token_index < parser->token_count);
    assert(parser->tokens[parser->token_index].kind == TOKEN_KIND_IDENTIFIER);

    size_t index = parser->token_index + 1;
    if (index + 1 >= parser->token_count ||
        parser->tokens[index].kind != TOKEN_KIND_TYPE_SEPARATOR ||
        parser->tokens[index + 1].kind == TOKEN_KIND_TYPE_SEPARATOR) {
        return false;
    }
    // The line ends at the next indentation token, and the tokens end with `END`, which bound the
    // search.
    for (index += 1; index < parser->token_count; index += 1) {
        Token_Kind kind = parser->tokens[index].kind;
        if (kind == TOKEN_KIND_TYPE_SEPARATOR) {
            return true;
        }
        if (kind == TOKEN_KIND_EQUALS || kind == TOKEN_KIND_INDENTATION ||
            kind == TOKEN_KIND_END) {
            return false;
        }
    }
    return false;
}

static Ast_Node_Index parse_definition(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->node_count <= parser->node_count_max);

    // Expect definitions to be at the top level.
    Token const *indentation = parse_token_current(parser);
    if (indentation->kind != TOKEN_KIND_INDENTATION) {
        return parse_fail(parser, STR("the start of a line"));
    }
    if (indentation->payload.indentation.level != INDENTATION_LEVEL_TOP) {
        return parse_fail(parser, STR("no indentation"));
    }
    parse_token_advance(parser);

    // `import foreign js "name"` and `import "mu:filesystem"` are not definitions: they have no
    // name of their own.
    if (parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_IMPORT) {
        if (parser->token_index + 1 < parser->token_count &&
            parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_STRING_LITERAL) {
            return parse_import_statement(parser);
        }
        return parse_foreign_import(parser);
    }

    // Expect a definition to start with an identifier.
    Token const *name = parse_token_current(parser);
    if (name->kind != TOKEN_KIND_IDENTIFIER) {
        return parse_fail(parser, STR("a name"));
    }

    // A constant has `::` after its name, which is two separator tokens, or a type between the two,
    // `name : Type : value`. Anything else is a global variable, which has an attribute list, a
    // single `:` or both after its name. The last token is `END`, which is neither, so a name at
    // the end of the file is not a constant, and the global variable it starts reports what it
    // expected.
    bool is_constant = parser->token_index + 2 < parser->token_count &&
                       parser->tokens[parser->token_index + 1].kind ==
                           TOKEN_KIND_TYPE_SEPARATOR &&
                       parser->tokens[parser->token_index + 2].kind ==
                           TOKEN_KIND_TYPE_SEPARATOR;
    bool is_typed_constant = parse_typed_constant_is_next(parser);
    if (not is_constant && not is_typed_constant) {
        return parse_global_variable_definition(parser);
    }

    Ast_Node_Index definition = parse_node_make(parser, AST_NODE_TYPE_CONSTANT_DEFINITION);
    if (definition == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[definition].payload.constant_definition.name = name->payload.identifier.text;
    parse_token_advance(parser);

    // `::` is two separator tokens, one after the other, and a typed constant has its type between
    // them. The type is kept aside until the value is appended, because the value is the first
    // child of every constant.
    if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, STR("'::'"))) {
        return AST_NODE_INDEX_NONE;
    }
    Ast_Node_Index type = AST_NODE_INDEX_NONE;
    if (is_typed_constant) {
        type = parse_type(parser, STR("a type name"));
        if (type == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
    }
    if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, STR("':'"))) {
        return AST_NODE_INDEX_NONE;
    }

    // The value is a procedure, a struct, an enum or else an expression, such as a number, a
    // string or the member of an enum, which the analysis checks is known when the program is
    // compiled. Only an expression can have a type.
    Token_Kind next = parse_token_current(parser)->kind;
    Ast_Node_Index value = AST_NODE_INDEX_NONE;
    // The type parameters of a polymorphic struct, which are children of the definition after the
    // struct, see `AST_NODE_TYPE_CONSTANT_DEFINITION`.
    Ast_Node_Index type_parameters[AST_STRUCT_TYPE_PARAMETER_COUNT_MAX];
    size_t type_parameter_count = 0;
    if (not is_typed_constant && next == TOKEN_KIND_KEYWORD_STRUCT) {
        // Like a procedure, a struct ends with its body.
        value = parse_struct_type(parser, INDENTATION_LEVEL_TOP, type_parameters,
                                  &type_parameter_count);
    } else if (not is_typed_constant && next == TOKEN_KIND_KEYWORD_ENUM) {
        // An enum ends with its members.
        value = parse_enum_type(parser, INDENTATION_LEVEL_TOP);
    } else if (not is_typed_constant && next == TOKEN_KIND_KEYWORD_ATTR) {
        value = parse_attribute_type(parser);
    } else if (not is_typed_constant && next == TOKEN_KIND_KEYWORD_PROC &&
               parser->token_index + 1 < parser->token_count &&
               parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_BRACE_LEFT) {
        value = parse_procedure_group(parser);
    } else if (not is_typed_constant && next == TOKEN_KIND_KEYWORD_PROC) {
        value = parse_procedure(parser, INDENTATION_LEVEL_TOP, false, AST_FOREIGN_TARGET_JS,
                                STR_EMPTY);
    } else {
        value = parse_expression(parser);
        // A procedure ends with its body, but an expression is one line, so its end is checked
        // here.
        if (value != AST_NODE_INDEX_NONE && not parse_line_end_expect(parser)) {
            return AST_NODE_INDEX_NONE;
        }
    }
    if (value == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, definition, value);
    if (type != AST_NODE_INDEX_NONE) {
        parse_node_append_child(parser, definition, type);
    }
    for (size_t i = 0; i < type_parameter_count; i += 1) {
        parse_node_append_child(parser, definition, type_parameters[i]);
    }

    assert(parser->nodes[definition].first_child == value);
    return definition;
}

/**
 * Parses `proc { first, second }`, a procedure group: the names of its members between braces,
 * separated by commas. They can be on lines of their own, and a comma can come after the last one.
 * The current token is `proc`.
 */
static Ast_Node_Index parse_procedure_group(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_PROC);

    parse_token_advance(parser);
    Ast_Node_Index group = parse_node_make(parser, AST_NODE_TYPE_PROCEDURE_GROUP);
    if (group == AST_NODE_INDEX_NONE ||
        not parse_token_expect(parser, TOKEN_KIND_BRACE_LEFT, STR("'{'"))) {
        return AST_NODE_INDEX_NONE;
    }

    // Each member consumes at least its name, so there are fewer members than tokens.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind == TOKEN_KIND_BRACE_RIGHT &&
            parser->nodes[group].first_child != AST_NODE_INDEX_NONE) {
            break;
        }
        Ast_Node_Index member = parse_identifier(parser);
        if (member == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, group, member);
        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }

    if (not parse_token_expect(parser, TOKEN_KIND_BRACE_RIGHT, STR("',' or '}'")) ||
        not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }
    return group;
}

/**
 * Parses `attr(name: Str, count: Int)`, which defines an attribute, with the parameters that its
 * uses give arguments to, which can be none, as in `attr()`. It is one line. Which types the
 * parameters can have is for the analysis to tell. The current token is `attr`.
 */
static Ast_Node_Index parse_attribute_type(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_ATTR);

    parse_token_advance(parser);
    Ast_Node_Index attribute = parse_node_make(parser, AST_NODE_TYPE_ATTRIBUTE_TYPE);
    if (attribute == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'(' after 'attr'")) ||
        not parse_procedure_parameters(parser, attribute) ||
        not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("',' or ')'")) ||
        not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }
    return attribute;
}

/**
 * Parses one attribute of the list of a field of a struct: `(name)` or `(name(arguments))`, where
 * the name can have the name of a package before it, which is one token by now. Returns the node
 * of the use, which the caller appends to the field. The current token is the first `(`.
 */
static Ast_Node_Index parse_attribute_use(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'(' after '#'"))) {
        return AST_NODE_INDEX_NONE;
    }
    Token const *name = parse_token_current(parser);
    if (name->kind != TOKEN_KIND_IDENTIFIER) {
        return parse_fail(parser, STR("an attribute name"));
    }
    Ast_Node_Index attribute = parse_node_make(parser, AST_NODE_TYPE_ATTRIBUTE_USE);
    if (attribute == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[attribute].payload.attribute.name = name->payload.identifier.text;
    parse_token_advance(parser);

    if (parse_token_current(parser)->kind != TOKEN_KIND_PARENTHESIS_LEFT) {
        if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("'(' or ')'"))) {
            return AST_NODE_INDEX_NONE;
        }
        return attribute;
    }
    parse_token_advance(parser);
    // Every argument consumes a token, so there are fewer arguments than tokens, which bounds the
    // loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (parse_token_current(parser)->kind == TOKEN_KIND_PARENTHESIS_RIGHT) {
            break;
        }
        Ast_Node_Index argument = parse_expression(parser);
        if (argument == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, attribute, argument);
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("',' or ')'")) ||
        not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"))) {
        return AST_NODE_INDEX_NONE;
    }
    return attribute;
}

/**
 * Parses the enum `enum Int ->`, with the name of the type of the numbers of its members, and the
 * members, which are the lines below it, indented one level deeper than the line of the
 * definition, each one a name. The enum must have a member. The current token is `enum`, and
 * `indentation_level` is the level of the line it is on.
 */
static Ast_Node_Index parse_enum_type(Parser *parser, uint32_t indentation_level) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_ENUM);
    assert(indentation_level < UINT32_MAX);

    parse_token_advance(parser);
    Ast_Node_Index root = parse_node_make(parser, AST_NODE_TYPE_ENUM_TYPE);
    if (root == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    // The type of the numbers is always written, so that it is not a surprise what they are.
    Token const *value_type = parse_token_current(parser);
    if (value_type->kind != TOKEN_KIND_IDENTIFIER) {
        return parse_fail(parser, STR("the type of the members after 'enum', such as 'Int'"));
    }
    parser->nodes[root].payload.enum_type.value_type = value_type->payload.identifier.text;
    parse_token_advance(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_ARROW, STR("'->'")) ||
        not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }

    // Each member consumes at least its indentation token, so there are fewer members than
    // tokens, which bounds the loop. It stops at the first line that is not a member.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token const *line_start = parse_token_current(parser);
        if (line_start->kind != TOKEN_KIND_INDENTATION ||
            line_start->payload.indentation.level <= INDENTATION_LEVEL_TOP) {
            break;
        }
        if (line_start->payload.indentation.level != indentation_level + 1) {
            return parse_fail(parser, STR("a member that is indented one level"));
        }
        parse_token_advance(parser);

        Token const *member_name = parse_token_current(parser);
        if (member_name->kind != TOKEN_KIND_IDENTIFIER) {
            return parse_fail(parser, STR("a member name"));
        }
        Ast_Node_Index member = parse_node_make(parser, AST_NODE_TYPE_ENUM_MEMBER);
        if (member == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[member].payload.enum_member.name = member_name->payload.identifier.text;
        parse_token_advance(parser);
        parse_node_append_child(parser, root, member);
        if (not parse_line_end_expect(parser)) {
            return AST_NODE_INDEX_NONE;
        }
    }

    if (parser->nodes[root].first_child == AST_NODE_INDEX_NONE) {
        return parse_fail(parser, STR("a member"));
    }
    return root;
}

/**
 * Parses `package name`, which every source file starts with, comments aside, and keeps the name
 * in the payload of `module`. It has no node of its own, as it is not a definition.
 */
static bool parse_package_definition(Parser *parser, Ast_Node_Index module) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->nodes[module].node_type == AST_NODE_TYPE_MODULE);

    Token const *indentation = parse_token_current(parser);
    if (indentation->kind != TOKEN_KIND_INDENTATION ||
        indentation->payload.indentation.level != INDENTATION_LEVEL_TOP ||
        parser->token_index + 1 >= parser->token_count ||
        parser->tokens[parser->token_index + 1].kind != TOKEN_KIND_KEYWORD_PACKAGE) {
        (void)parse_fail(parser, STR("the package definition, `package name`, to start the source"));
        return false;
    }
    parse_token_advance(parser);
    parse_token_advance(parser);

    Token const *name = parse_token_current(parser);
    if (name->kind != TOKEN_KIND_IDENTIFIER) {
        (void)parse_fail(parser, STR("the name of the package"));
        return false;
    }
    parser->nodes[module].payload.module.package_name = name->payload.identifier.text;
    parse_token_advance(parser);

    return parse_line_end_expect(parser);
}

/**
 * Parses `import "mu:filesystem"`, which brings in the definitions of the source file that the text
 * names, see `AST_NODE_TYPE_IMPORT`. The current token is `import`, and the one after it is the
 * string. Which file it is, and what is in it, is for the stage that puts the files together.
 */
static Ast_Node_Index parse_import_statement(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_IMPORT);

    Ast_Node_Index import = parse_node_make(parser, AST_NODE_TYPE_IMPORT);
    if (import == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_token_advance(parser);

    Str text = parse_token_current(parser)->payload.string_literal.text;
    assert(text.length <= UINT32_MAX);
    parser->nodes[import].payload.import_statement.path_bytes = text.bytes;
    parser->nodes[import].payload.import_statement.path_length = (uint32_t)text.length;
    parse_token_advance(parser);

    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }
    return import;
}

/**
 * Parses `import foreign js "name"`, `import foreign libc` or `import foreign name "library"`, the
 * last of which gives a name to a library of the system, such as `system:Kernel32.lib`. The current
 * token is `import`. The
 * node has the target in its payload, and the name between the quotes for `js`. `libc` is the C
 * library of the platform, so it has no name to give, and the node keeps the word itself.
 */
static Ast_Node_Index parse_foreign_import(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_IMPORT);

    Ast_Node_Index import = parse_node_make(parser, AST_NODE_TYPE_FOREIGN_IMPORT);
    if (import == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_token_advance(parser);

    if (not parse_token_expect(parser, TOKEN_KIND_KEYWORD_FOREIGN, STR("'foreign'"))) {
        return AST_NODE_INDEX_NONE;
    }
    Token const *target_token = parse_token_current(parser);
    Str alias = STR_EMPTY;
    Ast_Foreign_Target target = parse_foreign_target_expect(parser, &alias);
    if (parser->status != PARSE_STATUS_OK) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[import].payload.foreign_import.target = target;

    // The length of a name fits in 32 bits, because the source is far smaller than 4 GiB.
    switch (target) {
    case AST_FOREIGN_TARGET_JS: {
        Token const *module_name = parse_token_current(parser);
        if (module_name->kind != TOKEN_KIND_STRING_LITERAL) {
            return parse_fail(parser, STR("the name of the object to import from, in quotes"));
        }
        Str text = module_name->payload.string_literal.text;
        assert(text.length <= UINT32_MAX);
        parser->nodes[import].payload.foreign_import.name_bytes = text.bytes;
        parser->nodes[import].payload.foreign_import.name_length = (uint32_t)text.length;
        parse_token_advance(parser);
        break;
    }
    case AST_FOREIGN_TARGET_LIBC: {
        Str text = target_token->payload.identifier.text;
        assert(text.length <= UINT32_MAX);
        parser->nodes[import].payload.foreign_import.name_bytes = text.bytes;
        parser->nodes[import].payload.foreign_import.name_length = (uint32_t)text.length;
        break;
    }
    case AST_FOREIGN_TARGET_SYSTEM: {
        Token const *library = parse_token_current(parser);
        if (library->kind != TOKEN_KIND_STRING_LITERAL) {
            return parse_fail(parser,
                              STR("the library to import, in quotes, such as \"system:Kernel32.lib\""));
        }
        // A name is given to a library once, because a block finds its library by the name.
        for (size_t i = 0; i < parser->system_library_count; i += 1) {
            if (str_equals(parser->system_aliases[i], alias)) {
                return parse_fail(parser, STR("a name that no import has given to a library yet"));
            }
        }
        if (parser->system_library_count == PARSE_SYSTEM_LIBRARY_MAX) {
            return parse_fail(parser, STR("fewer imports of libraries"));
        }
        Str text = library->payload.string_literal.text;
        assert(text.length <= UINT32_MAX);
        parser->system_aliases[parser->system_library_count] = alias;
        parser->system_libraries[parser->system_library_count] = text;
        parser->system_library_count += 1;
        parser->nodes[import].payload.foreign_import.name_bytes = text.bytes;
        parser->nodes[import].payload.foreign_import.name_length = (uint32_t)text.length;
        parse_token_advance(parser);
        break;
    }
    }

    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }
    return import;
}

/**
 * Consumes the name of the target of a foreign import or block, which is `js`, `libc` or the name
 * of a library of the system, which `import foreign name "system:Library.lib"` gives. They are
 * ordinary names and not keywords, so that programs can have a variable called `js`. `name` gets
 * the name that was consumed. After an error is recorded, which is when there is no name, the
 * parser status is not `PARSE_STATUS_OK` and the target returned is meaningless.
 */
static Ast_Foreign_Target parse_foreign_target_expect(Parser *parser, Str *name) {
    assert(parser->status == PARSE_STATUS_OK);

    Token const *target = parse_token_current(parser);
    if (target->kind != TOKEN_KIND_IDENTIFIER) {
        // The status reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("'js', 'libc' or the name of a library, the foreign targets"));
        return AST_FOREIGN_TARGET_JS;
    }

    *name = target->payload.identifier.text;
    Ast_Foreign_Target result = AST_FOREIGN_TARGET_SYSTEM;
    if (str_equals(*name, STR("js"))) {
        result = AST_FOREIGN_TARGET_JS;
    } else if (str_equals(*name, STR("libc"))) {
        result = AST_FOREIGN_TARGET_LIBC;
    }
    parse_token_advance(parser);
    return result;
}

/**
 * Parses the attribute of a foreign block that says how its procedures are called:
 * `#(default_calling_convention("system"))`, between the name of the block and the arrow. The
 * convention is `"system"`, which is the one that the system libraries of the platform use, or
 * `"c"`. The targets have one convention for the procedures that they import, which is the one of
 * Windows on x64, where the two are the same, so the attribute says what the programmer means and
 * changes nothing in the code. The current token is the `#`. Returns false after it recorded an
 * error.
 */
static bool parse_foreign_calling_convention(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_HASH);

    parse_token_advance(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'(' after '#'"))) {
        return false;
    }
    Token const *name = parse_token_current(parser);
    if (name->kind != TOKEN_KIND_IDENTIFIER ||
        not str_equals(name->payload.identifier.text, STR("default_calling_convention"))) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("'default_calling_convention', the attribute of a foreign block"));
        return false;
    }
    parse_token_advance(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'('"))) {
        return false;
    }
    Token const *convention = parse_token_current(parser);
    if (convention->kind != TOKEN_KIND_STRING_LITERAL ||
        (not str_equals(convention->payload.string_literal.text, STR("system")) &&
         not str_equals(convention->payload.string_literal.text, STR("c")))) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("\"system\" or \"c\", the calling conventions"));
        return false;
    }
    parse_token_advance(parser);
    return parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'")) &&
           parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"));
}

/**
 * Parses the argument of the attribute `link_name`, `("symbol")`, and sets `*link_name` to the
 * text between the quotes, which is the name of a symbol, so it is not empty and has no escapes.
 * The current token is the one after the name. Returns false after it recorded an error.
 */
static bool parse_link_name_argument(Parser *parser, Str *link_name) {
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'(' after 'link_name'"))) {
        return false;
    }
    Token const *symbol = parse_token_current(parser);
    bool is_valid = symbol->kind == TOKEN_KIND_STRING_LITERAL &&
                    symbol->payload.string_literal.text.length > 0;
    for (size_t i = 0; is_valid && i < symbol->payload.string_literal.text.length; i += 1) {
        is_valid = symbol->payload.string_literal.text.bytes[i] != '\\';
    }
    if (not is_valid) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("a string that is the name of a symbol, without escapes"));
        return false;
    }
    *link_name = symbol->payload.string_literal.text;
    parse_token_advance(parser);
    return parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"));
}

// The attributes of procedures are flags, so that a procedure can have several. A new built-in one
// is a flag here and a row in the table of `parse_procedure_attributes`.
enum {
    PARSE_PROCEDURE_ATTRIBUTE_CONTEXTLESS = 1 << 0,
    PARSE_PROCEDURE_ATTRIBUTE_LINK_NAME = 1 << 1,
};

/**
 * Parses the attributes of a procedure or of a procedure type, which can be between `proc` and the
 * `(`: `#(first, second)`, one or more names separated by commas. Sets the flag of each in
 * `*attributes`. They are the built-in `contextless`, and `link_name("symbol")`, which is only for
 * a foreign procedure, so `link_name` is the place for its string, and NULL for every other. Returns
 * false after it recorded an error, which is also a name that is no attribute and one that is given
 * twice.
 */
static bool parse_procedure_attributes(Parser *parser, uint32_t *attributes, Str *link_name) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(*attributes == 0);

    static struct {
        Str name;
        uint32_t flag;
    } const BUILT_IN[] = {
        {{"contextless", 11}, PARSE_PROCEDURE_ATTRIBUTE_CONTEXTLESS},
        {{"link_name", 9}, PARSE_PROCEDURE_ATTRIBUTE_LINK_NAME},
    };

    if (parse_token_current(parser)->kind != TOKEN_KIND_HASH) {
        return true;
    }
    parse_token_advance(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'(' after '#'"))) {
        return false;
    }
    // Every name consumes a token, so there are fewer names than tokens, which bounds the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token const *name = parse_token_current(parser);
        if (name->kind != TOKEN_KIND_IDENTIFIER) {
            // The false return value reports the failure, so the node index is not needed.
            (void)parse_fail(parser, STR("the name of an attribute"));
            return false;
        }
        uint32_t flag = 0;
        for (size_t j = 0; j < sizeof(BUILT_IN) / sizeof(BUILT_IN[0]); j += 1) {
            if (str_equals(name->payload.identifier.text, BUILT_IN[j].name)) {
                flag = BUILT_IN[j].flag;
            }
        }
        if (flag == 0 || (*attributes & flag) != 0) {
            parser->status = flag == 0 ? PARSE_STATUS_PROCEDURE_ATTRIBUTE_UNKNOWN
                                       : PARSE_STATUS_PROCEDURE_ATTRIBUTE_DUPLICATE;
            parser->error_token_index = parser->token_index;
            return false;
        }
        *attributes |= flag;
        if (flag == PARSE_PROCEDURE_ATTRIBUTE_LINK_NAME) {
            if (link_name == NULL) {
                parser->status = PARSE_STATUS_LINK_NAME_MISPLACED;
                parser->error_token_index = parser->token_index;
                return false;
            }
            parse_token_advance(parser);
            if (not parse_link_name_argument(parser, link_name)) {
                return false;
            }
        } else {
            parse_token_advance(parser);
        }
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }
    return parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("',' or ')'"));
}

/**
 * Parses `foreign js ->`, `foreign libc ->` or `foreign name ->` of an imported library, and the
 * procedures below it, one on each line,
 * indented one level:
 * `name :: proc(parameters) Type -> ...`. Each becomes a constant definition that is appended to
 * `module`, like any other, so the block has no node of its own. The current token is the
 * indentation of the `foreign` line. Returns false after it recorded an error.
 */
static bool parse_foreign_block(Parser *parser, Ast_Node_Index module) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_INDENTATION);

    if (parse_token_current(parser)->payload.indentation.level != INDENTATION_LEVEL_TOP) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("no indentation"));
        return false;
    }
    parse_token_advance(parser);

    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_FOREIGN);
    parse_token_advance(parser);
    Str alias = STR_EMPTY;
    Ast_Foreign_Target target = parse_foreign_target_expect(parser, &alias);
    if (parser->status != PARSE_STATUS_OK) {
        return false;
    }
    // The procedures of a block of a library of the system are in the library that the import with
    // the name of the block gave.
    Str library = STR_EMPTY;
    if (target == AST_FOREIGN_TARGET_SYSTEM) {
        bool is_imported = false;
        for (size_t i = 0; i < parser->system_library_count; i += 1) {
            if (str_equals(parser->system_aliases[i], alias)) {
                library = parser->system_libraries[i];
                is_imported = true;
            }
        }
        if (not is_imported) {
            // The false return value reports the failure, so the node index is not needed.
            (void)parse_fail(parser, STR("'import foreign' of the library before its block"));
            return false;
        }
    }
    if (parse_token_current(parser)->kind == TOKEN_KIND_HASH &&
        not parse_foreign_calling_convention(parser)) {
        return false;
    }
    if (not parse_token_expect(parser, TOKEN_KIND_ARROW, STR("'->'"))) {
        return false;
    }
    if (not parse_line_end_expect(parser)) {
        return false;
    }

    // Every procedure consumes at least its indentation token, so there are fewer of them than
    // tokens, which bounds the loop. It stops at the first line that is not indented.
    size_t procedure_count = 0;
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token const *line_start = parse_token_current(parser);
        if (line_start->kind != TOKEN_KIND_INDENTATION) {
            break;
        }
        if (line_start->payload.indentation.level == INDENTATION_LEVEL_TOP) {
            break;
        }
        if (line_start->payload.indentation.level != INDENTATION_LEVEL_TOP + 1) {
            // The false return value reports the failure, so the node index is not needed.
            (void)parse_fail(parser, STR("a line that is not indented deeper"));
            return false;
        }
        parse_token_advance(parser);

        Token const *name = parse_token_current(parser);
        if (name->kind != TOKEN_KIND_IDENTIFIER) {
            // The false return value reports the failure, so the node index is not needed.
            (void)parse_fail(parser, STR("the name of a foreign procedure"));
            return false;
        }
        Ast_Node_Index definition = parse_node_make(parser, AST_NODE_TYPE_CONSTANT_DEFINITION);
        if (definition == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[definition].payload.constant_definition.name = name->payload.identifier.text;
        parse_token_advance(parser);

        // `::` is two separator tokens, one after the other.
        if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, STR("'::'"))) {
            return false;
        }
        if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, STR("'::'"))) {
            return false;
        }

        Ast_Node_Index procedure =
            parse_procedure(parser, INDENTATION_LEVEL_TOP + 1, true, target, library);
        if (procedure == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, definition, procedure);
        parse_node_append_child(parser, module, definition);
        procedure_count += 1;
    }

    if (procedure_count == 0) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("an indented foreign procedure"));
        return false;
    }
    return true;
}

/**
 * Parses `name #(attribute)... : Type = value` or `name #(attribute)... := value`, a global
 * variable. The attribute list may be left out. The current token is the name, which the caller
 * checked. The node for the variable has the name in its payload. Its children are the attributes,
 * the type when the definition has one, and then the value, which is a constant expression.
 */
static Ast_Node_Index parse_global_variable_definition(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_IDENTIFIER);

    Token const *name = parse_token_current(parser);
    Ast_Node_Index definition = parse_node_make(parser, AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION);
    if (definition == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[definition].payload.global_variable_definition.name =
        name->payload.identifier.text;
    parse_token_advance(parser);

    if (parse_token_current(parser)->kind == TOKEN_KIND_HASH) {
        if (not parse_attributes(parser, definition)) {
            return AST_NODE_INDEX_NONE;
        }
    }

    if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, STR("':' or '#'"))) {
        return AST_NODE_INDEX_NONE;
    }

    // `:=` has no type, which is then deduced from the value. Otherwise the type comes before `=`.
    if (parse_token_current(parser)->kind != TOKEN_KIND_EQUALS) {
        Ast_Node_Index type = parse_type(parser, STR("a type name or '='"));
        if (type == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, definition, type);
    }
    if (not parse_token_expect(parser, TOKEN_KIND_EQUALS, STR("'='"))) {
        return AST_NODE_INDEX_NONE;
    }

    // The value is stored once, before any code runs, so it must be known when the program is
    // compiled: a constant expression, such as a literal or `LIMIT * 2`, or the information about
    // a type. The parser takes any expression, and the analysis checks that it is one of those.
    Ast_Node_Index value = parse_expression(parser);
    if (value == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, definition, value);

    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }

    assert(parser->nodes[definition].last_child == value);
    return definition;
}

/**
 * Parses an attribute list, `#(first)(second)`, and appends one attribute node to `definition` for
 * each attribute in it. The current token is the `#`. There is at least one attribute, and each is
 * a name between parentheses. Returns false after it recorded an error.
 */
static bool parse_attributes(Parser *parser, Ast_Node_Index definition) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_HASH);

    parse_token_advance(parser);

    // Every attribute consumes three tokens, so there are fewer attributes than tokens, which
    // bounds the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT,
                               STR("'(' after '#'"))) {
            return false;
        }

        Token const *name = parse_token_current(parser);
        if (name->kind != TOKEN_KIND_IDENTIFIER) {
            // The false return value reports the failure, so the node index is not needed.
            (void)parse_fail(parser, STR("an attribute name"));
            return false;
        }
        Ast_Node_Index attribute = parse_node_make(parser, AST_NODE_TYPE_ATTRIBUTE);
        if (attribute == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[attribute].payload.attribute.name = name->payload.identifier.text;
        parse_token_advance(parser);
        parse_node_append_child(parser, definition, attribute);

        if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"))) {
            return false;
        }
        if (parse_token_current(parser)->kind != TOKEN_KIND_PARENTHESIS_LEFT) {
            break;
        }
    }

    return true;
}

/**
 * Parses a procedure: `proc(parameters) Type ->` and its body. With `is_foreign` the body is the
 * `...` that stands for code which is not in the program, and nothing else is on the line, as in a
 * `foreign js ->` block, whose target is `target`, and `library` is the text that the import of a
 * library of the system has, which is empty for the other targets. Without `is_foreign` the body is
 * the indented statements below, and `target` and `library` are not used.
 */
static Ast_Node_Index parse_procedure(Parser *parser, uint32_t indentation_level,
                                      bool is_foreign, Ast_Foreign_Target target,
                                      Str library) {
    assert(indentation_level < UINT32_MAX);
    assert(parser->status == PARSE_STATUS_OK);

    if (not parse_token_expect(parser, TOKEN_KIND_KEYWORD_PROC, STR("'proc'"))) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index procedure = parse_node_make(parser, AST_NODE_TYPE_PROCEDURE);
    if (procedure == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    uint32_t attributes = 0;
    Str link_name = STR_EMPTY;
    if (not parse_procedure_attributes(parser, &attributes, is_foreign ? &link_name : NULL) ||
        not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'('"))) {
        return AST_NODE_INDEX_NONE;
    }
    bool is_contextless = (attributes & PARSE_PROCEDURE_ATTRIBUTE_CONTEXTLESS) != 0;
    // Every procedure has the context as its hidden first parameter, except for a foreign one and
    // one that is marked `#(contextless)`.
    if (not is_foreign && not is_contextless) {
        Ast_Node_Index context = parse_context_parameter_make(parser);
        if (context == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, procedure, context);
    }
    parser->is_foreign_signature = is_foreign;
    bool are_parameters_parsed = parse_procedure_parameters(parser, procedure);
    parser->is_foreign_signature = false;
    if (not are_parameters_parsed) {
        return AST_NODE_INDEX_NONE;
    }
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"))) {
        return AST_NODE_INDEX_NONE;
    }

    if (not parse_procedure_return_type(parser, procedure)) {
        return AST_NODE_INDEX_NONE;
    }

    // The body of a foreign procedure is defined elsewhere, which is what `...` says, so what is
    // missing is told with its reason.
    Str arrow_expected = STR("'->'");
    if (is_foreign) {
        arrow_expected = STR("'->' and '...', because the body of a foreign procedure is defined "
                             "elsewhere");
    }
    if (not parse_token_expect(parser, TOKEN_KIND_ARROW, arrow_expected)) {
        return AST_NODE_INDEX_NONE;
    }
    if (is_foreign) {
        Ast_Node_Index body = parse_node_make(parser, AST_NODE_TYPE_FOREIGN_BODY);
        if (body == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        if (not parse_token_expect(parser, TOKEN_KIND_ELLIPSIS, STR("'...'"))) {
            return AST_NODE_INDEX_NONE;
        }
        assert(library.length <= UINT32_MAX);
        parser->nodes[body].payload.foreign_body.target = target;
        parser->nodes[body].payload.foreign_body.library_bytes = library.bytes;
        parser->nodes[body].payload.foreign_body.library_length = (uint32_t)library.length;
        parse_node_append_child(parser, procedure, body);
        if (link_name.length > 0) {
            Ast_Node_Index link = parse_node_make(parser, AST_NODE_TYPE_LINK_NAME);
            if (link == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parser->nodes[link].payload.link_name.name = link_name;
            parse_node_append_child(parser, body, link);
        }
        if (not parse_line_end_expect(parser)) {
            return AST_NODE_INDEX_NONE;
        }
        return procedure;
    }
    bool is_body_parsed = parse_procedure_body(parser, procedure, indentation_level);
    // What is outside the body has no procedure, so no context either, see `parse_call`.
    parser->procedure = AST_NODE_INDEX_NONE;
    if (not is_body_parsed) {
        return AST_NODE_INDEX_NONE;
    }

    return procedure;
}

/**
 * Parses the return type of a procedure or of a procedure type, which is optional: a name, or the
 * carets of a pointer type and then a name, as in `Int` and `^Int`, which `[]` or `[dynamic]` can be
 * before, and `map[K]` for a map. The type is only the source text for now, from its first token to its last, which is why
 * the name is not a node of its own: an array cannot be returned, so a return type is never more
 * than that, and neither is it a pointer to a procedure. The current token is the one after the `)`. Returns false
 * after it recorded an error.
 */
static bool parse_procedure_return_type(Parser *parser, Ast_Node_Index procedure) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(procedure < parser->node_count);
    assert(parser->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE ||
           parser->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE_TYPE);

    Token const *first = parse_token_current(parser);
    if (first->kind != TOKEN_KIND_IDENTIFIER && first->kind != TOKEN_KIND_CARET &&
        first->kind != TOKEN_KIND_PARENTHESIS_LEFT && first->kind != TOKEN_KIND_BRACKET_LEFT &&
        first->kind != TOKEN_KIND_KEYWORD_MAP) {
        return true;
    }

    // Several return types are written between parentheses and separated by commas. The text then
    // runs from the opening parenthesis to the closing one, and at least two types are in it,
    // because one is written without parentheses.
    bool is_list = first->kind == TOKEN_KIND_PARENTHESIS_LEFT;
    if (is_list) {
        parse_token_advance(parser);
    }

    Token const *name = first;
    char const *source_bytes = NULL;
    // The end of the last type in the source, which is the end of its name, or of the `)` of the
    // type arguments of a polymorphic struct after the name.
    char const *last_end = NULL;
    size_t type_count = 0;
    // Every type consumes a token, so there are fewer types than tokens, which bounds the loop.
    for (size_t type = 0; type < parser->token_count; type += 1) {
        // An array slice is returned as the address and the number of its elements, `[]Byte`,
        // and a dynamic array, `[dynamic]Byte`, as what it is. An array is not, since its elements
        // are in the frame of the procedure that returns.
        if (parse_token_current(parser)->kind == TOKEN_KIND_BRACKET_LEFT) {
            parse_token_advance(parser);
            if (parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_DYNAMIC) {
                parse_token_advance(parser);
            }
            if (parse_token_current(parser)->kind != TOKEN_KIND_BRACKET_RIGHT) {
                (void)parse_fail(parser, STR("']' or 'dynamic]', because an array slice or a "
                                             "dynamic array is returned, and an array is not"));
                return false;
            }
            parse_token_advance(parser);
        }
        // Every caret consumes a token, so there are fewer carets than tokens.
        for (size_t i = 0; i < parser->token_count; i += 1) {
            if (parse_token_current(parser)->kind != TOKEN_KIND_CARET) {
                break;
            }
            parse_token_advance(parser);
        }

        // A map is `map[K]` before the type of its values, which can be a map in turn. Every
        // map consumes a token, so there are fewer of them than tokens.
        for (size_t i = 0; i < parser->token_count; i += 1) {
            if (parse_token_current(parser)->kind != TOKEN_KIND_KEYWORD_MAP) {
                break;
            }
            parse_token_advance(parser);
            if (not parse_token_expect(parser, TOKEN_KIND_BRACKET_LEFT, STR("'[' after 'map'")) ||
                not parse_token_expect(parser, TOKEN_KIND_IDENTIFIER,
                                       STR("the type of the keys")) ||
                not parse_token_expect(parser, TOKEN_KIND_BRACKET_RIGHT, STR("']'"))) {
                return false;
            }
            if (parse_token_current(parser)->kind == TOKEN_KIND_BRACKET_LEFT) {
                parse_token_advance(parser);
                if (not parse_token_expect(parser, TOKEN_KIND_BRACKET_RIGHT, STR("']'"))) {
                    return false;
                }
            }
            for (size_t j = 0; j < parser->token_count; j += 1) {
                if (parse_token_current(parser)->kind != TOKEN_KIND_CARET) {
                    break;
                }
                parse_token_advance(parser);
            }
        }

        name = parse_token_current(parser);
        if (name->kind == TOKEN_KIND_TYPE_PARAMETER) {
            (void)parse_fail(parser, STR("the name of a return type without '$', because a type "
                                         "parameter is declared by a parameter"));
            return false;
        }
        if (name->kind != TOKEN_KIND_IDENTIFIER) {
            // The false return value reports the failure, so the node index is not needed.
            if (name->kind == TOKEN_KIND_KEYWORD_PROC) {
                (void)parse_fail(parser, STR("the name of the return type after '^', because a "
                                             "procedure does not return a pointer to a "
                                             "procedure"));
                return false;
            }
            if (is_list) {
                (void)parse_fail(parser, STR("the name of a return type"));
                return false;
            }
            (void)parse_fail(parser, STR("the name of the return type after '^'"));
            return false;
        }
        parse_token_advance(parser);
        type_count += 1;
        // The tokens do not point at the source, but a name does, and its offset says where the
        // source starts.
        source_bytes = name->payload.identifier.text.bytes - name->source_offset;
        last_end = name->payload.identifier.text.bytes + name->payload.identifier.text.length;

        // The type arguments of a polymorphic struct, as in `Stack(Int)`, are part of the text up
        // to the `)` that closes them. The parentheses are counted, because an argument can have
        // arguments too, and every token is consumed, which bounds the loop.
        if (parse_token_current(parser)->kind == TOKEN_KIND_PARENTHESIS_LEFT) {
            size_t depth = 0;
            for (size_t i = 0; i < parser->token_count; i += 1) {
                Token const *token = parse_token_current(parser);
                if (token->kind == TOKEN_KIND_PARENTHESIS_LEFT) {
                    depth += 1;
                } else if (token->kind == TOKEN_KIND_PARENTHESIS_RIGHT) {
                    depth -= 1;
                } else if (token->kind == TOKEN_KIND_INDENTATION ||
                           token->kind == TOKEN_KIND_END || token->kind == TOKEN_KIND_ARROW) {
                    (void)parse_fail(parser, STR("')' after the type arguments"));
                    return false;
                }
                parse_token_advance(parser);
                if (depth == 0) {
                    last_end = source_bytes + token->source_offset + 1;
                    break;
                }
            }
        }

        if (not is_list || parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }

    char const *type_bytes = source_bytes + first->source_offset;
    char const *type_end = last_end;
    if (is_list) {
        Token const *close = parse_token_current(parser);
        if (close->kind != TOKEN_KIND_PARENTHESIS_RIGHT) {
            (void)parse_fail(parser, STR("',' or ')' after a return type"));
            return false;
        }
        if (type_count < 2) {
            (void)parse_fail(parser, STR("a second return type, because a single one is written "
                                         "without parentheses"));
            return false;
        }
        type_end = source_bytes + close->source_offset + 1;
        parse_token_advance(parser);
    }
    assert(type_end > type_bytes);
    parser->nodes[procedure].payload.procedure.return_type =
        str_make(type_bytes, (size_t)(type_end - type_bytes));
    return true;
}

/**
 * Parses the parameters between the parentheses, which can be none, and appends them to
 * `procedure`. Returns false after it recorded an error.
 */
static bool parse_procedure_parameters(Parser *parser, Ast_Node_Index procedure) {
    assert(procedure < parser->node_count);
    assert(parser->nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE ||
           parser->nodes[procedure].node_type == AST_NODE_TYPE_ATTRIBUTE_TYPE);

    if (parse_token_current(parser)->kind == TOKEN_KIND_PARENTHESIS_RIGHT) {
        return true;
    }

    // Every parameter consumes at least its name, so there are fewer parameters than tokens,
    // which bounds the loop. A comma means that another parameter has to follow.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Ast_Node_Index parameter = parse_parameter(parser);
        if (parameter == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, procedure, parameter);

        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }

    return true;
}

/**
 * Parses the statements of the body, which are the lines that are indented one level deeper than
 * the line of the definition, and appends them to `procedure`. A line `if condition ->` or
 * `else ->` is followed by a block, which is the lines that are indented one level deeper still,
 * and the statements of the block are appended to it. The blocks that are open are kept in an array
 * and not on the stack of the calls: a line that is indented less than the innermost block closes
 * it, and as many outer ones as it is indented less than. Returns false after it recorded an
 * error.
 */
static bool parse_procedure_body(Parser *parser, Ast_Node_Index procedure,
                                 uint32_t indentation_level) {
    assert(procedure < parser->node_count);
    assert(indentation_level < UINT32_MAX);

    parser->procedure = procedure;

    // The first one is the body of the procedure, and the others are inside each other.
    Parse_Block blocks[AST_BLOCK_DEPTH_MAX + 1];
    blocks[0] = (Parse_Block){.node = procedure, .level = indentation_level + 1};
    size_t block_count = 1;
    // Whether the last line opened a block, which the next line must be the first line of.
    bool is_block_expected = false;

    // Each statement consumes at least its indentation token, so there are fewer statements than
    // tokens, which bounds the loop. It stops at the first line that is not part of the body.
    size_t statement_count = 0;
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token const *line_start = parse_token_current(parser);
        if (line_start->kind != TOKEN_KIND_INDENTATION) {
            break;
        }

        uint32_t level = line_start->payload.indentation.level;
        if (is_block_expected) {
            if (level != blocks[block_count - 1].level) {
                // The false return value reports the failure, so the node index is not needed.
                (void)parse_fail(parser, STR("an indented block"));
                return false;
            }
            is_block_expected = false;
        } else {
            // A line that is indented less than the block that is open ends it.
            while (level < blocks[block_count - 1].level && block_count > 1) {
                if (not parse_block_close(parser, blocks[block_count - 1].node)) {
                    return false;
                }
                block_count -= 1;
            }
            if (level < blocks[block_count - 1].level) {
                break;
            }
            if (level > blocks[block_count - 1].level) {
                // The false return value reports the failure, so the node index is not needed.
                (void)parse_fail(parser, STR("a line that is not indented deeper"));
                return false;
            }
        }
        parse_token_advance(parser);

        // The first line below a case starts its block, which is made only now, because a case
        // that has no lines below it has no block: it runs the block of the next case.
        if (parser->nodes[blocks[block_count - 1].node].node_type == AST_NODE_TYPE_MATCH_CASE) {
            Ast_Node_Index case_block = parse_node_make(parser, AST_NODE_TYPE_BLOCK);
            if (case_block == AST_NODE_INDEX_NONE) {
                return false;
            }
            parse_node_append_child(parser, blocks[block_count - 1].node, case_block);
            blocks[block_count - 1].node = case_block;
        }

        Ast_Node_Index parent = blocks[block_count - 1].node;
        Token_Kind next = parse_token_current(parser)->kind;
        // The lines of a match statement are its cases, and a case is nowhere else.
        bool is_in_match = parser->nodes[parent].node_type == AST_NODE_TYPE_MATCH_STATEMENT;
        if (is_in_match != (next == TOKEN_KIND_KEYWORD_CASE)) {
            if (is_in_match) {
                // The false return value reports the failure, so the node index is not needed.
                (void)parse_fail(parser, STR("'case'"));
            } else {
                (void)parse_fail(parser, STR("a statement, as 'case' is only inside a 'match'"));
            }
            return false;
        }
        if (is_in_match) {
            if (not parse_match_case(parser, parent)) {
                return false;
            }
            if (block_count == AST_BLOCK_DEPTH_MAX + 1) {
                // The false return value reports the failure, so the node index is not needed.
                (void)parse_fail(parser, STR("fewer nested blocks"));
                return false;
            }
            // The case stands in for its block until the first line of the block makes it, so
            // a line below it is in its block. A case may have none, so no line is expected.
            blocks[block_count] = (Parse_Block){
                .node = parser->nodes[parent].last_child,
                .level = level + 1,
            };
            block_count += 1;
            statement_count += 1;
            continue;
        }
        // The statement after `defer` is parsed like any other, with the defer statement as its
        // parent instead of the block, so a deferred if statement gets its block the same way.
        if (next == TOKEN_KIND_KEYWORD_DEFER) {
            parent = parse_defer_statement(parser, parent);
            if (parent == AST_NODE_INDEX_NONE) {
                return false;
            }
            next = parse_token_current(parser)->kind;
        }
        if (next == TOKEN_KIND_KEYWORD_IF || next == TOKEN_KIND_KEYWORD_ELSE ||
            next == TOKEN_KIND_KEYWORD_FOR || next == TOKEN_KIND_KEYWORD_MATCH ||
            next == TOKEN_KIND_ARROW || next == TOKEN_KIND_LABEL) {
            // For a match statement this is the statement itself, whose lines are its cases.
            Ast_Node_Index block = AST_NODE_INDEX_NONE;
            if (next == TOKEN_KIND_ARROW || next == TOKEN_KIND_LABEL) {
                block = parse_scope_statement(parser, parent);
            } else if (next == TOKEN_KIND_KEYWORD_IF) {
                block = parse_if_statement(parser, parent);
            } else if (next == TOKEN_KIND_KEYWORD_FOR) {
                block = parse_for_statement(parser, parent);
            } else if (next == TOKEN_KIND_KEYWORD_MATCH) {
                block = parse_match_statement(parser, parent);
            } else {
                block = parse_else_branch(parser, parent);
            }
            if (block == AST_NODE_INDEX_NONE) {
                return false;
            }
            if (block_count == AST_BLOCK_DEPTH_MAX + 1) {
                // The false return value reports the failure, so the node index is not needed.
                (void)parse_fail(parser, STR("fewer nested blocks"));
                return false;
            }
            blocks[block_count] = (Parse_Block){.node = block, .level = level + 1};
            block_count += 1;
            is_block_expected = true;
        } else {
            Ast_Node_Index statement = parse_statement(parser);
            if (statement == AST_NODE_INDEX_NONE) {
                return false;
            }
            parse_node_append_child(parser, parent, statement);
            // The entries of a map literal are statements of their own after its definition.
            // Every one is a node, so there are fewer of them than nodes.
            Ast_Node_Index entry = parser->map_entry_first;
            parser->map_entry_first = AST_NODE_INDEX_NONE;
            for (size_t i = 0; i < parser->node_count && entry != AST_NODE_INDEX_NONE; i += 1) {
                Ast_Node_Index next_entry = parser->nodes[entry].next_sibling;
                parser->nodes[entry].next_sibling = AST_NODE_INDEX_NONE;
                parse_node_append_child(parser, parent, entry);
                entry = next_entry;
            }
            // The other names of the definition of several are the nodes after the call.
            for (size_t i = 1; i < parser->nodes[statement].result_count; i += 1) {
                Ast_Node_Index other = (Ast_Node_Index)(parser->node_count -
                                                        (parser->nodes[statement].result_count - i));
                assert(parser->nodes[other].result_index == i);
                parse_node_append_child(parser, parent, other);
            }
        }
        statement_count += 1;
    }

    if (is_block_expected) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("an indented block"));
        return false;
    }
    if (statement_count == 0) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("an indented procedure body"));
        return false;
    }

    // The body ends the blocks that are still open, innermost first.
    for (size_t open = block_count; open > 1; open -= 1) {
        if (not parse_block_close(parser, blocks[open - 1].node)) {
            return false;
        }
    }

    return true;
}

/**
 * Closes `block`, which is a block, a match statement or a case of one that has no block: the nodes
 * that were made since a block was are the ones in it, so the next node that is made is the end of
 * it. The analysis and the targets tell what scope a variable is in by it. A case without a block
 * runs the block of the next case, so the last case of a match must have one. Returns false after
 * it recorded an error.
 */
static bool parse_block_close(Parser *parser, Ast_Node_Index block) {
    assert(block < parser->node_count);
    assert(parser->node_count < AST_NODE_INDEX_NONE);

    Ast_Node_Type node_type = parser->nodes[block].node_type;
    if (node_type == AST_NODE_TYPE_MATCH_STATEMENT) {
        Ast_Node_Index last = parser->nodes[block].last_child;
        assert(parser->nodes[last].node_type == AST_NODE_TYPE_MATCH_CASE);
        if (ast_match_case_block(parser->nodes, last) == AST_NODE_INDEX_NONE) {
            // The error points at the line after the match, where its block was expected.
            (void)parse_fail(parser, STR("an indented block for the last 'case'"));
            return false;
        }
        return true;
    }
    if (node_type == AST_NODE_TYPE_MATCH_CASE) {
        return true;
    }

    assert(node_type == AST_NODE_TYPE_BLOCK);
    parser->nodes[block].payload.block.end = (Ast_Node_Index)parser->node_count;
    return true;
}

/**
 * Parses the `->` that ends the header line of `statement`, and the end of the line, and appends a
 * new empty block to the statement. Returns the block, so that the caller can fill it with the
 * lines that follow.
 */
static Ast_Node_Index parse_block_open(Parser *parser, Ast_Node_Index statement) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(statement < parser->node_count);

    if (not parse_token_expect(parser, TOKEN_KIND_ARROW, STR("'->'"))) {
        return AST_NODE_INDEX_NONE;
    }
    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index block = parse_node_make(parser, AST_NODE_TYPE_BLOCK);
    if (block == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, statement, block);
    return block;
}

/**
 * Parses the header line `if condition ->`, and appends the statement that it starts to `parent`.
 * The statement gets the condition and an empty block, which is returned so that the caller can
 * fill it with the lines that follow. The `else if` and `else` lines that follow are added to the
 * statement by `parse_else_branch`.
 */
static Ast_Node_Index parse_if_statement(Parser *parser, Ast_Node_Index parent) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_IF);

    parse_token_advance(parser);

    Ast_Node_Index statement = parse_node_make(parser, AST_NODE_TYPE_IF_STATEMENT);
    if (statement == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, parent, statement);

    return parse_branch(parser, statement);
}

/**
 * Parses the header line `for ->` of an infinite loop, or `for condition ->` of a loop that goes on
 * while the condition is true, or `for name in first..<end ->`, or
 * `first..<=end` for a range that includes its end, or `for name in elements ->` for the elements
 * of an array or an array slice, and appends the statement that it starts to `parent`. The
 * statement gets a range, or the expression of the elements, and an empty block, which is returned
 * so that the caller can fill it with the lines that follow. The nodes are made in the order of the
 * source, so the iterator is not in scope in the range, only in the block.
 */
static Ast_Node_Index parse_for_statement(Parser *parser, Ast_Node_Index parent) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_FOR);

    parse_token_advance(parser);

    // `for ->` is an infinite loop: it has no iterator and no range, and the block runs until a
    // `break` or a `return` leaves it.
    if (parse_token_current(parser)->kind == TOKEN_KIND_ARROW) {
        Ast_Node_Index loop = parse_node_make(parser, AST_NODE_TYPE_LOOP_STATEMENT);
        if (loop == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, parent, loop);
        return parse_block_open(parser, loop);
    }

    // A name and `in` start the iteration of a range or of elements. Anything else is a condition,
    // `for length > 0 ->`, and the loop goes on while it is true: it is the loop statement with
    // the condition before its block, which is tested before each pass.
    Token const *iterator = parse_token_current(parser);
    bool is_iteration = iterator->kind == TOKEN_KIND_IDENTIFIER &&
                        parser->token_index + 1 < parser->token_count &&
                        parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_KEYWORD_IN;
    if (not is_iteration) {
        Ast_Node_Index loop = parse_node_make(parser, AST_NODE_TYPE_LOOP_STATEMENT);
        if (loop == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, parent, loop);
        Ast_Node_Index condition = parse_expression(parser);
        if (condition == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, loop, condition);
        return parse_block_open(parser, loop);
    }

    Ast_Node_Index statement = parse_node_make(parser, AST_NODE_TYPE_FOR_STATEMENT);
    if (statement == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[statement].payload.for_statement.name = iterator->payload.identifier.text;
    parse_node_append_child(parser, parent, statement);
    parse_token_advance(parser);

    if (not parse_token_expect(parser, TOKEN_KIND_KEYWORD_IN, STR("'in'"))) {
        return AST_NODE_INDEX_NONE;
    }

    // Without a range operator in the header, the expression is the elements to go through.
    Ast_Node_Index iteration = parse_range_or_expression(parser);
    if (iteration == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, statement, iteration);

    return parse_block_open(parser, statement);
}

/**
 * Returns whether the header line has a range operator, `..<` or `..<=`, from the current token to
 * the `->` that ends the header. The two kinds of for statement start the same way, and so do a
 * pattern that is a range and one that is a value, and the range has to be made before the
 * expression that is its first number, so it has to be known before that expression is parsed.
 */
static bool parse_line_has_range(Parser const *parser) {
    assert(parser->token_index < parser->token_count);

    // The last token is `END`, which ends the line as well, so the loop stops at it.
    for (size_t i = parser->token_index; i < parser->token_count; i += 1) {
        Token_Kind token_kind = parser->tokens[i].kind;
        if (token_kind == TOKEN_KIND_RANGE_EXCLUSIVE || token_kind == TOKEN_KIND_RANGE_INCLUSIVE) {
            return true;
        }
        if (token_kind == TOKEN_KIND_ARROW || token_kind == TOKEN_KIND_INDENTATION ||
            token_kind == TOKEN_KIND_END) {
            return false;
        }
    }

    // Unreachable: the last token is `END`.
    assert(false);
    return false;
}

/**
 * Parses the header line of a scope statement, `->` or `:label ->`, and appends the statement that
 * it starts to `parent`. The statement gets the label, if there is one, and an empty block, which
 * is returned so that the caller can fill it with the lines that follow. A label that is followed
 * by `if` or `for` instead of `->` is the label of that statement: it gets a labeled statement node
 * that holds the label and the statement, and the block returned is the block of the statement.
 */
static Ast_Node_Index parse_scope_statement(Parser *parser, Ast_Node_Index parent) {
    assert(parser->status == PARSE_STATUS_OK);

    Token const *label = parse_token_current(parser);
    assert(label->kind == TOKEN_KIND_ARROW || label->kind == TOKEN_KIND_LABEL);

    if (label->kind == TOKEN_KIND_LABEL) {
        // The label is not the last token, because the last one is `END`.
        assert(parser->token_index + 1 < parser->token_count);
        Token_Kind after_label = parser->tokens[parser->token_index + 1].kind;
        if (after_label == TOKEN_KIND_KEYWORD_IF || after_label == TOKEN_KIND_KEYWORD_FOR) {
            Ast_Node_Index labeled = parse_node_make(parser, AST_NODE_TYPE_LABELED_STATEMENT);
            if (labeled == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parser->nodes[labeled].payload.label.name = label->payload.identifier.text;
            parse_node_append_child(parser, parent, labeled);
            parse_token_advance(parser);
            if (after_label == TOKEN_KIND_KEYWORD_IF) {
                return parse_if_statement(parser, labeled);
            }
            return parse_for_statement(parser, labeled);
        }
    }

    Ast_Node_Index statement = parse_node_make(parser, AST_NODE_TYPE_SCOPE_STATEMENT);
    if (statement == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, parent, statement);

    if (label->kind == TOKEN_KIND_LABEL) {
        Ast_Node_Index label_node = parse_node_make(parser, AST_NODE_TYPE_LABEL);
        if (label_node == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[label_node].payload.label.name = label->payload.identifier.text;
        parse_node_append_child(parser, statement, label_node);
        parse_token_advance(parser);
    }

    return parse_block_open(parser, statement);
}

/**
 * Parses the header line of a match statement, `match subject ->`, with an attribute list such as
 * `#(partial)` after the word when it has one, and appends the statement to `parent`. Returns the
 * statement, which the caller fills with the cases on the lines that follow, see
 * `parse_match_case`. Which attributes there are is for the analysis.
 */
static Ast_Node_Index parse_match_statement(Parser *parser, Ast_Node_Index parent) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_MATCH);

    Ast_Node_Index statement = parse_node_make(parser, AST_NODE_TYPE_MATCH_STATEMENT);
    if (statement == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[statement].payload.match.keyword =
        parse_token_current(parser)->payload.identifier.text;
    parse_node_append_child(parser, parent, statement);
    parse_token_advance(parser);

    if (parse_token_current(parser)->kind == TOKEN_KIND_HASH &&
        not parse_attributes(parser, statement)) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index subject = parse_expression(parser);
    if (subject == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, statement, subject);

    if (not parse_token_expect(parser, TOKEN_KIND_ARROW, STR("'->'"))) {
        return AST_NODE_INDEX_NONE;
    }
    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }
    return statement;
}

/**
 * Parses the line of a case, `case pattern ->` or `case ->` for the default case, and appends the
 * case to `match`. The pattern is an expression, or a range such as `0..<=5`. The block of the case
 * is made by the caller, when a line follows that is indented deeper. The default case catches
 * everything that the cases above it do not, so a case after it could never run, and is an error.
 * Returns false after it recorded an error.
 */
static bool parse_match_case(Parser *parser, Ast_Node_Index match) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->nodes[match].node_type == AST_NODE_TYPE_MATCH_STATEMENT);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_CASE);

    Ast_Node_Index previous = parser->nodes[match].last_child;
    if (parser->nodes[previous].node_type == AST_NODE_TYPE_MATCH_CASE &&
        ast_match_case_pattern(parser->nodes, previous) == AST_NODE_INDEX_NONE) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("no 'case' after the default case 'case ->'"));
        return false;
    }

    Ast_Node_Index match_case = parse_node_make(parser, AST_NODE_TYPE_MATCH_CASE);
    if (match_case == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[match_case].payload.match.keyword =
        parse_token_current(parser)->payload.identifier.text;
    parse_node_append_child(parser, match, match_case);
    parse_token_advance(parser);

    if (parse_token_current(parser)->kind != TOKEN_KIND_ARROW) {
        // The cases of a match of a type, `match type_of(x) ->`, are types, which start as no
        // expression does, such as `^Int` and `[]Byte`.
        Ast_Node_Index subject = ast_match_subject(parser->nodes, match);
        Ast_Node_Index pattern = AST_NODE_INDEX_NONE;
        if (parser->nodes[subject].node_type == AST_NODE_TYPE_TYPE_OF) {
            pattern = parse_type(parser, STR("a type"));
        } else {
            pattern = parse_range_or_expression(parser);
        }
        if (pattern == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, match_case, pattern);
    }

    if (not parse_token_expect(parser, TOKEN_KIND_ARROW, STR("'->'"))) {
        return false;
    }
    return parse_line_end_expect(parser);
}

/**
 * Parses what comes after `in` in a for statement and after `case` in a match statement: a range,
 * `first..<end` or `first..<=end`, when the line has a range operator, and otherwise an expression.
 * Returns the range or the expression.
 */
static Ast_Node_Index parse_range_or_expression(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    if (not parse_line_has_range(parser)) {
        return parse_expression(parser);
    }

    Ast_Node_Index range = parse_node_make(parser, AST_NODE_TYPE_RANGE);
    if (range == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index first = parse_expression(parser);
    if (first == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, range, first);

    Token_Kind range_operator = parse_token_current(parser)->kind;
    if (range_operator != TOKEN_KIND_RANGE_EXCLUSIVE &&
        range_operator != TOKEN_KIND_RANGE_INCLUSIVE) {
        return parse_fail(parser, STR("'..<' or '..<='"));
    }
    parser->nodes[range].payload.range.is_inclusive = range_operator == TOKEN_KIND_RANGE_INCLUSIVE;
    parse_token_advance(parser);

    Ast_Node_Index end = parse_expression(parser);
    if (end == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, range, end);

    return range;
}

/**
 * Parses the word `defer` that starts a line, and appends the defer statement to `parent`. Returns
 * the defer statement, which the caller appends the statement after the word to, on the same line:
 * a single statement, or the header line of a statement with a block. Which statements can be
 * deferred is for the analysis, except that there must be one, so the line cannot end after the
 * word, and that it cannot be an `else`, which belongs to an `if` above it, or another `defer`.
 */
static Ast_Node_Index parse_defer_statement(Parser *parser, Ast_Node_Index parent) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_DEFER);

    Ast_Node_Index statement = parse_node_make(parser, AST_NODE_TYPE_DEFER_STATEMENT);
    if (statement == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[statement].payload.jump.keyword =
        parse_token_current(parser)->payload.identifier.text;
    parse_node_append_child(parser, parent, statement);
    parse_token_advance(parser);

    Token_Kind next = parse_token_current(parser)->kind;
    if (next == TOKEN_KIND_KEYWORD_ELSE || next == TOKEN_KIND_KEYWORD_DEFER ||
        next == TOKEN_KIND_INDENTATION || next == TOKEN_KIND_END) {
        return parse_fail(parser, STR("a statement after 'defer'"));
    }

    assert(parser->nodes[parent].last_child == statement);
    return statement;
}

/**
 * Parses `break` or `continue` and the end of the line. A `break` may name the scope to leave
 * with the name of its label, without the `:`, which becomes its child. The node keeps the word so
 * that the analysis can point at it. Whether the jump is inside a loop or a scope, and whether the
 * label exists, is for the analysis.
 */
static Ast_Node_Index parse_jump_statement(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    Token const *keyword = parse_token_current(parser);
    assert(keyword->kind == TOKEN_KIND_KEYWORD_BREAK ||
           keyword->kind == TOKEN_KIND_KEYWORD_CONTINUE);

    Ast_Node_Type node_type = AST_NODE_TYPE_BREAK_STATEMENT;
    if (keyword->kind == TOKEN_KIND_KEYWORD_CONTINUE) {
        node_type = AST_NODE_TYPE_CONTINUE_STATEMENT;
    }
    Ast_Node_Index jump = parse_node_make(parser, node_type);
    if (jump == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[jump].payload.jump.keyword = keyword->payload.identifier.text;
    parse_token_advance(parser);

    Token const *name = parse_token_current(parser);
    if (name->kind == TOKEN_KIND_IDENTIFIER) {
        Ast_Node_Index label = parse_node_make(parser, AST_NODE_TYPE_LABEL);
        if (label == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[label].payload.label.name = name->payload.identifier.text;
        parse_node_append_child(parser, jump, label);
        parse_token_advance(parser);
    } else if (name->kind == TOKEN_KIND_LABEL) {
        // The prefix is only for declaring a label.
        return parse_fail(parser, STR("the name of a label without ':'"));
    }

    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }
    return jump;
}

/**
 * Parses the header line that starts with `else`, which is `else ->` or `else if condition ->`, and
 * adds the branch to the if statement that is the last statement of `parent`. That statement must
 * not have an `else` already. Returns the empty block of the branch, like `parse_if_statement`.
 */
static Ast_Node_Index parse_else_branch(Parser *parser, Ast_Node_Index parent) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_ELSE);

    Ast_Node_Index statement = parser->nodes[parent].last_child;
    // A deferred if statement is inside a defer statement, and its `else` lines are written without
    // the `defer`, which is on the `if` line only.
    if (statement != AST_NODE_INDEX_NONE &&
        parser->nodes[statement].node_type == AST_NODE_TYPE_DEFER_STATEMENT) {
        statement = parser->nodes[statement].last_child;
    }
    // An if statement with a label is inside a labeled statement.
    if (statement != AST_NODE_INDEX_NONE &&
        parser->nodes[statement].node_type == AST_NODE_TYPE_LABELED_STATEMENT) {
        statement = parser->nodes[statement].last_child;
    }
    bool is_open = statement != AST_NODE_INDEX_NONE &&
                   parser->nodes[statement].node_type == AST_NODE_TYPE_IF_STATEMENT &&
                   not parser->nodes[statement].payload.if_statement.has_else;
    if (not is_open) {
        return parse_fail(parser, STR("an 'if' or 'else if' before 'else'"));
    }
    parse_token_advance(parser);

    if (parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_IF) {
        parse_token_advance(parser);
        return parse_branch(parser, statement);
    }

    parser->nodes[statement].payload.if_statement.has_else = true;
    return parse_block_open(parser, statement);
}

/**
 * Parses `condition ->` and the end of the line, and appends the condition and a new empty block
 * to the if statement `statement`. Returns the block.
 */
static Ast_Node_Index parse_branch(Parser *parser, Ast_Node_Index statement) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->nodes[statement].node_type == AST_NODE_TYPE_IF_STATEMENT);

    Ast_Node_Index condition = parse_expression(parser);
    if (condition == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, statement, condition);

    return parse_block_open(parser, statement);
}

/**
 * Parses an expression, which is the value of a variable or of a `return`, as well as the
 * condition of an `if`. The operators from the loosest to the tightest are `or`, `and`, `not`,
 * a comparison, the additive operators, see `parse_sum`, and the multiplicative ones, see
 * `parse_term`, and there is a function for each level. Parentheses
 * make an expression of any of the levels an operand, see `parse_group`.
 */
static Ast_Node_Index parse_expression(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    return parse_disjunction(parser);
}

/**
 * Parses conjunctions separated by `or`, the operator with the lowest precedence. It is left
 * associative, so `a or b or c` is `(a or b) or c`.
 */
static Ast_Node_Index parse_disjunction(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Ast_Node_Index left = parse_conjunction(parser);
    if (left == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    // Every operator consumes a token, so there are fewer operators than tokens, which bounds
    // the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (parse_token_current(parser)->kind != TOKEN_KIND_KEYWORD_OR) {
            break;
        }
        parse_token_advance(parser);

        Ast_Node_Index right = parse_conjunction(parser);
        if (right == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }

        Ast_Node_Index disjunction = parse_node_make(parser, AST_NODE_TYPE_OR);
        if (disjunction == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, disjunction, left);
        parse_node_append_child(parser, disjunction, right);
        left = disjunction;
    }

    return left;
}

/**
 * Parses negations separated by `and`, which binds tighter than `or`. It is left associative.
 */
static Ast_Node_Index parse_conjunction(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Ast_Node_Index left = parse_negation(parser);
    if (left == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    // Every operator consumes a token, so there are fewer operators than tokens, which bounds
    // the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (parse_token_current(parser)->kind != TOKEN_KIND_KEYWORD_AND) {
            break;
        }
        parse_token_advance(parser);

        Ast_Node_Index right = parse_negation(parser);
        if (right == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }

        Ast_Node_Index conjunction = parse_node_make(parser, AST_NODE_TYPE_AND);
        if (conjunction == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, conjunction, left);
        parse_node_append_child(parser, conjunction, right);
        left = conjunction;
    }

    return left;
}

/**
 * Parses a comparison with any number of `not` before it. `not` binds looser than a comparison
 * and tighter than `and`, so `not a == b` is `not (a == b)`. The `not` keywords are counted and
 * the nodes are made after the operand, so that the parser does not call itself.
 */
static Ast_Node_Index parse_negation(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    size_t negation_count = 0;
    // Every `not` consumes a token, so there are fewer of them than tokens, which bounds the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (parse_token_current(parser)->kind != TOKEN_KIND_KEYWORD_NOT) {
            break;
        }
        parse_token_advance(parser);
        negation_count += 1;
    }

    Ast_Node_Index operand = parse_comparison(parser);
    if (operand == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    for (size_t i = 0; i < negation_count; i += 1) {
        Ast_Node_Index negation = parse_node_make(parser, AST_NODE_TYPE_NOT);
        if (negation == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, negation, operand);
        operand = negation;
    }

    return operand;
}

/**
 * Parses a sum, optionally followed by a comparison operator and another sum, such as
 * `x + 1 > y`. A comparison does not chain, so in `a < b < c` the second operator is left for the
 * caller, which expects the end of the line or `->` there. The result of a comparison is a
 * `Bool`.
 */
static Ast_Node_Index parse_comparison(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Ast_Node_Index left = parse_sum(parser);
    if (left == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Comparison_Operator operator = AST_COMPARISON_OPERATOR_EQUAL;
    Token_Kind operator_token = parse_token_current(parser)->kind;
    if (operator_token == TOKEN_KIND_GREATER) {
        operator = AST_COMPARISON_OPERATOR_GREATER;
    } else if (operator_token == TOKEN_KIND_GREATER_EQUALS) {
        operator = AST_COMPARISON_OPERATOR_GREATER_EQUAL;
    } else if (operator_token == TOKEN_KIND_LESS) {
        operator = AST_COMPARISON_OPERATOR_LESS;
    } else if (operator_token == TOKEN_KIND_LESS_EQUALS) {
        operator = AST_COMPARISON_OPERATOR_LESS_EQUAL;
    } else if (operator_token == TOKEN_KIND_NOT_EQUALS) {
        operator = AST_COMPARISON_OPERATOR_NOT_EQUAL;
    } else if (operator_token != TOKEN_KIND_EQUALS_EQUALS) {
        // Not a comparison, so the expression is the sum alone.
        return left;
    }
    parse_token_advance(parser);

    Ast_Node_Index right = parse_sum(parser);
    if (right == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index comparison = parse_node_make(parser, AST_NODE_TYPE_COMPARISON);
    if (comparison == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[comparison].payload.comparison.operator = operator;
    parse_node_append_child(parser, comparison, left);
    parse_node_append_child(parser, comparison, right);

    return comparison;
}

/**
 * Parses `name: Type`. The node for the parameter has the name in its payload and one child, the
 * type, which is a type name or an array type.
 */
static Ast_Node_Index parse_parameter(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token const *name = parse_token_current(parser);
    // `$T: type_id` is a type parameter: its name, without the `$`, is a type in the procedure or
    // the struct, which each use of it gives, and its type is the word `type_id`.
    bool is_type_parameter = name->kind == TOKEN_KIND_TYPE_PARAMETER;
    if (name->kind != TOKEN_KIND_IDENTIFIER && not is_type_parameter) {
        return parse_fail(parser, STR("a parameter name"));
    }

    Ast_Node_Index parameter = parse_node_make(parser, AST_NODE_TYPE_PARAMETER);
    if (parameter == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    Str parameter_name = name->payload.identifier.text;
    if (is_type_parameter) {
        assert(parameter_name.length > 1);
        parameter_name = str_make(parameter_name.bytes + 1, parameter_name.length - 1);
    }
    parser->nodes[parameter].payload.parameter.name = parameter_name;
    parse_token_advance(parser);

    if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, STR("':'"))) {
        return AST_NODE_INDEX_NONE;
    }

    Token const *type_token = parse_token_current(parser);
    if (is_type_parameter || type_token->kind == TOKEN_KIND_KEYWORD_TYPE_ID) {
        if (not is_type_parameter) {
            return parse_fail(parser, STR("a type name, because a parameter of the type 'type_id' "
                                          "has '$' before its name, as in '$T: type_id'"));
        }
        if (type_token->kind != TOKEN_KIND_KEYWORD_TYPE_ID) {
            return parse_fail(parser, STR("'type_id', because a parameter that has '$' before its "
                                          "name is a type"));
        }
        // The type is the word, which is a name to every stage after this one, see
        // `ast_parameter_is_type`. A keyword token has its text like a name does.
        Ast_Node_Index type = parse_node_make(parser, AST_NODE_TYPE_TYPE_NAME);
        if (type == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[type].payload.type_name.name = type_token->payload.identifier.text;
        parse_token_advance(parser);
        parse_node_append_child(parser, parameter, type);
        assert(parser->nodes[parameter].first_child == type);
        return parameter;
    }

    Ast_Node_Index type = parse_type(parser, STR("a type name"));
    if (type == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, parameter, type);
    assert(parser->nodes[parameter].first_child == type);

    // A default value, `alpha: F64 = 1.0`, is a literal, which a call that gives no argument for
    // the parameter is given a copy of.
    if (parse_token_current(parser)->kind == TOKEN_KIND_EQUALS) {
        parse_token_advance(parser);
        size_t value_token = parser->token_index;
        Ast_Node_Index value = parse_expression(parser);
        if (value == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        Ast_Node_Type value_type = parser->nodes[value].node_type;
        if (value_type != AST_NODE_TYPE_INTEGER_LITERAL &&
            value_type != AST_NODE_TYPE_FLOAT_LITERAL &&
            value_type != AST_NODE_TYPE_RUNE_LITERAL &&
            value_type != AST_NODE_TYPE_STRING_LITERAL &&
            value_type != AST_NODE_TYPE_BOOL_LITERAL && value_type != AST_NODE_TYPE_NIL_LITERAL &&
            value_type != AST_NODE_TYPE_ENUM_LITERAL) {
            parse_fail(parser, STR("a literal as the default value of a parameter"));
            // The error is at the value, and not at the token after it.
            parser->error_token_index = value_token;
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, parameter, value);
    }
    return parameter;
}

/**
 * Parses one statement of a body: a `return`, or a statement that starts with a name, which is a
 * variable definition when a `:` follows the name and an assignment otherwise.
 */
static Ast_Node_Index parse_statement(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token_Kind next = parse_token_current(parser)->kind;
    if (next == TOKEN_KIND_KEYWORD_RETURN) {
        return parse_return_statement(parser);
    }
    if (next == TOKEN_KIND_KEYWORD_BREAK || next == TOKEN_KIND_KEYWORD_CONTINUE) {
        return parse_jump_statement(parser);
    }
    if (next == TOKEN_KIND_KEYWORD_CONTEXT) {
        return parse_assignment(parser);
    }
    if (next == TOKEN_KIND_IDENTIFIER) {
        // The name is not the last token, because the last one is `END`.
        assert(parser->token_index + 1 < parser->token_count);
        Token_Kind after_name = parser->tokens[parser->token_index + 1].kind;
        if (after_name == TOKEN_KIND_TYPE_SEPARATOR) {
            return parse_variable_definition(parser);
        }
        if (after_name == TOKEN_KIND_COMMA) {
            return parse_results_definition(parser);
        }
        if (after_name == TOKEN_KIND_PARENTHESIS_LEFT) {
            return parse_call_statement(parser);
        }
        return parse_assignment(parser);
    }

    return parse_fail(parser, STR("a statement"));
}

/**
 * Parses `name += value`, or the same with another assignment operator, or `name = value`. The
 * node for the assignment has two children: the target and the value. The target is the name, as an
 * identifier, or an element of an array or a field of a struct, which has subscripts and field
 * names after the name. The node is made before the name, like the node of every statement, so
 * that the nodes of a statement come after it in the order of the source, which the analysis
 * relies on. A target that is followed by anything else than an assignment operator is the error
 * here.
 */
static Ast_Node_Index parse_assignment(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index + 1 < parser->token_count);

    // The kind of assignment depends on the operator after the target, which is only known once
    // the target is parsed, so the node gets its type below.
    Ast_Node_Index assignment = parse_node_make(parser, AST_NODE_TYPE_ADDITION_ASSIGNMENT);
    if (assignment == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index target = parse_identifier(parser);
    if (target == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    target = parse_subscripts(parser, target);
    if (target == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, assignment, target);

    // The error for anything else is at the token after the target.
    Token_Kind operator = parse_token_current(parser)->kind;
    Ast_Node_Type node_type = AST_NODE_TYPE_ADDITION_ASSIGNMENT;
    if (operator == TOKEN_KIND_SLASH_EQUALS) {
        node_type = AST_NODE_TYPE_DIVISION_ASSIGNMENT;
    } else if (operator == TOKEN_KIND_ASTERISK_EQUALS) {
        node_type = AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT;
    } else if (operator == TOKEN_KIND_MINUS_EQUALS) {
        node_type = AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT;
    } else if (operator == TOKEN_KIND_EQUALS) {
        node_type = AST_NODE_TYPE_ASSIGNMENT;
    } else if (operator != TOKEN_KIND_PLUS_EQUALS) {
        return parse_fail(parser, STR("':' or an assignment operator"));
    }
    parser->nodes[assignment].node_type = node_type;
    parse_token_advance(parser);

    Ast_Node_Index value = parse_expression(parser);
    if (value == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, assignment, value);

    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }

    assert(parser->nodes[assignment].first_child == target);
    assert(parser->nodes[assignment].last_child == value);
    return assignment;
}

/**
 * Parses `name := value` or `name : Type = value`. The node for the variable has the name in its
 * payload. Its children are the type, when the definition has one, and then the value.
 */
static Ast_Node_Index parse_variable_definition(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token const *name = parse_token_current(parser);
    if (name->kind != TOKEN_KIND_IDENTIFIER) {
        return parse_fail(parser, STR("a variable name"));
    }

    Ast_Node_Index definition = parse_node_make(parser, AST_NODE_TYPE_VARIABLE_DEFINITION);
    if (definition == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[definition].payload.variable_definition.name = name->payload.identifier.text;
    parse_token_advance(parser);

    if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, STR("':'"))) {
        return AST_NODE_INDEX_NONE;
    }

    // `:=` has no type, which is then deduced from the value. Otherwise the type comes before `=`.
    bool has_type = false;
    if (parse_token_current(parser)->kind != TOKEN_KIND_EQUALS) {
        Ast_Node_Index type = parse_type(parser, STR("a type name or '='"));
        if (type == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, definition, type);
        has_type = true;
    }

    // A variable with a type can leave its value out, as in `p : Person`. It then gets the default
    // value of its type, so the type is the only child.
    Token_Kind after_type = parse_token_current(parser)->kind;
    if (has_type && (after_type == TOKEN_KIND_INDENTATION || after_type == TOKEN_KIND_END)) {
        return definition;
    }
    Str expected = STR("'='");
    if (has_type) {
        expected = STR("'=' or the end of the line");
    }
    if (not parse_token_expect(parser, TOKEN_KIND_EQUALS, expected)) {
        return AST_NODE_INDEX_NONE;
    }

    if (parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_MAP) {
        if (not parse_map_literal(parser, definition,
                                  parser->nodes[definition].payload.variable_definition.name) ||
            not parse_line_end_expect(parser)) {
            return AST_NODE_INDEX_NONE;
        }
        return definition;
    }

    Ast_Node_Index value = parse_expression(parser);
    if (value == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, definition, value);

    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }

    assert(parser->nodes[definition].last_child == value);
    return definition;
}

/**
 * Parses `first, second := call(...)`, the definition of the values that a call returns. The first
 * name is the node that has the call, made first like the node of every statement, and the nodes
 * of the other names are made after the call, so that they are not in scope in its arguments, in
 * the order of the source. The caller appends the other names after the first, see
 * `parse_procedure_body`. Returns the first name.
 */
static Ast_Node_Index parse_results_definition(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    // The names are kept until the call is parsed, because their nodes come after it.
    Str names[PARSE_RESULT_COUNT_MAX];
    uint32_t offsets[PARSE_RESULT_COUNT_MAX];
    size_t name_count = 0;
    // Every name consumes a token, so there are fewer names than tokens, which bounds the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token const *name = parse_token_current(parser);
        if (name->kind != TOKEN_KIND_IDENTIFIER) {
            return parse_fail(parser, STR("a variable name"));
        }
        if (name_count == PARSE_RESULT_COUNT_MAX) {
            return parse_fail(parser, STR("fewer names, because a call returns up to 8 values"));
        }
        names[name_count] = name->payload.identifier.text;
        offsets[name_count] = name->source_offset;
        name_count += 1;
        parse_token_advance(parser);
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }
    assert(name_count >= 2);

    Ast_Node_Index leader = parse_node_make(parser, AST_NODE_TYPE_VARIABLE_DEFINITION);
    if (leader == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[leader].source_offset = offsets[0];
    parser->nodes[leader].payload.variable_definition.name = names[0];
    parser->nodes[leader].result_count = (uint16_t)name_count;

    // Only `:=` is accepted: the values are new variables, whose types are those of the results.
    if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, STR("':='"))) {
        return AST_NODE_INDEX_NONE;
    }
    if (not parse_token_expect(parser, TOKEN_KIND_EQUALS, STR("'=' after ':', because the types "
                                                              "of several names are deduced"))) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index value = parse_expression(parser);
    if (value == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, leader, value);

    for (size_t i = 1; i < name_count; i += 1) {
        Ast_Node_Index definition = parse_node_make(parser, AST_NODE_TYPE_VARIABLE_DEFINITION);
        if (definition == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[definition].source_offset = offsets[i];
        parser->nodes[definition].payload.variable_definition.name = names[i];
        parser->nodes[definition].result_index = (uint16_t)i;
    }

    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }
    return leader;
}

static Ast_Node_Index parse_return_statement(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    // The node is made at the keyword, so that it is where the statement starts in the source.
    Ast_Node_Index statement = parse_node_make(parser, AST_NODE_TYPE_RETURN_STATEMENT);
    if (statement == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    // The analysis points at the word when a `return` is where it cannot be, inside a `defer`.
    parser->nodes[statement].payload.jump.keyword =
        parse_token_current(parser)->payload.identifier.text;

    if (not parse_token_expect(parser, TOKEN_KIND_KEYWORD_RETURN, STR("'return'"))) {
        return AST_NODE_INDEX_NONE;
    }

    // A line that ends here gives no value, which is how a procedure that returns nothing is left.
    // A procedure that has a return type is given a value, so there it lacks one. The return type
    // is told, which is what is wanted, and not the expressions that could start one.
    Token const *after = parse_token_current(parser);
    bool is_line_end = after->kind == TOKEN_KIND_INDENTATION || after->kind == TOKEN_KIND_END;
    if (is_line_end) {
        // A `return` is only parsed as a statement of a body.
        assert(parser->procedure != AST_NODE_INDEX_NONE);
        Ast_Node const *procedure = &parser->nodes[parser->procedure];
        size_t return_count = ast_procedure_return_count(procedure);
        if (return_count == 0) {
            assert(parser->nodes[statement].first_child == AST_NODE_INDEX_NONE);
            return statement;
        }
        // The types are written one after the other in the source, so from the first to the end
        // of the last is the text that the source has for all of them.
        Str first = ast_procedure_return_type_at(procedure, 0);
        Str last = ast_procedure_return_type_at(procedure, return_count - 1);
        parser->status = PARSE_STATUS_RETURN_VALUE_MISSING;
        parser->expected = str_make(first.bytes, (size_t)(last.bytes - first.bytes) + last.length);
        parser->error_token_index = parser->token_index;
        return AST_NODE_INDEX_NONE;
    }

    // Every value consumes a token, so there are fewer values than tokens, which bounds the loop.
    // A comma means that another value has to follow.
    Ast_Node_Index first_value = AST_NODE_INDEX_NONE;
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Ast_Node_Index value = parse_expression(parser);
        if (value == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, statement, value);
        if (first_value == AST_NODE_INDEX_NONE) {
            first_value = value;
        }
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }

    if (not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }

    assert(parser->nodes[statement].first_child == first_value);
    return statement;
}

/**
 * Checks that the line ends at the current token. There is no end-of-line token, so the next
 * line, or the end, must follow directly. Records an error and returns false when it does not.
 */
static bool parse_line_end_expect(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token_Kind next = parse_token_current(parser)->kind;
    bool is_line_end = next == TOKEN_KIND_INDENTATION || next == TOKEN_KIND_END;
    if (not is_line_end) {
        // The false return value reports the failure, so the node index is not needed.
        (void)parse_fail(parser, STR("the end of the line"));
        return false;
    }

    return true;
}

/**
 * Parses terms separated by `+`, `-`, `++`, `|` or `~`, which have the same precedence. They are left
 * associative, so `a - b + c` is `(a - b) + c`: each operator makes a node that takes the
 * expression so far as its left operand. The operands of these operators are terms, see `parse_term`, so the
 * operators of a term bind tighter: `a + b * c` is `a + (b * c)`.
 */
static Ast_Node_Index parse_sum(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Ast_Node_Index left = parse_term(parser);
    if (left == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    // Every operator consumes a token, so there are fewer operators than tokens, which bounds
    // the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token_Kind operator = parse_token_current(parser)->kind;
        if (operator != TOKEN_KIND_PLUS && operator != TOKEN_KIND_MINUS &&
            operator != TOKEN_KIND_PLUS_PLUS && operator != TOKEN_KIND_PIPE &&
            operator != TOKEN_KIND_TILDE) {
            break;
        }
        parse_token_advance(parser);

        Ast_Node_Index right = parse_term(parser);
        if (right == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }

        Ast_Node_Type node_type = AST_NODE_TYPE_ADDITION;
        if (operator == TOKEN_KIND_MINUS) {
            node_type = AST_NODE_TYPE_SUBTRACTION;
        } else if (operator == TOKEN_KIND_PLUS_PLUS) {
            node_type = AST_NODE_TYPE_CONCATENATION;
        } else if (operator == TOKEN_KIND_PIPE) {
            node_type = AST_NODE_TYPE_BITWISE_OR;
        } else if (operator == TOKEN_KIND_TILDE) {
            node_type = AST_NODE_TYPE_BITWISE_XOR;
        }
        Ast_Node_Index arithmetic = parse_node_make(parser, node_type);
        if (arithmetic == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        if (node_type == AST_NODE_TYPE_CONCATENATION) {
            // The string literal that the analysis gives the text of the result, right after the
            // node, see `AST_NODE_TYPE_CONCATENATION`.
            Ast_Node_Index result = parse_node_make(parser, AST_NODE_TYPE_STRING_LITERAL);
            if (result == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            assert(result == arithmetic + 1);
            parser->nodes[result].payload.string_literal.text = STR("");
        }
        parse_node_append_child(parser, arithmetic, left);
        parse_node_append_child(parser, arithmetic, right);
        left = arithmetic;
    }

    return left;
}

/**
 * Parses operands separated by `*`, `/`, `%`, `%%`, `&`, `&~`, `<<` or `>>`, which have the same precedence, a higher one than
 * the operators of `parse_sum`. Like them, they are left associative, so `a / b * c` is
 * `(a / b) * c`.
 */
static Ast_Node_Index parse_term(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Ast_Node_Index left = parse_operand(parser);
    if (left == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    // Every operator consumes a token, so there are fewer operators than tokens, which bounds
    // the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token_Kind operator = parse_token_current(parser)->kind;
        if (operator != TOKEN_KIND_ASTERISK && operator != TOKEN_KIND_SLASH &&
            operator != TOKEN_KIND_AMPERSAND && operator != TOKEN_KIND_AMPERSAND_TILDE &&
            operator != TOKEN_KIND_SHIFT_LEFT && operator != TOKEN_KIND_SHIFT_RIGHT &&
            operator != TOKEN_KIND_PERCENT && operator != TOKEN_KIND_PERCENT_PERCENT) {
            break;
        }
        parse_token_advance(parser);

        Ast_Node_Index right = parse_operand(parser);
        if (right == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }

        Ast_Node_Type node_type = AST_NODE_TYPE_MULTIPLICATION;
        if (operator == TOKEN_KIND_SLASH) {
            node_type = AST_NODE_TYPE_DIVISION;
        } else if (operator == TOKEN_KIND_AMPERSAND) {
            node_type = AST_NODE_TYPE_BITWISE_AND;
        } else if (operator == TOKEN_KIND_AMPERSAND_TILDE) {
            node_type = AST_NODE_TYPE_BITWISE_AND_NOT;
        } else if (operator == TOKEN_KIND_SHIFT_LEFT) {
            node_type = AST_NODE_TYPE_SHIFT_LEFT;
        } else if (operator == TOKEN_KIND_SHIFT_RIGHT) {
            node_type = AST_NODE_TYPE_SHIFT_RIGHT;
        } else if (operator == TOKEN_KIND_PERCENT) {
            node_type = AST_NODE_TYPE_MODULO;
        } else if (operator == TOKEN_KIND_PERCENT_PERCENT) {
            node_type = AST_NODE_TYPE_REMAINDER;
        }
        Ast_Node_Index arithmetic = parse_node_make(parser, node_type);
        if (arithmetic == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, arithmetic, left);
        parse_node_append_child(parser, arithmetic, right);
        left = arithmetic;
    }

    return left;
}

/**
 * Parses a call, `name(argument, argument)`, where the arguments are expressions separated by
 * commas, and there may be none. The node of the call is made before the nodes of its arguments.
 * A call is an operand, so it binds tighter than any operator: `f(x) + 1` is `(f(x)) + 1`.
 */
static Ast_Node_Index parse_call(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index + 1 < parser->token_count);

    Token const *name = parse_token_current(parser);
    if (name->kind != TOKEN_KIND_IDENTIFIER) {
        return parse_fail(parser, STR("a name"));
    }

    Ast_Node_Index call = parse_node_make(parser, AST_NODE_TYPE_CALL);
    if (call == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[call].payload.call.name = name->payload.identifier.text;
    parse_token_advance(parser);

    if (str_equals(name->payload.identifier.text, STR("int_to_str"))) {
        // The string literal that the analysis gives the text of the number, right after the node,
        // see `AST_NODE_TYPE_CALL`.
        Ast_Node_Index result = parse_node_make(parser, AST_NODE_TYPE_STRING_LITERAL);
        if (result == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        assert(result == call + 1);
        parser->nodes[result].payload.string_literal.text = STR("");
    }

    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'('"))) {
        return AST_NODE_INDEX_NONE;
    }

    // The context of the procedure is the first argument, which the analysis takes out again when
    // the call is not of a procedure that has one. A call outside the body of a procedure, such as
    // in a constant or in the arguments of an attribute, is evaluated when the program is
    // compiled, has no context to give, and is of a built-in procedure.
    // A contextless procedure has none to give either.
    if (parser->procedure != AST_NODE_INDEX_NONE &&
        ast_signature_takes_context(parser->nodes, parser->procedure)) {
        Ast_Node_Index context = parse_context_argument_make(parser);
        if (context == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, call, context);
    }

    // The built-in `make` takes the type of what it makes before its other arguments, as in
    // `make([]Byte, 16)`, and a type is not an expression, so it is parsed as one here, by the name
    // of the call. Whether the type is one that `make` makes is for the target to tell.
    bool is_make = str_equals(name->payload.identifier.text, STR("make"));
    if (is_make && parse_token_current(parser)->kind != TOKEN_KIND_PARENTHESIS_RIGHT) {
        Ast_Node_Index type = parse_type(parser, STR("the type of the array slice to make"));
        if (type == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, call, type);
        // A call with the type alone is parsed, so that the target can say what is missing.
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("',' or ')'"))) {
                return AST_NODE_INDEX_NONE;
            }
            return call;
        }
        parse_token_advance(parser);
    }

    if (parse_token_current(parser)->kind != TOKEN_KIND_PARENTHESIS_RIGHT) {
        // Every argument consumes a token, so there are fewer arguments than tokens, which bounds
        // the loop.
        bool has_named = false;
        for (size_t i = 0; i < parser->token_count; i += 1) {
            // A type can be given to a type parameter of a polymorphic procedure, see
            // `ast_parameter_is_type`. A type that is a name is a name like any other here, which
            // the analysis tells apart, but a pointer type and the type of an array slice start
            // as no expression does, and are parsed as types.
            Token_Kind first = parse_token_current(parser)->kind;
            bool is_type = first == TOKEN_KIND_CARET || first == TOKEN_KIND_KEYWORD_MAP ||
                           (first == TOKEN_KIND_BRACKET_LEFT &&
                            parser->tokens[parser->token_index + 1].kind ==
                                TOKEN_KIND_BRACKET_RIGHT);
            Ast_Node_Index argument = AST_NODE_INDEX_NONE;
            // `name = value` gives the argument for the parameter of that name.
            bool is_named = first == TOKEN_KIND_IDENTIFIER &&
                            parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_EQUALS;
            if (is_named) {
                Token const *argument_name = parse_token_current(parser);
                argument = parse_node_make(parser, AST_NODE_TYPE_NAMED_ARGUMENT);
                if (argument == AST_NODE_INDEX_NONE) {
                    return AST_NODE_INDEX_NONE;
                }
                parser->nodes[argument].payload.named_argument.name =
                    argument_name->payload.identifier.text;
                parse_token_advance(parser);
                parse_token_advance(parser);
                Ast_Node_Index value = parse_expression(parser);
                if (value == AST_NODE_INDEX_NONE) {
                    return AST_NODE_INDEX_NONE;
                }
                parse_node_append_child(parser, argument, value);
                has_named = true;
            } else if (has_named) {
                return parse_fail(parser, STR("a named argument, because the arguments after a "
                                              "named one are named too"));
            } else if (is_type) {
                argument = parse_type(parser, STR("a type"));
                // A brace after the type of a map starts a map literal, which is not an argument.
                if (argument != AST_NODE_INDEX_NONE && first == TOKEN_KIND_KEYWORD_MAP &&
                    parse_token_current(parser)->kind == TOKEN_KIND_BRACE_LEFT) {
                    return parse_fail(parser, STR("a map literal only as the value of a new "
                                                  "variable, as in 'ages := map[Str]Int{}'"));
                }
            } else {
                argument = parse_expression(parser);
            }
            if (argument == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parse_node_append_child(parser, call, argument);

            if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
                break;
            }
            parse_token_advance(parser);
        }
    }

    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("',' or ')'"))) {
        return AST_NODE_INDEX_NONE;
    }

    return call;
}

/**
 * Parses a line that is a call, such as `greet(name)`, whose value, if the procedure has one, is
 * not used. The node of the statement is made before the nodes of the call, like the node of every
 * statement.
 */
static Ast_Node_Index parse_call_statement(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    Ast_Node_Index statement = parse_node_make(parser, AST_NODE_TYPE_CALL_STATEMENT);
    if (statement == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index call = parse_call(parser);
    if (call == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, statement, call);

    return statement;
}

/**
 * Parses an operand with any number of `@` before it, which take its address. `@` binds tighter
 * than every operator, but looser than what follows a name, so `@p.x` is the address of the field
 * `p.x` and `@a[2]` the address of the element `a[2]`. Like `not`, the `@` are counted and the
 * nodes are made after the operand, so that the parser does not call itself. Whether the operand
 * has an address, which `@@x` and `@f(x)` do not, is for the target to tell.
 */
static Ast_Node_Index parse_operand(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    // `cast(Type)` and `transmute(Type)` come first, and have the whole operand after it, also the
    // `@` of it. The type is kept until the operand is parsed, so that the node is made after the
    // operand like the node of `not`, and a cast cannot follow a cast, so the parser does not call
    // itself.
    bool is_transmute = parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_TRANSMUTE;
    bool is_cast = parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_CAST || is_transmute;
    Str cast_type_name = {0};
    uint32_t cast_offset = parse_token_current(parser)->source_offset;
    if (is_cast) {
        parse_token_advance(parser);
        if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'('"))) {
            return AST_NODE_INDEX_NONE;
        }
        Token const *type_name = parse_token_current(parser);
        Token const *array_start = NULL;
        // The type of an array, as in `cast([4]Byte)r`: a length between brackets, which is part
        // of the text of the type, and the name of the type of the elements. A transmute has no
        // length there, as in `transmute([]Byte)s`, because it gives an array slice. A transmute
        // can also be to a pointer, as in `transmute(^Node)p`, whose carets are part of the text.
        if (is_transmute && type_name->kind == TOKEN_KIND_CARET) {
            array_start = type_name;
            // Every step consumes a token, which bounds the loop.
            for (size_t i = 0; i < parser->token_count; i += 1) {
                if (parse_token_current(parser)->kind != TOKEN_KIND_CARET) {
                    break;
                }
                parse_token_advance(parser);
            }
            type_name = parse_token_current(parser);
        } else if (type_name->kind == TOKEN_KIND_BRACKET_LEFT) {
            array_start = type_name;
            parse_token_advance(parser);
            if (not is_transmute) {
                if (parse_token_current(parser)->kind != TOKEN_KIND_INTEGER_LITERAL) {
                    return parse_fail(parser, STR("the length of the array to cast to"));
                }
                parse_token_advance(parser);
            }
            if (not parse_token_expect(parser, TOKEN_KIND_BRACKET_RIGHT, STR("']'"))) {
                return AST_NODE_INDEX_NONE;
            }
            type_name = parse_token_current(parser);
        }
        if (type_name->kind != TOKEN_KIND_IDENTIFIER) {
            return parse_fail(parser, is_transmute ? STR("the name of the type to transmute to")
                                                   : STR("the name of the type to cast to"));
        }
        cast_type_name = type_name->payload.identifier.text;
        if (array_start != NULL) {
            // The text is a view of the source from the bracket to the end of the name, which
            // are in one place, so it is found from where the name is.
            size_t distance = type_name->source_offset - array_start->source_offset;
            cast_type_name = str_make(cast_type_name.bytes - distance,
                                      distance + cast_type_name.length);
        }
        parse_token_advance(parser);
        if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"))) {
            return AST_NODE_INDEX_NONE;
        }
    }

    size_t address_count = 0;
    // Every `@` consumes a token, so there are fewer of them than tokens, which bounds the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (parse_token_current(parser)->kind != TOKEN_KIND_AT) {
            break;
        }
        parse_token_advance(parser);
        address_count += 1;
    }

    Ast_Node_Index operand = parse_operand_value(parser);
    if (operand == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    for (size_t i = 0; i < address_count; i += 1) {
        Ast_Node_Index address = parse_node_make(parser, AST_NODE_TYPE_ADDRESS_OF);
        if (address == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, address, operand);
        operand = address;
    }

    if (is_cast) {
        Ast_Node_Index cast =
            parse_node_make(parser, is_transmute ? AST_NODE_TYPE_TRANSMUTE : AST_NODE_TYPE_CAST);
        if (cast == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        // An error about the cast points at its word, and not at what follows the operand.
        parser->nodes[cast].source_offset = cast_offset;
        parser->nodes[cast].payload.cast.type_name = cast_type_name;
        parse_node_append_child(parser, cast, operand);
        operand = cast;
    }

    return operand;
}

/**
 * Parses a value: an integer literal, a string literal, `true` or `false`, the name of
 * something, such as a parameter, or a call of a procedure, or an array literal, or an expression
 * in parentheses. The name and the array literal can have subscripts after them.
 */
static Ast_Node_Index parse_operand_value(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token_Kind next = parse_token_current(parser)->kind;
    if (next == TOKEN_KIND_INTEGER_LITERAL) {
        return parse_integer_literal(parser);
    }
    if (next == TOKEN_KIND_FLOAT_LITERAL) {
        return parse_float_literal(parser);
    }
    if (next == TOKEN_KIND_RUNE_LITERAL) {
        return parse_rune_literal(parser);
    }
    if (next == TOKEN_KIND_MINUS) {
        return parse_negative_number_literal(parser);
    }
    if (next == TOKEN_KIND_KEYWORD_CONTEXT) {
        Ast_Node_Index context = parse_identifier(parser);
        if (context == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        return parse_subscripts(parser, context);
    }
    if (next == TOKEN_KIND_IDENTIFIER) {
        // The name is not the last token, because the last one is `END`.
        assert(parser->token_index + 1 < parser->token_count);
        if (parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_PARENTHESIS_LEFT &&
            not parse_struct_literal_is_polymorphic(parser)) {
            return parse_call(parser);
        }
        // A polymorphic struct with its type arguments and a brace starts a struct literal too,
        // such as `Pair(Int) { ... }`.
        if (parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_PARENTHESIS_LEFT) {
            Ast_Node_Index literal = parse_struct_literal(parser);
            if (literal == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            return parse_subscripts(parser, literal);
        }
        // A name directly followed by a brace starts a struct literal, such as `Person { ... }`.
        if (parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_BRACE_LEFT) {
            Ast_Node_Index literal = parse_struct_literal(parser);
            if (literal == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            return parse_subscripts(parser, literal);
        }
        Ast_Node_Index identifier = parse_identifier(parser);
        if (identifier == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        return parse_subscripts(parser, identifier);
    }
    if (next == TOKEN_KIND_BRACKET_LEFT) {
        Ast_Node_Index literal = parse_array_literal(parser);
        if (literal == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        return parse_subscripts(parser, literal);
    }
    if (next == TOKEN_KIND_STRING_LITERAL) {
        return parse_string_literal(parser);
    }
    if (next == TOKEN_KIND_KEYWORD_TRUE || next == TOKEN_KIND_KEYWORD_FALSE) {
        return parse_bool_literal(parser);
    }
    if (next == TOKEN_KIND_DOT) {
        // `.RED` is the member of an enum that the place of the literal knows.
        parse_token_advance(parser);
        Token const *member_name = parse_token_current(parser);
        if (member_name->kind != TOKEN_KIND_IDENTIFIER) {
            return parse_fail(parser, STR("the name of a member of an enum after '.'"));
        }
        Ast_Node_Index literal = parse_node_make(parser, AST_NODE_TYPE_ENUM_LITERAL);
        if (literal == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[literal].payload.enum_literal.name = member_name->payload.identifier.text;
        parse_token_advance(parser);
        return literal;
    }
    if (next == TOKEN_KIND_KEYWORD_TYPE_INFO_OF) {
        return parse_type_info_of(parser);
    }
    if (next == TOKEN_KIND_KEYWORD_TYPE_OF) {
        return parse_type_of(parser);
    }
    if (next == TOKEN_KIND_PARENTHESIS_LEFT) {
        return parse_group(parser);
    }
    if (next == TOKEN_KIND_KEYWORD_MAP) {
        return parse_fail(parser, STR("a map literal only as the value of a new variable, as in "
                                      "'ages := map[Str]Int{}'"));
    }
    if (next == TOKEN_KIND_KEYWORD_NIL) {
        Ast_Node_Index nil = parse_node_make(parser, AST_NODE_TYPE_NIL_LITERAL);
        if (nil == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_token_advance(parser);
        return nil;
    }

    return parse_fail(parser, STR("an integer literal, a float literal, a rune literal, a string "
                                  "literal, 'true', 'false', 'nil', a name, a call, an array "
                                  "literal, a struct literal, 'cast', 'transmute', 'type_info_of', "
                                  "'type_of', '(' or a member of an enum such as '.RED'"));
}

/**
 * Parses `(expression)`, which groups an expression, so that it is one operand of the operator
 * next to it whatever its own operators are: `a * (b + c)`. The parentheses are the order of the
 * tree and nothing else, so there is no node for them, and the node that is returned is the one of
 * the expression between them. Nothing follows them but an operator: a subscript, a field or a
 * caret follows the name that it is part of, as in `p^.x`.
 */
static Ast_Node_Index parse_group(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_PARENTHESIS_LEFT);

    if (parser->parenthesis_depth >= PARSE_PARENTHESIS_DEPTH_MAX) {
        return parse_fail(parser, STR("fewer nested parentheses"));
    }
    parse_token_advance(parser);

    parser->parenthesis_depth += 1;
    Ast_Node_Index expression = parse_expression(parser);
    parser->parenthesis_depth -= 1;
    if (expression == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"))) {
        return AST_NODE_INDEX_NONE;
    }

    return expression;
}

/**
 * Parses `type_info_of(Type)`, the information about a type, and the subscripts that follow it,
 * such as the `.members` of `type_info_of(Color).members`. The node has the type as its child.
 * Returns the node of the last subscript, or the node itself when there is none.
 */
static Ast_Node_Index parse_type_info_of(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_TYPE_INFO_OF);

    Ast_Node_Index info = parse_node_make(parser, AST_NODE_TYPE_TYPE_INFO_OF);
    if (info == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_token_advance(parser);
    parser->has_type_info = true;

    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'('"))) {
        return AST_NODE_INDEX_NONE;
    }
    Ast_Node_Index type = parse_type_name(parser, STR("the name of a type"), false);
    if (type == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, info, type);
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"))) {
        return AST_NODE_INDEX_NONE;
    }

    return parse_subscripts(parser, info);
}

/**
 * Parses `type_of(expression)`, the type of an expression. The node has the expression as its
 * child, and nothing follows it, because a type has no fields or elements.
 */
static Ast_Node_Index parse_type_of(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_TYPE_OF);

    Ast_Node_Index type_of = parse_node_make(parser, AST_NODE_TYPE_TYPE_OF);
    if (type_of == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    // The word is kept so that an error about the operator can point at it.
    parser->nodes[type_of].payload.jump.keyword =
        parse_token_current(parser)->payload.identifier.text;
    parse_token_advance(parser);

    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'('"))) {
        return AST_NODE_INDEX_NONE;
    }
    // The operand of `type_of` is in parentheses, so it counts towards how deep they are, which
    // bounds how often the parser calls itself.
    if (parser->parenthesis_depth >= PARSE_PARENTHESIS_DEPTH_MAX) {
        return parse_fail(parser, STR("fewer nested parentheses"));
    }
    parser->parenthesis_depth += 1;
    Ast_Node_Index operand = parse_expression(parser);
    parser->parenthesis_depth -= 1;
    if (operand == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, type_of, operand);
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("')'"))) {
        return AST_NODE_INDEX_NONE;
    }

    return type_of;
}

/**
 * Parses the subscripts that follow `operand`, which is the node of a name or of a literal:
 * `[index]` is the element at an index, `[first:end]` is the array slice of the elements from the
 * first index up to, and not including, the end, where the first index can be left out, which is
 * the start, and so can the end, which is the length, `.name` is a field of a struct, `.{id}` is
 * the field of a member ID, and `^` is what a pointer points to. They can follow each other, and
 * each one takes everything before it as its first child. Like the
 * operator of an arithmetic operation, the node of a subscript is made after the nodes of its
 * operands. Returns the node of the last subscript, or `operand` when there is none.
 */
static Ast_Node_Index parse_subscripts(Parser *parser, Ast_Node_Index operand) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(operand < parser->node_count);

    Ast_Node_Index base = operand;
    // Every subscript consumes a token, so there are fewer subscripts than tokens, which bounds
    // the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token_Kind next = parse_token_current(parser)->kind;
        if (next == TOKEN_KIND_CARET) {
            // `p^` follows the pointer `p`. It can follow itself, as in `pp^^`.
            Ast_Node_Index dereference = parse_node_make(parser, AST_NODE_TYPE_DEREFERENCE);
            if (dereference == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parse_token_advance(parser);
            parse_node_append_child(parser, dereference, base);
            base = dereference;
            continue;
        }
        if (next == TOKEN_KIND_DOT) {
            parse_token_advance(parser);
            if (parse_token_current(parser)->kind == TOKEN_KIND_BRACE_LEFT) {
                parse_token_advance(parser);
                Ast_Node_Index member_id = parse_identifier(parser);
                if (member_id == AST_NODE_INDEX_NONE ||
                    not parse_token_expect(parser, TOKEN_KIND_BRACE_RIGHT, STR("'}'"))) {
                    return AST_NODE_INDEX_NONE;
                }
                Ast_Node_Index member = parse_node_make(parser, AST_NODE_TYPE_MEMBER_ACCESS);
                if (member == AST_NODE_INDEX_NONE) {
                    return AST_NODE_INDEX_NONE;
                }
                parse_node_append_child(parser, member, base);
                parse_node_append_child(parser, member, member_id);
                base = member;
                continue;
            }
            Token const *field_name = parse_token_current(parser);
            if (field_name->kind != TOKEN_KIND_IDENTIFIER) {
                return parse_fail(parser, STR("a field name"));
            }
            Ast_Node_Index access = parse_node_make(parser, AST_NODE_TYPE_FIELD_ACCESS);
            if (access == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parser->nodes[access].payload.field_access.name = field_name->payload.identifier.text;
            parse_token_advance(parser);
            parse_node_append_child(parser, access, base);
            base = access;
            continue;
        }
        if (next != TOKEN_KIND_BRACKET_LEFT) {
            break;
        }
        size_t bracket_index = parser->token_index;
        parse_token_advance(parser);

        // The first index can be left out, `a[:4]`, which starts at the first element, so it is a
        // literal of 0 as far as the nodes go.
        bool is_first_omitted = parse_token_current(parser)->kind == TOKEN_KIND_TYPE_SEPARATOR;
        Ast_Node_Index first = AST_NODE_INDEX_NONE;
        if (is_first_omitted) {
            first = parse_node_make(parser, AST_NODE_TYPE_INTEGER_LITERAL);
            if (first == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parser->nodes[first].payload.integer_literal.value = 0;
        } else {
            first = parse_expression(parser);
            if (first == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
        }

        // The end can be left out too, `a[1:]`, which goes to the end of what is sliced.
        Ast_Node_Index end = AST_NODE_INDEX_NONE;
        bool is_slice = parse_token_current(parser)->kind == TOKEN_KIND_TYPE_SEPARATOR;
        bool is_end_omitted = false;
        if (is_slice) {
            parse_token_advance(parser);
            is_end_omitted = parse_token_current(parser)->kind == TOKEN_KIND_BRACKET_RIGHT;
            if (not is_end_omitted) {
                end = parse_expression(parser);
                if (end == AST_NODE_INDEX_NONE) {
                    return AST_NODE_INDEX_NONE;
                }
            }
            if (not parse_token_expect(parser, TOKEN_KIND_BRACKET_RIGHT, STR("']'"))) {
                return AST_NODE_INDEX_NONE;
            }
        } else if (not parse_token_expect(parser, TOKEN_KIND_BRACKET_RIGHT, STR("':' or ']'"))) {
            return AST_NODE_INDEX_NONE;
        }

        Ast_Node_Type node_type = AST_NODE_TYPE_SUBSCRIPT;
        if (is_slice) {
            node_type = AST_NODE_TYPE_SLICE;
        }
        Ast_Node_Index subscript = parse_node_make(parser, node_type);
        if (subscript == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        if (is_slice) {
            parser->nodes[subscript].payload.slice.is_first_omitted = is_first_omitted;
            parser->nodes[subscript].payload.slice.is_end_omitted = is_end_omitted;
        } else {
            parser->nodes[subscript].payload.subscript.bracket =
                parse_source_byte(parser, bracket_index);
        }
        parse_node_append_child(parser, subscript, base);
        parse_node_append_child(parser, subscript, first);
        if (end != AST_NODE_INDEX_NONE) {
            parse_node_append_child(parser, subscript, end);
        }
        base = subscript;
    }

    return base;
}

/**
 * Parses an array literal, `[const]Int { 1, 2, 3 }` or `[3]Int { 1, 2, 3 }`: the type of the array
 * and the elements between braces, which are expressions separated by commas, and there may be
 * none. The type must have a length or `const`, because an array slice has no elements of its own.
 * The node is made before the nodes of its type and elements, which are its children.
 */
static Ast_Node_Index parse_array_literal(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_BRACKET_LEFT);

    // The bracket is not the last token, because the last one is `END`. The error is at the
    // closing bracket, where the length is missing.
    assert(parser->token_index + 1 < parser->token_count);
    if (parser->tokens[parser->token_index + 1].kind == TOKEN_KIND_BRACKET_RIGHT) {
        parse_token_advance(parser);
        return parse_fail(parser, STR("an array length, 'const' or 'dynamic'"));
    }

    if (parser->literal_depth >= AST_BLOCK_DEPTH_MAX) {
        return parse_fail(parser, STR("fewer nested literals"));
    }
    Ast_Node_Index literal = parse_node_make(parser, AST_NODE_TYPE_ARRAY_LITERAL);
    if (literal == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index type = parse_type(parser, STR("an array type"));
    if (type == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_node_append_child(parser, literal, type);

    // A dynamic array is empty where it is made, so it has no braces and no elements.
    if (parser->nodes[type].payload.array_type.length_kind == AST_ARRAY_LENGTH_DYNAMIC) {
        return literal;
    }

    if (not parse_token_expect(parser, TOKEN_KIND_BRACE_LEFT, STR("'{'"))) {
        return AST_NODE_INDEX_NONE;
    }

    // `{ .. = 0 }` gives every element the same value, and is the only element. It needs a length
    // that is a number, because `const` is the number of the elements that are written.
    parse_skip_indentation(parser);
    if (parse_token_current(parser)->kind == TOKEN_KIND_DOT_DOT) {
        if (parser->nodes[type].payload.array_type.length_kind != AST_ARRAY_LENGTH_FIXED &&
            parser->nodes[type].payload.array_type.length_kind != AST_ARRAY_LENGTH_CONSTANT) {
            return parse_fail(parser,
                              STR("a number or a constant as the length of an array that '..' fills"));
        }
        parse_token_advance(parser);
        if (not parse_token_expect(parser, TOKEN_KIND_EQUALS, STR("'=' after '..'"))) {
            return AST_NODE_INDEX_NONE;
        }
        parser->literal_depth += 1;
        Ast_Node_Index value = parse_expression(parser);
        parser->literal_depth -= 1;
        if (value == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, literal, value);
        parser->nodes[literal].payload.array_literal.is_fill = true;
        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind == TOKEN_KIND_COMMA) {
            parse_token_advance(parser);
            parse_skip_indentation(parser);
        }
        if (not parse_token_expect(parser, TOKEN_KIND_BRACE_RIGHT, STR("'}'"))) {
            return AST_NODE_INDEX_NONE;
        }
        return literal;
    }

    // The elements can be on lines of their own, and a comma can come after the last one. Every
    // element consumes a token, so there are fewer elements than tokens, which bounds the loop.
    parser->literal_depth += 1;
    for (size_t i = 0; i < parser->token_count; i += 1) {
        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind == TOKEN_KIND_BRACE_RIGHT) {
            break;
        }

        Ast_Node_Index element = parse_expression(parser);
        if (element == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, literal, element);

        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }
    parser->literal_depth -= 1;

    parse_skip_indentation(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_BRACE_RIGHT, STR("',' or '}'"))) {
        return AST_NODE_INDEX_NONE;
    }

    return literal;
}

/**
 * Skips the indentation tokens of the lines of a literal between braces, which can be spread over
 * several lines. The indentation of those lines is not part of the structure of the program.
 */
static void parse_skip_indentation(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    // Every indentation token is a token, so there are fewer of them than tokens.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (parse_token_current(parser)->kind != TOKEN_KIND_INDENTATION) {
            break;
        }
        parse_token_advance(parser);
    }
}

/**
 * Parses a struct literal, `Person { age = 30, name = "Bob" }`: the name of the struct, and the
 * fields that are given a value between braces. A field is its name, `=` and an expression, or a
 * literal `{ ... }` without a name when the field is a struct of its own. The fields are separated
 * by commas, can be on lines of their own, and can be in any order. A comma can come after the
 * last one. The literal without a name is only parsed as the value of a field, because it gets its
 * type from there. The node is made before the nodes of the fields.
 */
static Ast_Node_Index parse_struct_literal(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    Token const *start = parse_token_current(parser);
    assert(start->kind == TOKEN_KIND_IDENTIFIER ||
           start->kind == TOKEN_KIND_BRACE_LEFT);

    if (parser->literal_depth >= AST_BLOCK_DEPTH_MAX) {
        return parse_fail(parser, STR("fewer nested literals"));
    }
    // The name of a polymorphic struct has its type arguments after it, as in `Pair(Int)`, and the
    // name of the literal is the text of both, like the name of a type, see
    // `parse_type_arguments`. The arguments are checked by parsing them into a type name that is
    // given up afterwards, because the children of a literal are its fields.
    Str name = STR_EMPTY;
    if (start->kind == TOKEN_KIND_IDENTIFIER) {
        name = start->payload.identifier.text;
        parse_token_advance(parser);
    }
    if (start->kind == TOKEN_KIND_IDENTIFIER &&
        parse_token_current(parser)->kind == TOKEN_KIND_PARENTHESIS_LEFT) {
        size_t node_count = parser->node_count;
        Ast_Node_Index type_name = parse_node_make(parser, AST_NODE_TYPE_TYPE_NAME);
        if (type_name == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[type_name].payload.type_name.name = name;
        if (not parse_type_arguments(parser, type_name, start)) {
            return AST_NODE_INDEX_NONE;
        }
        name = parser->nodes[type_name].payload.type_name.name;
        parser->node_count = node_count;
    }

    Ast_Node_Index literal = parse_node_make(parser, AST_NODE_TYPE_STRUCT_LITERAL);
    if (literal == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[literal].payload.struct_literal.name = name;

    if (not parse_token_expect(parser, TOKEN_KIND_BRACE_LEFT, STR("'{'"))) {
        return AST_NODE_INDEX_NONE;
    }

    // The components of a vector are given in order, without names.
    size_t dimension = ast_vector_dimension(name);
    parser->literal_depth += 1;
    if (dimension != 0 && not parse_vector_components(parser, literal, dimension)) {
        return AST_NODE_INDEX_NONE;
    }

    // Every field consumes a token, so there are fewer fields than tokens, which bounds the loop.
    for (size_t i = 0; dimension == 0 && i < parser->token_count; i += 1) {
        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind == TOKEN_KIND_BRACE_RIGHT) {
            break;
        }

        Token const *field_name = parse_token_current(parser);
        if (field_name->kind != TOKEN_KIND_IDENTIFIER) {
            return parse_fail(parser, STR("a field name or '}'"));
        }
        Ast_Node_Index initializer = parse_node_make(parser, AST_NODE_TYPE_FIELD_INITIALIZER);
        if (initializer == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[initializer].payload.field_initializer.name =
            field_name->payload.identifier.text;
        parse_token_advance(parser);
        parse_node_append_child(parser, literal, initializer);

        if (not parse_token_expect(parser, TOKEN_KIND_EQUALS, STR("'='"))) {
            return AST_NODE_INDEX_NONE;
        }
        Ast_Node_Index value = AST_NODE_INDEX_NONE;
        if (parse_token_current(parser)->kind == TOKEN_KIND_BRACE_LEFT) {
            value = parse_struct_literal(parser);
        } else {
            value = parse_expression(parser);
        }
        if (value == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, initializer, value);

        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }
    parser->literal_depth -= 1;

    parse_skip_indentation(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_BRACE_RIGHT, STR("',' or '}'"))) {
        return AST_NODE_INDEX_NONE;
    }

    if (not parse_allocator_literal_complete(parser, literal)) {
        return AST_NODE_INDEX_NONE;
    }
    return literal;
}

/**
 * Gives the literal of a built-in allocator, `Arena_Allocator { ... }` or
 * `General_Purpose_Allocator { ... }`, its field `allocator` with the procedures of `mu:allocator`
 * for it, unless the literal gives the field itself. Returns false after it recorded an error.
 */
static bool parse_allocator_literal_complete(Parser *parser, Ast_Node_Index literal) {
    Str name = parser->nodes[literal].payload.struct_literal.name;
    bool is_arena = str_equals(name, ast_arena_allocator_type_name());
    if (not is_arena && not str_equals(name, ast_general_purpose_allocator_type_name())) {
        return true;
    }
    for (Ast_Node_Index field = parser->nodes[literal].first_child; field != AST_NODE_INDEX_NONE;
         field = parser->nodes[field].next_sibling) {
        if (str_equals(parser->nodes[field].payload.field_initializer.name, STR("allocator"))) {
            return true;
        }
    }

    Ast_Node_Index initializer = parse_node_make(parser, AST_NODE_TYPE_FIELD_INITIALIZER);
    Ast_Node_Index header = parse_node_make(parser, AST_NODE_TYPE_STRUCT_LITERAL);
    if (initializer == AST_NODE_INDEX_NONE || header == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[initializer].payload.field_initializer.name = ast_allocator_field_name();
    parse_node_append_child(parser, literal, initializer);
    parser->nodes[header].payload.struct_literal.name = ast_allocator_type_name();
    parse_node_append_child(parser, initializer, header);

    Str const fields[] = {STR("allocate"), STR("deallocate")};
    Str const procedures[] = {
        is_arena ? STR("mu.arena_allocator_allocate")
                 : STR("mu.general_purpose_allocator_allocate"),
        is_arena ? STR("mu.arena_allocator_deallocate")
                 : STR("mu.general_purpose_allocator_deallocate"),
    };
    for (size_t i = 0; i < 2; i += 1) {
        Ast_Node_Index field = parse_node_make(parser, AST_NODE_TYPE_FIELD_INITIALIZER);
        Ast_Node_Index value = parse_node_make(parser, AST_NODE_TYPE_IDENTIFIER);
        if (field == AST_NODE_INDEX_NONE || value == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[field].payload.field_initializer.name = fields[i];
        parse_node_append_child(parser, header, field);
        parser->nodes[value].payload.identifier.name = procedures[i];
        parse_node_append_child(parser, field, value);
    }
    return true;
}

/**
 * Returns whether the current token, a name that a `(` follows, starts the struct literal of a
 * polymorphic struct, such as `Pair(Int) { ... }`, and not a call: the `)` that closes the
 * parentheses has a `{` after it, which never follows a call. The parentheses are counted, because
 * a type argument can have its own, and a line break ends the search, because a literal does not
 * start on one line with its name and its brace on another.
 */
static bool parse_struct_literal_is_polymorphic(Parser const *parser) {
    assert(parser->tokens[parser->token_index].kind == TOKEN_KIND_IDENTIFIER);

    size_t depth = 0;
    for (size_t index = parser->token_index + 1; index + 1 < parser->token_count; index += 1) {
        Token_Kind kind = parser->tokens[index].kind;
        if (kind == TOKEN_KIND_INDENTATION || kind == TOKEN_KIND_END) {
            return false;
        }
        if (kind == TOKEN_KIND_PARENTHESIS_LEFT) {
            depth += 1;
        } else if (kind == TOKEN_KIND_PARENTHESIS_RIGHT) {
            depth -= 1;
            if (depth == 0) {
                return parser->tokens[index + 1].kind == TOKEN_KIND_BRACE_LEFT;
            }
        }
    }
    return false;
}

/**
 * Parses the definition of a struct after `::`: the word `struct`, `->`, and the fields, which are
 * the lines that are indented one level deeper than the line of the definition, each of them
 * `name: Type`, with the attribute list of the field, such as `#(name("text"))`, before the `:`. A field can be a struct of its own, written `name: struct ->`, whose fields are
 * the lines below it, indented one level deeper still. A line can also be a union match,
 * `union match kind ->`, with its cases one level deeper, each of them `case .MEMBER ->` and
 * the fields of the case one level deeper still. The fields of a case are fields of the struct
 * that the union match is in, and each one has an `AST_NODE_TYPE_UNION_MATCH` after its type. The
 * parts that are open are kept in an array, like the blocks of a procedure, and a line that is
 * indented less than the innermost one closes it, and as many outer ones as it is indented less
 * than. Every struct must have a field, every union match a case and every case a field. The
 * current token is `struct`, and `indentation_level` is the level of the line it is on.
 *
 * A polymorphic struct has its type parameters between parentheses after `struct`, as in
 * `struct($T: type_id) ->`, each one a parameter of the type `type_id`. Their nodes come before the
 * struct, and are written to `type_parameters`, which has room for
 * `AST_STRUCT_TYPE_PARAMETER_COUNT_MAX`, with their number in `*type_parameter_count`, for the
 * caller to make them children of the definition.
 */
static Ast_Node_Index parse_struct_type(Parser *parser, uint32_t indentation_level,
                                        Ast_Node_Index *type_parameters,
                                        size_t *type_parameter_count) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_STRUCT);
    assert(indentation_level < UINT32_MAX);
    assert(type_parameters != NULL);
    assert(type_parameter_count != NULL);

    *type_parameter_count = 0;
    parse_token_advance(parser);
    if (parse_token_current(parser)->kind == TOKEN_KIND_PARENTHESIS_LEFT) {
        parse_token_advance(parser);
        // Every parameter consumes a token, so there are fewer parameters than tokens.
        for (size_t i = 0; i < parser->token_count; i += 1) {
            if (*type_parameter_count == AST_STRUCT_TYPE_PARAMETER_COUNT_MAX) {
                return parse_fail(parser, STR("fewer type parameters"));
            }
            if (parse_token_current(parser)->kind != TOKEN_KIND_TYPE_PARAMETER) {
                return parse_fail(parser, STR("a type parameter, such as '$T: type_id'"));
            }
            Ast_Node_Index parameter = parse_parameter(parser);
            if (parameter == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            type_parameters[*type_parameter_count] = parameter;
            *type_parameter_count += 1;
            if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
                break;
            }
            parse_token_advance(parser);
        }
        if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("',' or ')'"))) {
            return AST_NODE_INDEX_NONE;
        }
    }
    Ast_Node_Index root = parse_node_make(parser, AST_NODE_TYPE_STRUCT_TYPE);
    if (root == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    if (not parse_token_expect(parser, TOKEN_KIND_ARROW, STR("'->'")) ||
        not parse_line_end_expect(parser)) {
        return AST_NODE_INDEX_NONE;
    }

    // The first one is the struct itself, and the others are inside each other.
    Parse_Struct_Frame frames[AST_BLOCK_DEPTH_MAX + 1];
    frames[0] = (Parse_Struct_Frame){
        .discriminant = STR_EMPTY,
        .member = STR_EMPTY,
        .node = root,
        .item_count = 0,
        .level = indentation_level + 1,
        .kind = PARSE_STRUCT_FRAME_KIND_STRUCT,
    };
    size_t frame_count = 1;

    // Each line consumes at least its indentation token, so there are fewer lines than tokens,
    // which bounds the loop. It stops at the first line that is not part of the struct.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Token const *line_start = parse_token_current(parser);
        if (line_start->kind != TOKEN_KIND_INDENTATION) {
            break;
        }

        uint32_t level = line_start->payload.indentation.level;
        while (level < frames[frame_count - 1].level && frame_count > 1) {
            if (frames[frame_count - 1].item_count == 0) {
                return parse_fail(parser,
                                  parse_struct_type_frame_expected(frames[frame_count - 1].kind));
            }
            frame_count -= 1;
        }
        if (level < frames[frame_count - 1].level) {
            break;
        }
        if (level > frames[frame_count - 1].level) {
            return parse_fail(parser, STR("a line that is not indented deeper"));
        }
        parse_token_advance(parser);

        Parse_Struct_Frame *frame = &frames[frame_count - 1];
        frame->item_count += 1;

        // A line of a union match is a case, and a line of a struct is a field or a union match.
        // The case and the union match open a part that is inside the one they are in.
        bool is_union = frame->kind == PARSE_STRUCT_FRAME_KIND_STRUCT &&
                        parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_UNION;
        if (frame->kind == PARSE_STRUCT_FRAME_KIND_UNION || is_union) {
            if (frame_count == AST_BLOCK_DEPTH_MAX + 1) {
                return parse_fail(parser, STR("fewer nested structs"));
            }
            Parse_Struct_Frame opened = parse_struct_type_union_line(parser, frame);
            if (opened.node == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            frames[frame_count] = opened;
            frame_count += 1;
            continue;
        }

        Token const *field_name = parse_token_current(parser);
        if (field_name->kind != TOKEN_KIND_IDENTIFIER) {
            return parse_fail(parser, STR("a field name"));
        }
        Ast_Node_Index field = parse_node_make(parser, AST_NODE_TYPE_FIELD);
        if (field == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[field].payload.field.name = field_name->payload.identifier.text;
        parse_token_advance(parser);
        parse_node_append_child(parser, frame->node, field);

        // The attributes are written before the type, which has to be the first child of the field,
        // so they are kept aside until it is.
        Ast_Node_Index attributes[PARSE_FIELD_ATTRIBUTE_COUNT_MAX];
        size_t attribute_count = 0;
        if (parse_token_current(parser)->kind == TOKEN_KIND_HASH) {
            parse_token_advance(parser);
            // The list has at least one attribute, and every attribute consumes tokens, which
            // bounds the loop.
            for (size_t j = 0; j < parser->token_count; j += 1) {
                if (attribute_count == PARSE_FIELD_ATTRIBUTE_COUNT_MAX) {
                    return parse_fail(parser, STR("fewer attributes"));
                }
                attributes[attribute_count] = parse_attribute_use(parser);
                if (attributes[attribute_count] == AST_NODE_INDEX_NONE) {
                    return AST_NODE_INDEX_NONE;
                }
                attribute_count += 1;
                if (parse_token_current(parser)->kind != TOKEN_KIND_PARENTHESIS_LEFT) {
                    break;
                }
            }
        }

        Str expected = attribute_count == 0 ? STR("':' or '#'") : STR("':' or '('");
        if (not parse_token_expect(parser, TOKEN_KIND_TYPE_SEPARATOR, expected)) {
            return AST_NODE_INDEX_NONE;
        }

        if (parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_STRUCT) {
            if (frame_count == AST_BLOCK_DEPTH_MAX + 1) {
                return parse_fail(parser, STR("fewer nested structs"));
            }
            parse_token_advance(parser);
            Ast_Node_Index nested = parse_node_make(parser, AST_NODE_TYPE_STRUCT_TYPE);
            if (nested == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parse_node_append_child(parser, field, nested);
            if (not parse_struct_type_union_tag(parser, field, frame)) {
                return AST_NODE_INDEX_NONE;
            }
            for (size_t j = 0; j < attribute_count; j += 1) {
                parse_node_append_child(parser, field, attributes[j]);
            }
            if (not parse_token_expect(parser, TOKEN_KIND_ARROW, STR("'->'")) ||
                not parse_line_end_expect(parser)) {
                return AST_NODE_INDEX_NONE;
            }
            frames[frame_count] = (Parse_Struct_Frame){
                .discriminant = STR_EMPTY,
                .member = STR_EMPTY,
                .node = nested,
                .item_count = 0,
                .level = level + 1,
                .kind = PARSE_STRUCT_FRAME_KIND_STRUCT,
            };
            frame_count += 1;
        } else {
            Ast_Node_Index type = parse_type(parser, STR("a type name or 'struct'"));
            if (type == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parse_node_append_child(parser, field, type);
            if (not parse_struct_type_union_tag(parser, field, frame)) {
                return AST_NODE_INDEX_NONE;
            }
            for (size_t j = 0; j < attribute_count; j += 1) {
                parse_node_append_child(parser, field, attributes[j]);
            }
            if (not parse_line_end_expect(parser)) {
                return AST_NODE_INDEX_NONE;
            }
        }
    }

    // The parts that are still open end here, and each one needs a field or a case.
    for (size_t open = frame_count; open > 0; open -= 1) {
        if (frames[open - 1].item_count == 0) {
            return parse_fail(parser, parse_struct_type_frame_expected(frames[open - 1].kind));
        }
    }

    return root;
}

/**
 * Returns what is missing in a part of a struct that has nothing in it, for the error.
 */
static Str parse_struct_type_frame_expected(Parse_Struct_Frame_Kind kind) {
    switch (kind) {
    case PARSE_STRUCT_FRAME_KIND_CASE:
    case PARSE_STRUCT_FRAME_KIND_STRUCT:
        return STR("a field");
    case PARSE_STRUCT_FRAME_KIND_UNION:
        return STR("a 'case'");
    }

    // Unreachable: every kind is handled above.
    assert(false);
    return STR("a field");
}

/**
 * Parses the rest of a line that opens a part of a union match, after the indentation: either
 * `union match kind ->` in the struct `parent` (the current token is `union`), or
 * `case .MEMBER ->` in the union match `parent` (the current token is `case`). Returns the part
 * that it opens, one level deeper than `parent`, or a frame whose `node` is
 * `AST_NODE_INDEX_NONE` after it recorded an error. The line is consumed up to the line end, and
 * the indentation of the next line is not.
 */
static Parse_Struct_Frame parse_struct_type_union_line(Parser *parser,
                                                       Parse_Struct_Frame const *parent) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parent->kind != PARSE_STRUCT_FRAME_KIND_CASE);

    Parse_Struct_Frame failed = {
        .discriminant = STR_EMPTY,
        .member = STR_EMPTY,
        .node = AST_NODE_INDEX_NONE,
        .item_count = 0,
        .level = 0,
        .kind = PARSE_STRUCT_FRAME_KIND_UNION,
    };
    Parse_Struct_Frame opened = {
        .discriminant = parent->discriminant,
        .member = STR_EMPTY,
        .node = parent->node,
        .item_count = 0,
        .level = parent->level + 1,
        .kind = PARSE_STRUCT_FRAME_KIND_UNION,
    };

    if (parent->kind == PARSE_STRUCT_FRAME_KIND_STRUCT) {
        assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_UNION);
        parse_token_advance(parser);
        if (not parse_token_expect(parser, TOKEN_KIND_KEYWORD_MATCH, STR("'match'"))) {
            return failed;
        }
        Token const *discriminant = parse_token_current(parser);
        if (discriminant->kind != TOKEN_KIND_IDENTIFIER) {
            (void)parse_fail(parser, STR("the name of the field to match"));
            return failed;
        }
        opened.discriminant = discriminant->payload.identifier.text;
        parse_token_advance(parser);
    } else {
        if (not parse_token_expect(parser, TOKEN_KIND_KEYWORD_CASE, STR("'case'")) ||
            not parse_token_expect(parser, TOKEN_KIND_DOT, STR("'.' and the member of the enum"))) {
            return failed;
        }
        Token const *member = parse_token_current(parser);
        if (member->kind != TOKEN_KIND_IDENTIFIER) {
            (void)parse_fail(parser, STR("the member of the enum"));
            return failed;
        }
        opened.member = member->payload.identifier.text;
        opened.kind = PARSE_STRUCT_FRAME_KIND_CASE;
        parse_token_advance(parser);
    }

    if (not parse_token_expect(parser, TOKEN_KIND_ARROW, STR("'->'")) ||
        not parse_line_end_expect(parser)) {
        return failed;
    }
    return opened;
}

/**
 * Appends the nodes that say that `field` is in a case of a union match, when `frame` is the part
 * for the fields of a case: an `AST_NODE_TYPE_UNION_MATCH` with the field that is matched, that
 * has the `AST_NODE_TYPE_UNION_CASE` with the member as its child. The type of the field must
 * be its child already, so that the node of the match comes after it. Does nothing for any other
 * frame. Returns false after it recorded an error.
 */
static bool parse_struct_type_union_tag(Parser *parser, Ast_Node_Index field,
                                        Parse_Struct_Frame const *frame) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->nodes[field].node_type == AST_NODE_TYPE_FIELD);

    if (frame->kind != PARSE_STRUCT_FRAME_KIND_CASE) {
        return true;
    }

    Ast_Node_Index match = parse_node_make(parser, AST_NODE_TYPE_UNION_MATCH);
    if (match == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[match].payload.union_match.discriminant = frame->discriminant;
    parse_node_append_child(parser, field, match);

    Ast_Node_Index union_case = parse_node_make(parser, AST_NODE_TYPE_UNION_CASE);
    if (union_case == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[union_case].payload.union_case.member = frame->member;
    parse_node_append_child(parser, match, union_case);

    return true;
}

/**
 * Parses a type: a name, such as `Int`, a pointer type, such as `^Int`, or an array type, which is
 * the type of the elements after brackets: `[3]Int` is an array of three, `[SIZE * 2]Int` is an
 * array whose length is a constant expression, which is a child after the type of the elements,
 * `[const]Int` is an array whose length is the number of elements in the literal that it starts,
 * `[dynamic]Int` is an array that grows, and `[]Int` is an array slice. The type of the elements is a name or a pointer type, and so is the type that a pointer
 * points to: `[]^Int` is an array slice of pointers, while a pointer to an array is not a type.
 * `expected` says what the caller wants, for the error that is recorded when the current token
 * starts no type.
 */
static Ast_Node_Index parse_type(Parser *parser, Str expected) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(expected.length > 0);

    Token const *start = parse_token_current(parser);
    if (start->kind != TOKEN_KIND_BRACKET_LEFT) {
        return parse_type_name(parser, expected, true);
    }

    Ast_Node_Index array_type = parse_node_make(parser, AST_NODE_TYPE_ARRAY_TYPE);
    if (array_type == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parse_token_advance(parser);

    Token const *length = parse_token_current(parser);
    Ast_Array_Length_Kind length_kind = AST_ARRAY_LENGTH_OMITTED;
    int64_t length_value = 0;
    Ast_Node_Index length_expression = AST_NODE_INDEX_NONE;
    // A literal alone is the length itself, and anything else between the brackets is an expression
    // that the analysis works out: a name, or arithmetic with names, such as `SIZE * 2`.
    bool is_literal_alone = length->kind == TOKEN_KIND_INTEGER_LITERAL &&
                            parser->token_index + 1 < parser->token_count &&
                            parser->tokens[parser->token_index + 1].kind ==
                                TOKEN_KIND_BRACKET_RIGHT;
    if (is_literal_alone) {
        length_kind = AST_ARRAY_LENGTH_FIXED;
        length_value = length->payload.integer_literal.value;
        parse_token_advance(parser);
    } else if (length->kind == TOKEN_KIND_KEYWORD_CONST) {
        length_kind = AST_ARRAY_LENGTH_INFERRED;
        parse_token_advance(parser);
    } else if (length->kind == TOKEN_KIND_KEYWORD_DYNAMIC) {
        length_kind = AST_ARRAY_LENGTH_DYNAMIC;
        parse_token_advance(parser);
    } else if (length->kind != TOKEN_KIND_BRACKET_RIGHT) {
        length_kind = AST_ARRAY_LENGTH_CONSTANT;
        length_expression = parse_expression(parser);
        if (length_expression == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
    }
    parser->nodes[array_type].payload.array_type.length = length_value;
    parser->nodes[array_type].payload.array_type.length_kind = length_kind;

    if (not parse_token_expect(parser, TOKEN_KIND_BRACKET_RIGHT, STR("']'"))) {
        return AST_NODE_INDEX_NONE;
    }

    Ast_Node_Index element = parse_type_name(parser, STR("the type of the elements"), true);
    if (element == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    // The type of the elements is the first child, whatever the length is.
    parse_node_append_child(parser, array_type, element);
    if (length_expression != AST_NODE_INDEX_NONE) {
        parse_node_append_child(parser, array_type, length_expression);
    }

    return array_type;
}

/**
 * Parses a type that is not an array: a name, such as `Int`, or the carets of a pointer type and
 * then a name, such as `^Int` or `^^Int`, or the carets and then a procedure type, such as
 * `^proc(Int) Int`. Each caret makes a node that has the rest of the type as its child, and the
 * nodes are made in the order of the source. `expected` is what the caller wants when the current
 * token starts no type; after a caret the name is what is missing. A procedure type is only
 * accepted with `is_procedure_allowed`, which the parameters of a procedure type do not have, so
 * the procedure types do not nest and the parser calls itself at most once for them. A procedure
 * type needs at least one caret, because what a variable holds is a pointer to a procedure and not
 * the procedure.
 */
static Ast_Node_Index parse_type_name(Parser *parser, Str expected, bool is_procedure_allowed) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(expected.length > 0);

    Ast_Node_Index outermost = AST_NODE_INDEX_NONE;
    Ast_Node_Index innermost = AST_NODE_INDEX_NONE;
    // Every caret consumes a token, so there are fewer carets than tokens, which bounds the loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        if (parse_token_current(parser)->kind != TOKEN_KIND_CARET) {
            break;
        }

        Ast_Node_Index pointer = parse_node_make(parser, AST_NODE_TYPE_POINTER_TYPE);
        if (pointer == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_token_advance(parser);
        if (outermost == AST_NODE_INDEX_NONE) {
            outermost = pointer;
        } else {
            parse_node_append_child(parser, innermost, pointer);
        }
        innermost = pointer;
    }

    Token const *name = parse_token_current(parser);
    Ast_Node_Index type_name = AST_NODE_INDEX_NONE;
    if (name->kind == TOKEN_KIND_KEYWORD_MAP) {
        type_name = parse_map_type(parser);
        if (type_name == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
    } else if (name->kind == TOKEN_KIND_KEYWORD_PROC && outermost != AST_NODE_INDEX_NONE &&
               is_procedure_allowed) {
        type_name = parse_procedure_type(parser);
        if (type_name == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
    } else {
        if (name->kind == TOKEN_KIND_KEYWORD_PROC) {
            // The word starts a procedure type, which is not accepted here: either the caret is
            // missing, or the type is a parameter of a procedure type.
            if (outermost == AST_NODE_INDEX_NONE) {
                return parse_fail(parser, STR("'^' before 'proc', because what a variable holds is "
                                              "a pointer to a procedure"));
            }
            return parse_fail(parser, STR("a type name, because the parameter of a procedure type "
                                          "is not a pointer to a procedure"));
        }
        // A type parameter, `$T`, declares a type, which is a name too.
        if (name->kind != TOKEN_KIND_IDENTIFIER && name->kind != TOKEN_KIND_TYPE_PARAMETER) {
            if (outermost != AST_NODE_INDEX_NONE) {
                return parse_fail(parser, STR("a type name after '^'"));
            }
            return parse_fail(parser, expected);
        }
        type_name = parse_node_make(parser, AST_NODE_TYPE_TYPE_NAME);
        if (type_name == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[type_name].payload.type_name.name = name->payload.identifier.text;
        parse_token_advance(parser);
        if (name->kind == TOKEN_KIND_IDENTIFIER &&
            parse_token_current(parser)->kind == TOKEN_KIND_PARENTHESIS_LEFT &&
            not parse_type_arguments(parser, type_name, name)) {
            return AST_NODE_INDEX_NONE;
        }
    }

    if (outermost == AST_NODE_INDEX_NONE) {
        return type_name;
    }
    parse_node_append_child(parser, innermost, type_name);
    return outermost;
}

/**
 * Returns the byte of the source that the token at `token_index` starts at, as a view of it, for a
 * token that has no text of its own, such as `[`. The tokens do not point at the source, but the
 * text of a `proc` before the token does. Returns an empty text when there is none.
 */
static Str parse_source_byte(Parser const *parser, size_t token_index) {
    assert(token_index < parser->token_count);

    for (size_t i = token_index; i > 0; i -= 1) {
        Token const *before = &parser->tokens[i - 1];
        if (before->kind == TOKEN_KIND_KEYWORD_PROC) {
            char const *source_bytes =
                before->payload.identifier.text.bytes - before->source_offset;
            return str_make(source_bytes + parser->tokens[token_index].source_offset, 1);
        }
    }
    return STR_EMPTY;
}

/**
 * Parses `map[K]V`, from the word `map`: appends the type of the keys, a name, and the type of the
 * values to `parent`, and sets `*end` to where the text of the type of the values ends in the
 * source. The values are not arrays or pointers to procedures, but they can be array slices and
 * maps, for which the parser calls itself, so how deep they are is bounded. Returns false after it
 * recorded an error.
 */
static bool parse_map_parts(Parser *parser, Ast_Node_Index parent, char const **end) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_MAP);

    if (parser->type_argument_depth >= AST_BLOCK_DEPTH_MAX) {
        (void)parse_fail(parser, STR("fewer types inside each other"));
        return false;
    }
    parse_token_advance(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_BRACKET_LEFT, STR("'[' after 'map'"))) {
        return false;
    }
    Token const *key = parse_token_current(parser);
    if (key->kind != TOKEN_KIND_IDENTIFIER && key->kind != TOKEN_KIND_TYPE_PARAMETER) {
        (void)parse_fail(parser, STR("the type of the keys"));
        return false;
    }
    Ast_Node_Index key_type = parse_node_make(parser, AST_NODE_TYPE_TYPE_NAME);
    if (key_type == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[key_type].payload.type_name.name = key->payload.identifier.text;
    parse_node_append_child(parser, parent, key_type);
    parse_token_advance(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_BRACKET_RIGHT, STR("']'"))) {
        return false;
    }

    Token const *value = parse_token_current(parser);
    if (value->kind == TOKEN_KIND_BRACKET_LEFT &&
        parser->tokens[parser->token_index + 1].kind != TOKEN_KIND_BRACKET_RIGHT) {
        (void)parse_fail(parser, STR("a type of values that is not an array, such as '[]Int'"));
        return false;
    }
    // The type of a pointer to a procedure is not one text, which the type of a map is made of.
    // Every caret and bracket is a token before the end, which bounds the loop.
    size_t first = parser->token_index;
    for (size_t i = first; i + 1 < parser->token_count; i += 1) {
        Token_Kind kind = parser->tokens[i].kind;
        if (kind == TOKEN_KIND_KEYWORD_PROC) {
            (void)parse_fail(parser, STR("a type of values that is not a pointer to a procedure"));
            return false;
        }
        if (kind != TOKEN_KIND_CARET && kind != TOKEN_KIND_BRACKET_LEFT &&
            kind != TOKEN_KIND_BRACKET_RIGHT) {
            break;
        }
    }
    parser->type_argument_depth += 1;
    Ast_Node_Index value_type = parse_type(parser, STR("the type of the values"));
    parser->type_argument_depth -= 1;
    if (value_type == AST_NODE_INDEX_NONE) {
        return false;
    }
    parse_node_append_child(parser, parent, value_type);

    // The last token of the type is a name, or the `)` of the type arguments of a name.
    Token const *last = &parser->tokens[parser->token_index - 1];
    Str key_text = key->payload.identifier.text;
    char const *source_bytes = key_text.bytes - key->source_offset;
    if (last->kind == TOKEN_KIND_PARENTHESIS_RIGHT) {
        *end = source_bytes + last->source_offset + 1;
    } else {
        *end = last->payload.identifier.text.bytes + last->payload.identifier.text.length;
    }
    return true;
}

/**
 * Parses `map[K]V` as the name of a type: its text is the type as it is in the source, which the
 * specialization makes the type of the map of the library, and its children are the types of the
 * keys and of the values. Returns the node, or `AST_NODE_INDEX_NONE` after it recorded an error.
 */
static Ast_Node_Index parse_map_type(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);

    Str keyword = parse_token_current(parser)->payload.identifier.text;
    Ast_Node_Index type_name = parse_node_make(parser, AST_NODE_TYPE_TYPE_NAME);
    if (type_name == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    char const *end = NULL;
    if (not parse_map_parts(parser, type_name, &end)) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[type_name].payload.type_name.name =
        str_make(keyword.bytes, (size_t)(end - keyword.bytes));
    return type_name;
}

/**
 * Parses a map literal, `map[Str]Int { "Alice" = 25, "Bob" = 30 }`, the value of the variable
 * `name` that `definition` defines. The entries are written like the fields of a struct literal,
 * with an expression as the key, and can be on lines of their own.
 *
 * The literal is not a node of its own. The value of the variable is a call named `map`, with the
 * types of the keys and the values and the number of entries, and each entry is a statement that is
 * a call named `=`, with the address of the variable, the key and the value. No procedure can have
 * these names, and the specialization gives the calls the procedures of the library. The statements
 * are put after the definition by `parse_procedure_body`. Returns false after it recorded an error.
 */
static bool parse_map_literal(Parser *parser, Ast_Node_Index definition, Str name) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_MAP);
    assert(parser->map_entry_first == AST_NODE_INDEX_NONE);

    Str keyword = parse_token_current(parser)->payload.identifier.text;
    char const *source_bytes = keyword.bytes - parse_token_current(parser)->source_offset;
    Ast_Node_Index call = parse_node_make(parser, AST_NODE_TYPE_CALL);
    if (call == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[call].payload.call.name = keyword;
    parse_node_append_child(parser, definition, call);
    char const *type_end = NULL;
    if (not parse_map_parts(parser, call, &type_end)) {
        return false;
    }
    Ast_Node_Index count = parse_node_make(parser, AST_NODE_TYPE_INTEGER_LITERAL);
    if (count == AST_NODE_INDEX_NONE) {
        return false;
    }
    parser->nodes[count].payload.integer_literal.value = 0;
    parse_node_append_child(parser, call, count);

    if (not parse_token_expect(parser, TOKEN_KIND_BRACE_LEFT, STR("'{'"))) {
        return false;
    }
    Ast_Node_Index previous = AST_NODE_INDEX_NONE;
    // Every entry consumes a token, so there are fewer entries than tokens.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind == TOKEN_KIND_BRACE_RIGHT) {
            break;
        }
        Ast_Node_Index statement = parse_node_make(parser, AST_NODE_TYPE_CALL_STATEMENT);
        Ast_Node_Index set = parse_node_make(parser, AST_NODE_TYPE_CALL);
        Ast_Node_Index identifier = parse_node_make(parser, AST_NODE_TYPE_IDENTIFIER);
        Ast_Node_Index address = parse_node_make(parser, AST_NODE_TYPE_ADDRESS_OF);
        if (statement == AST_NODE_INDEX_NONE || set == AST_NODE_INDEX_NONE ||
            identifier == AST_NODE_INDEX_NONE || address == AST_NODE_INDEX_NONE) {
            return false;
        }
        parser->nodes[identifier].payload.identifier.name = name;
        parse_node_append_child(parser, address, identifier);
        parse_node_append_child(parser, set, address);
        parse_node_append_child(parser, statement, set);

        Ast_Node_Index key = parse_expression(parser);
        if (key == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, set, key);
        // The name of the call is the `=` of the entry, which an error about it points at.
        Token const *equals = parse_token_current(parser);
        if (not parse_token_expect(parser, TOKEN_KIND_EQUALS,
                                   STR("'=' between a key and its value"))) {
            return false;
        }
        parser->nodes[set].payload.call.name = str_make(source_bytes + equals->source_offset, 1);
        Ast_Node_Index value = parse_expression(parser);
        if (value == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, set, value);

        if (previous == AST_NODE_INDEX_NONE) {
            parser->map_entry_first = statement;
        } else {
            parser->nodes[previous].next_sibling = statement;
        }
        previous = statement;
        parser->nodes[count].payload.integer_literal.value += 1;

        parse_skip_indentation(parser);
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }
    parse_skip_indentation(parser);
    return parse_token_expect(parser, TOKEN_KIND_BRACE_RIGHT, STR("',' or '}'"));
}

/**
 * Parses the type arguments of a polymorphic struct, the types between the parentheses after its
 * name, as in `Stack(Int)` or `Pair(Int, ^Str)`, and appends them to `type_name`, the
 * `AST_NODE_TYPE_TYPE_NAME` of the token `name`. Its text becomes the name and the arguments as
 * they are in the source, so that the type is one text to the stages that read types as text, and
 * the arguments are its children for the ones that read them as types. The current token is the
 * `(`. The arguments can be type arguments themselves, which the parser parses by calling itself,
 * so how deep they are is bounded. Returns false after it recorded an error.
 */
static bool parse_type_arguments(Parser *parser, Ast_Node_Index type_name, Token const *name) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_PARENTHESIS_LEFT);
    assert(parser->nodes[type_name].node_type == AST_NODE_TYPE_TYPE_NAME);

    if (parser->type_argument_depth >= AST_BLOCK_DEPTH_MAX) {
        (void)parse_fail(parser, STR("fewer type arguments inside each other"));
        return false;
    }
    parse_token_advance(parser);
    parser->type_argument_depth += 1;
    // Every argument consumes a token, so there are fewer arguments than tokens, which bounds the
    // loop.
    for (size_t i = 0; i < parser->token_count; i += 1) {
        Ast_Node_Index argument = parse_type(parser, STR("a type argument"));
        if (argument == AST_NODE_INDEX_NONE) {
            return false;
        }
        parse_node_append_child(parser, type_name, argument);
        if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
            break;
        }
        parse_token_advance(parser);
    }
    parser->type_argument_depth -= 1;

    Token const *close = parse_token_current(parser);
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("',' or ')'"))) {
        return false;
    }
    // The tokens do not point at the source, but a name does, and its offset says where the
    // source starts.
    Str name_text = name->payload.identifier.text;
    char const *source_bytes = name_text.bytes - name->source_offset;
    char const *end = source_bytes + close->source_offset + 1;
    assert(end > name_text.bytes);
    parser->nodes[type_name].payload.type_name.name =
        str_make(name_text.bytes, (size_t)(end - name_text.bytes));
    return true;
}

/**
 * Parses a procedure type, which is what a pointer to a procedure points to: `proc(Int, Int) Int`,
 * the types of the parameters between parentheses, which can be none, and the return type, which is
 * optional. The parameters have no names. The node has the types of the parameters as its
 * children, and the return type in its payload, like the node of a procedure. A parameter is a
 * name or a pointer type, and never a procedure type or an array. Returns the node, or
 * `AST_NODE_INDEX_NONE` after it recorded an error.
 */
static Ast_Node_Index parse_procedure_type(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_KEYWORD_PROC);

    Ast_Node_Index procedure_type = parse_node_make(parser, AST_NODE_TYPE_PROCEDURE_TYPE);
    if (procedure_type == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    // A keyword token has its text like a name does.
    Str keyword = parse_token_current(parser)->payload.identifier.text;
    parse_token_advance(parser);

    uint32_t attributes = 0;
    if (not parse_procedure_attributes(parser, &attributes, NULL) ||
        not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_LEFT, STR("'('"))) {
        return AST_NODE_INDEX_NONE;
    }
    bool is_contextless = (attributes & PARSE_PROCEDURE_ATTRIBUTE_CONTEXTLESS) != 0;
    // A pointer to a procedure is one to a procedure of the language, which has the context as its
    // hidden first parameter, so its type has it too. The one in the parameter of a foreign
    // procedure is what C calls, and C gives no context, so a procedure of the language does not
    // fit it.
    if (not parser->is_foreign_signature && not is_contextless) {
        Ast_Node_Index context = parse_context_pointer_type_make(parser);
        if (context == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parse_node_append_child(parser, procedure_type, context);
    }
    if (parse_token_current(parser)->kind != TOKEN_KIND_PARENTHESIS_RIGHT) {
        // Every parameter consumes at least a token, so there are fewer parameters than tokens,
        // which bounds the loop. A comma means that another parameter has to follow.
        for (size_t i = 0; i < parser->token_count; i += 1) {
            // A parameter can be an array slice, `[]Byte`, which has no length.
            Ast_Node_Index slice = AST_NODE_INDEX_NONE;
            if (parse_token_current(parser)->kind == TOKEN_KIND_BRACKET_LEFT) {
                slice = parse_node_make(parser, AST_NODE_TYPE_ARRAY_TYPE);
                parse_token_advance(parser);
                if (slice == AST_NODE_INDEX_NONE ||
                    not parse_token_expect(parser, TOKEN_KIND_BRACKET_RIGHT, STR("']'"))) {
                    return AST_NODE_INDEX_NONE;
                }
                parser->nodes[slice].payload.array_type.length = 0;
                parser->nodes[slice].payload.array_type.length_kind = AST_ARRAY_LENGTH_OMITTED;
            }
            Ast_Node_Index parameter =
                parse_type_name(parser, STR("the type of a parameter"), false);
            if (parameter != AST_NODE_INDEX_NONE && slice != AST_NODE_INDEX_NONE) {
                parse_node_append_child(parser, slice, parameter);
                parameter = slice;
            }
            if (parameter == AST_NODE_INDEX_NONE) {
                return AST_NODE_INDEX_NONE;
            }
            parse_node_append_child(parser, procedure_type, parameter);

            if (parse_token_current(parser)->kind != TOKEN_KIND_COMMA) {
                break;
            }
            parse_token_advance(parser);
        }
    }
    if (not parse_token_expect(parser, TOKEN_KIND_PARENTHESIS_RIGHT, STR("',' or ')'"))) {
        return AST_NODE_INDEX_NONE;
    }

    if (not parse_procedure_return_type(parser, procedure_type)) {
        return AST_NODE_INDEX_NONE;
    }
    // See `AST_NODE_TYPE_PROCEDURE_TYPE`: the keyword is what an error about the type points at.
    if (parser->nodes[procedure_type].payload.procedure.return_type.bytes == NULL) {
        parser->nodes[procedure_type].payload.procedure.return_type = keyword;
    }
    return procedure_type;
}

static Ast_Node_Index parse_bool_literal(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token_Kind keyword = parse_token_current(parser)->kind;
    if (keyword != TOKEN_KIND_KEYWORD_TRUE && keyword != TOKEN_KIND_KEYWORD_FALSE) {
        return parse_fail(parser, STR("'true' or 'false'"));
    }

    Ast_Node_Index node = parse_node_make(parser, AST_NODE_TYPE_BOOL_LITERAL);
    if (node == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[node].payload.bool_literal.value = keyword == TOKEN_KIND_KEYWORD_TRUE;
    parse_token_advance(parser);

    assert(parser->nodes[node].first_child == AST_NODE_INDEX_NONE);
    return node;
}

static Ast_Node_Index parse_string_literal(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token const *literal = parse_token_current(parser);
    if (literal->kind != TOKEN_KIND_STRING_LITERAL) {
        return parse_fail(parser, STR("a string literal"));
    }

    Ast_Node_Index node = parse_node_make(parser, AST_NODE_TYPE_STRING_LITERAL);
    if (node == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[node].payload.string_literal.text = literal->payload.string_literal.text;
    parse_token_advance(parser);

    assert(parser->nodes[node].first_child == AST_NODE_INDEX_NONE);
    return node;
}

static Ast_Node_Index parse_integer_literal(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token const *literal = parse_token_current(parser);
    if (literal->kind != TOKEN_KIND_INTEGER_LITERAL) {
        return parse_fail(parser, STR("an integer literal"));
    }

    Ast_Node_Index node = parse_node_make(parser, AST_NODE_TYPE_INTEGER_LITERAL);
    if (node == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[node].payload.integer_literal.value = literal->payload.integer_literal.value;
    parse_token_advance(parser);

    assert(parser->nodes[node].first_child == AST_NODE_INDEX_NONE);
    return node;
}

static Ast_Node_Index parse_float_literal(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token const *literal = parse_token_current(parser);
    if (literal->kind != TOKEN_KIND_FLOAT_LITERAL) {
        return parse_fail(parser, STR("a float literal"));
    }

    Ast_Node_Index node = parse_node_make(parser, AST_NODE_TYPE_FLOAT_LITERAL);
    if (node == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[node].payload.float_literal.value = literal->payload.float_literal.value;
    parse_token_advance(parser);

    assert(parser->nodes[node].first_child == AST_NODE_INDEX_NONE);
    return node;
}

static Ast_Node_Index parse_rune_literal(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token const *literal = parse_token_current(parser);
    if (literal->kind != TOKEN_KIND_RUNE_LITERAL) {
        return parse_fail(parser, STR("a rune literal"));
    }

    Ast_Node_Index node = parse_node_make(parser, AST_NODE_TYPE_RUNE_LITERAL);
    if (node == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[node].payload.rune_literal.value = literal->payload.rune_literal.value;
    parse_token_advance(parser);

    assert(parser->nodes[node].first_child == AST_NODE_INDEX_NONE);
    return node;
}

/**
 * Parses a signed number literal, such as `-5` or `-0.5`: a `-` directly followed by the digits of
 * an integer literal or of a float literal, with no space between them. It is a literal and not an
 * operator, so its node is an `AST_NODE_TYPE_INTEGER_LITERAL` or an `AST_NODE_TYPE_FLOAT_LITERAL`
 * with a negative value, and a target needs nothing more to handle it. This is called where an
 * operand is expected, so the `-` of `a - 5` and `a -5`, which is between two operands, is the
 * operator that subtracts. `- 5` with a space is an error.
 */
static Ast_Node_Index parse_negative_number_literal(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parse_token_current(parser)->kind == TOKEN_KIND_MINUS);
    // The `-` is not the last token, because the last one is `END`.
    assert(parser->token_index + 1 < parser->token_count);

    Token const *minus = parse_token_current(parser);
    Token const *literal = &parser->tokens[parser->token_index + 1];
    bool is_number = literal->kind == TOKEN_KIND_INTEGER_LITERAL ||
                     literal->kind == TOKEN_KIND_FLOAT_LITERAL;
    if (not is_number || literal->source_offset != minus->source_offset + 1) {
        return parse_fail(parser, STR("an integer literal, a float literal, a string literal, "
                                      "'true', 'false', 'nil', a name, a call, an array literal, "
                                      "a struct literal, 'cast', 'transmute', 'type_info_of', a member "
                                      "of an enum such as '.RED' or a signed number literal such as "
                                      "'-5' or '-0.5', which has no space after the '-'"));
    }

    Ast_Node_Index node = AST_NODE_INDEX_NONE;
    if (literal->kind == TOKEN_KIND_FLOAT_LITERAL) {
        node = parse_node_make(parser, AST_NODE_TYPE_FLOAT_LITERAL);
        if (node == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[node].payload.float_literal.value = -literal->payload.float_literal.value;
    } else {
        node = parse_node_make(parser, AST_NODE_TYPE_INTEGER_LITERAL);
        if (node == AST_NODE_INDEX_NONE) {
            return AST_NODE_INDEX_NONE;
        }
        parser->nodes[node].payload.integer_literal.value = -literal->payload.integer_literal.value;
    }
    parse_token_advance(parser);
    parse_token_advance(parser);

    assert(parser->nodes[node].first_child == AST_NODE_INDEX_NONE);
    return node;
}

static Ast_Node_Index parse_identifier(Parser *parser) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    Token const *identifier = parse_token_current(parser);
    // The keyword `context` is the use of the hidden parameter of that name, see
    // `parse_context_parameter_make`.
    if (identifier->kind != TOKEN_KIND_IDENTIFIER &&
        identifier->kind != TOKEN_KIND_KEYWORD_CONTEXT) {
        return parse_fail(parser, STR("a name"));
    }

    Ast_Node_Index node = parse_node_make(parser, AST_NODE_TYPE_IDENTIFIER);
    if (node == AST_NODE_INDEX_NONE) {
        return AST_NODE_INDEX_NONE;
    }
    parser->nodes[node].payload.identifier.name = identifier->payload.identifier.text;
    parse_token_advance(parser);

    assert(parser->nodes[node].first_child == AST_NODE_INDEX_NONE);
    return node;
}

static Token const *parse_token_current(Parser const *parser) {
    assert(parser->token_index < parser->token_count);
    assert(parser->tokens != NULL);

    return &parser->tokens[parser->token_index];
}

static void parse_token_advance(Parser *parser) {
    // The `END` token is never consumed, so there is always a current token.
    assert(parse_token_current(parser)->kind != TOKEN_KIND_END);

    parser->token_index += 1;

    assert(parser->token_index < parser->token_count);
}

/**
 * Consumes the current token if it has type `token_kind`. Otherwise records an error that says
 * `expected` and returns false.
 */
static bool parse_token_expect(Parser *parser, Token_Kind token_kind, Str expected) {
    assert(parser->status == PARSE_STATUS_OK);
    assert(expected.length > 0);

    if (parse_token_current(parser)->kind == token_kind) {
        parse_token_advance(parser);
        return true;
    }

    // The false return value reports the failure to the caller, so the node index that
    // `parse_fail` returns for convenience is not needed.
    (void)parse_fail(parser, expected);
    return false;
}

static Ast_Node_Index parse_node_make(Parser *parser, Ast_Node_Type node_type) {
    assert(parser->node_count <= parser->node_count_max);
    assert(parser->status == PARSE_STATUS_OK);

    if (parser->node_count == parser->node_count_max) {
        parser->status = PARSE_STATUS_NODE_LIMIT;
        parser->error_token_index = parser->token_index;
        return AST_NODE_INDEX_NONE;
    }

    // Node indexes are 32 bits, and a node needs a token, which is bounded by the same limit.
    assert(parser->node_count < AST_NODE_INDEX_NONE);
    // The last token is `END`, so there is always a current token, also for the nodes that are
    // made at the end of the source.
    assert(parser->token_index < parser->token_count);
    Ast_Node_Index index = (Ast_Node_Index)parser->node_count;
    parser->nodes[index] = (Ast_Node){
        .node_type = node_type,
        .first_child = AST_NODE_INDEX_NONE,
        .last_child = AST_NODE_INDEX_NONE,
        .next_sibling = AST_NODE_INDEX_NONE,
        .source_offset = parser->tokens[parser->token_index].source_offset,
    };
    parser->node_count += 1;

    return index;
}

static void parse_node_append_child(Parser *parser, Ast_Node_Index parent,
                                    Ast_Node_Index child) {
    assert(parent < parser->node_count);
    assert(child < parser->node_count);
    assert(parent != child);

    Ast_Node *parent_node = &parser->nodes[parent];
    if (parent_node->first_child == AST_NODE_INDEX_NONE) {
        parent_node->first_child = child;
    } else {
        parser->nodes[parent_node->last_child].next_sibling = child;
    }
    parent_node->last_child = child;

    assert(parent_node->last_child == child);
    assert(parser->nodes[child].next_sibling == AST_NODE_INDEX_NONE);
}

static Ast_Node_Index parse_fail(Parser *parser, Str expected) {
    // Only the first error is kept, and callers return right after it.
    assert(parser->status == PARSE_STATUS_OK);
    assert(parser->token_index < parser->token_count);

    parser->status = PARSE_STATUS_UNEXPECTED_TOKEN;
    parser->expected = expected;
    parser->error_token_index = parser->token_index;

    return AST_NODE_INDEX_NONE;
}
