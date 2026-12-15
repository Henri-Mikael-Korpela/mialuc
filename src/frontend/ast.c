#include <assert.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>

#include <mialu/ast.h>

enum {
    /**
     * The deepest tree that can be printed.
     * The printer keeps the path from the root in a fixed array instead of recursing.
     * The parser produces trees much shallower than this:
     * blocks nest up to `AST_BLOCK_DEPTH_MAX` deep, and each level is an if statement and a block.
     */
    AST_PRINT_DEPTH_MAX = 256,
    /**
     * Spaces printed per level of depth.
     */
    AST_PRINT_INDENT_SPACES = 2,
};

bool ast_node_type_is_assignment(Ast_Node_Type node_type) {
    switch (node_type) {
    case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
    case AST_NODE_TYPE_ASSIGNMENT:
    case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
    case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
    case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
        return true;
    case AST_NODE_TYPE_ADDITION:
    case AST_NODE_TYPE_ADDRESS_OF:
    case AST_NODE_TYPE_AND:
    case AST_NODE_TYPE_ARRAY_LITERAL:
    case AST_NODE_TYPE_ARRAY_TYPE:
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
    case AST_NODE_TYPE_CAST:
    case AST_NODE_TYPE_TRANSMUTE:
    case AST_NODE_TYPE_COMPARISON:
    case AST_NODE_TYPE_CONCATENATION:
    case AST_NODE_TYPE_CONSTANT_DEFINITION:
    case AST_NODE_TYPE_CONTINUE_STATEMENT:
    case AST_NODE_TYPE_DEFER_STATEMENT:
    case AST_NODE_TYPE_DEREFERENCE:
    case AST_NODE_TYPE_DIVISION:
    case AST_NODE_TYPE_MODULO:
    case AST_NODE_TYPE_REMAINDER:
    case AST_NODE_TYPE_ENUM_LITERAL:
    case AST_NODE_TYPE_ENUM_MEMBER:
    case AST_NODE_TYPE_ENUM_TYPE:
    case AST_NODE_TYPE_FIELD:
    case AST_NODE_TYPE_FIELD_ACCESS:
    case AST_NODE_TYPE_FIELD_INITIALIZER:
    case AST_NODE_TYPE_FLOAT_LITERAL:
    case AST_NODE_TYPE_RUNE_LITERAL:
    case AST_NODE_TYPE_FOR_STATEMENT:
    case AST_NODE_TYPE_FOREIGN_BODY:
    case AST_NODE_TYPE_FOREIGN_IMPORT:
    case AST_NODE_TYPE_LINK_NAME:
    case AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION:
    case AST_NODE_TYPE_IDENTIFIER:
    case AST_NODE_TYPE_IMPORT:
    case AST_NODE_TYPE_IF_STATEMENT:
    case AST_NODE_TYPE_INTEGER_LITERAL:
    case AST_NODE_TYPE_LABEL:
    case AST_NODE_TYPE_LABELED_STATEMENT:
    case AST_NODE_TYPE_LOOP_STATEMENT:
    case AST_NODE_TYPE_MATCH_CASE:
    case AST_NODE_TYPE_MATCH_STATEMENT:
    case AST_NODE_TYPE_MEMBER_ACCESS:
    case AST_NODE_TYPE_MODULE:
    case AST_NODE_TYPE_MULTIPLICATION:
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
    case AST_NODE_TYPE_SCOPE_STATEMENT:
    case AST_NODE_TYPE_SLICE:
    case AST_NODE_TYPE_STRING_LITERAL:
    case AST_NODE_TYPE_STRUCT_LITERAL:
    case AST_NODE_TYPE_STRUCT_TYPE:
    case AST_NODE_TYPE_SUBSCRIPT:
    case AST_NODE_TYPE_SUBTRACTION:
    case AST_NODE_TYPE_TYPE_INFO_OF:
    case AST_NODE_TYPE_TYPE_NAME:
    case AST_NODE_TYPE_TYPE_OF:
    case AST_NODE_TYPE_UNION_CASE:
    case AST_NODE_TYPE_UNION_MATCH:
    case AST_NODE_TYPE_VARIABLE_DEFINITION:
        return false;
    }

    // Unreachable: every node type is handled above.
    assert(false);
    return false;
}

bool ast_node_type_is_declaration(Ast_Node_Type node_type) {
    return node_type == AST_NODE_TYPE_ATTRIBUTE_TYPE || node_type == AST_NODE_TYPE_ENUM_TYPE ||
           node_type == AST_NODE_TYPE_STRUCT_TYPE;
}

bool ast_node_type_is_remainder(Ast_Node_Type node_type) {
    return node_type == AST_NODE_TYPE_MODULO || node_type == AST_NODE_TYPE_REMAINDER;
}

bool ast_node_type_is_shift(Ast_Node_Type node_type) {
    return node_type == AST_NODE_TYPE_SHIFT_LEFT || node_type == AST_NODE_TYPE_SHIFT_RIGHT;
}

bool ast_node_type_is_bitwise(Ast_Node_Type node_type) {
    return node_type == AST_NODE_TYPE_BITWISE_AND || node_type == AST_NODE_TYPE_BITWISE_AND_NOT ||
           node_type == AST_NODE_TYPE_BITWISE_OR || node_type == AST_NODE_TYPE_BITWISE_XOR;
}

Ast_Node_Index ast_procedure_end(Ast_Node const *nodes, size_t node_count,
                                 Ast_Node_Index procedure) {
    assert(procedure < node_count);
    assert(node_count < AST_NODE_INDEX_NONE);
    assert(nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    // The definition that the procedure is the value of is made before it, so the next one is the
    // first node that is not part of the procedure. An `import foreign` is not a definition but
    // ends the procedure before it just the same.
    size_t end = procedure + 1;
    while (end < node_count && nodes[end].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION &&
           nodes[end].node_type != AST_NODE_TYPE_FOREIGN_IMPORT &&
           nodes[end].node_type != AST_NODE_TYPE_MODULE &&
           nodes[end].node_type != AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION) {
        end += 1;
    }

    return (Ast_Node_Index)end;
}

Ast_Node_Index ast_match_subject(Ast_Node const *nodes, Ast_Node_Index match) {
    assert(nodes[match].node_type == AST_NODE_TYPE_MATCH_STATEMENT);

    Ast_Node_Index child = nodes[match].first_child;
    // The attributes come first, and there is at least the subject after them, so the loop ends
    // before the last child.
    while (nodes[child].node_type == AST_NODE_TYPE_ATTRIBUTE) {
        child = nodes[child].next_sibling;
        assert(child != AST_NODE_INDEX_NONE);
    }

    assert(nodes[child].node_type != AST_NODE_TYPE_MATCH_CASE);
    return child;
}

Ast_Node_Index ast_match_case_pattern(Ast_Node const *nodes, Ast_Node_Index match_case) {
    assert(nodes[match_case].node_type == AST_NODE_TYPE_MATCH_CASE);

    Ast_Node_Index first = nodes[match_case].first_child;
    if (first == AST_NODE_INDEX_NONE || nodes[first].node_type == AST_NODE_TYPE_BLOCK) {
        return AST_NODE_INDEX_NONE;
    }
    return first;
}

Ast_Node_Index ast_match_case_block(Ast_Node const *nodes, Ast_Node_Index match_case) {
    assert(nodes[match_case].node_type == AST_NODE_TYPE_MATCH_CASE);

    Ast_Node_Index last = nodes[match_case].last_child;
    if (last == AST_NODE_INDEX_NONE || nodes[last].node_type != AST_NODE_TYPE_BLOCK) {
        return AST_NODE_INDEX_NONE;
    }
    return last;
}

Str ast_procedure_return_type(Ast_Node const *procedure) {
    assert(procedure != NULL);
    assert(procedure->node_type == AST_NODE_TYPE_PROCEDURE ||
           procedure->node_type == AST_NODE_TYPE_PROCEDURE_TYPE);

    Str return_type = procedure->payload.procedure.return_type;
    // A procedure type that returns nothing keeps the keyword in the place of the return type.
    if (procedure->node_type == AST_NODE_TYPE_PROCEDURE_TYPE && return_type.bytes != NULL &&
        str_equals(return_type, STR("proc"))) {
        return STR_EMPTY;
    }
    return return_type;
}

Ast_Node_Index ast_variable_leader(Ast_Node const *nodes, Ast_Node_Index definition) {
    assert(nodes[definition].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION);
    assert(nodes[definition].result_index > 0);

    // The nodes of the call and of the names before it come after the leader and are not
    // definitions of several names, so the closest node that has a count is the leader.
    Ast_Node_Index leader = definition;
    while (leader > 0) {
        leader -= 1;
        if (nodes[leader].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
            nodes[leader].result_count > 0) {
            return leader;
        }
    }

    // Unreachable: the parser makes the leader before the others.
    assert(false);
    return AST_NODE_INDEX_NONE;
}

size_t ast_procedure_return_count(Ast_Node const *procedure) {
    Str return_type = ast_procedure_return_type(procedure);
    if (return_type.bytes == NULL || return_type.length == 0) {
        return 0;
    }
    if (return_type.bytes[0] != '(') {
        return 1;
    }

    // The types are separated by the commas that are directly between the outer parentheses. A
    // type can have commas of its own between the parentheses of its type arguments, as in
    // `Pair(Int, Str)`, which are deeper.
    size_t count = 1;
    size_t depth = 0;
    for (size_t i = 0; i < return_type.length; i += 1) {
        char byte = return_type.bytes[i];
        if (byte == '(') {
            depth += 1;
        } else if (byte == ')') {
            depth -= 1;
        } else if (byte == ',' && depth == 1) {
            count += 1;
        }
    }
    return count;
}

bool ast_type_text_is_sequence(Str name, Str *element, bool *is_dynamic) {
    assert(element != NULL);
    assert(is_dynamic != NULL);

    if (name.length < 3 || name.bytes[0] != '[') {
        return false;
    }
    size_t close = 1;
    while (close < name.length && name.bytes[close] != ']') {
        close += 1;
    }
    if (close + 1 >= name.length) {
        return false;
    }
    // The parser accepts nothing but `dynamic` between the brackets of a return type.
    *is_dynamic = close > 1;
    *element = str_make(name.bytes + close + 1, name.length - close - 1);
    while (element->length > 0 && (element->bytes[0] == ' ' || element->bytes[0] == '\t')) {
        *element = str_make(element->bytes + 1, element->length - 1);
    }
    return true;
}

bool ast_call_result_is_kept(Ast_Node const *nodes, size_t node_count, Ast_Node_Index call) {
    assert(call < node_count);

    for (Ast_Node_Index node = 0; node < node_count; node += 1) {
        Ast_Node_Type node_type = nodes[node].node_type;
        if ((node_type == AST_NODE_TYPE_VARIABLE_DEFINITION && nodes[node].last_child == call) ||
            (node_type == AST_NODE_TYPE_FIELD_INITIALIZER && nodes[node].first_child == call)) {
            return true;
        }
        if (node_type == AST_NODE_TYPE_RETURN_STATEMENT) {
            for (Ast_Node_Index value = nodes[node].first_child; value != AST_NODE_INDEX_NONE;
                 value = nodes[value].next_sibling) {
                if (value == call) {
                    return true;
                }
            }
        }
    }
    return false;
}

Str ast_procedure_return_type_at(Ast_Node const *procedure, size_t index) {
    assert(index < ast_procedure_return_count(procedure));

    Str return_type = ast_procedure_return_type(procedure);
    if (return_type.bytes[0] != '(') {
        return return_type;
    }

    // The text between the parentheses, from the start of the type at `index` up to the next comma
    // or the closing parenthesis, which is the last byte. The commas inside the type arguments of a
    // type are deeper than the outer parentheses, see `ast_procedure_return_count`.
    size_t start = 1;
    size_t position = 0;
    size_t depth = 1;
    for (size_t i = 1; i < return_type.length; i += 1) {
        char byte = return_type.bytes[i];
        if (byte == '(') {
            depth += 1;
            continue;
        }
        if (byte == ')' && i + 1 != return_type.length) {
            depth -= 1;
            continue;
        }
        if ((byte != ',' || depth != 1) && i + 1 != return_type.length) {
            continue;
        }
        if (position == index) {
            size_t end = i;
            while (start < end && (return_type.bytes[start] == ' ' ||
                                   return_type.bytes[start] == '\t')) {
                start += 1;
            }
            while (end > start && (return_type.bytes[end - 1] == ' ' ||
                                   return_type.bytes[end - 1] == '\t')) {
                end -= 1;
            }
            return str_make(return_type.bytes + start, end - start);
        }
        position += 1;
        start = i + 1;
    }

    // Unreachable: `index` is less than the count.
    assert(false);
    return STR_EMPTY;
}

bool ast_procedure_is_foreign(Ast_Node const *nodes, Ast_Node_Index procedure) {
    assert(nodes != NULL);
    assert(nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    Ast_Node_Index last = nodes[procedure].last_child;
    return last != AST_NODE_INDEX_NONE && nodes[last].node_type == AST_NODE_TYPE_FOREIGN_BODY;
}

bool ast_parameter_is_type(Ast_Node const *nodes, Ast_Node_Index parameter) {
    assert(nodes != NULL);
    assert(nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER);

    Ast_Node_Index type = nodes[parameter].first_child;
    return type != AST_NODE_INDEX_NONE && nodes[type].node_type == AST_NODE_TYPE_TYPE_NAME &&
           str_equals(nodes[type].payload.type_name.name, STR("type_id"));
}

bool ast_parameter_declares_type(Ast_Node const *nodes, Ast_Node_Index parameter) {
    assert(nodes != NULL);
    assert(nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER);

    if (ast_parameter_is_type(nodes, parameter)) {
        return true;
    }
    // The type is carets and brackets down to a name, each a node with the rest as its first child,
    // and a `$` is in the text of the name, also when it is in a type argument, as in `Pair($T)`.
    Ast_Node_Index type = nodes[parameter].first_child;
    for (size_t depth = 0; depth < AST_BLOCK_DEPTH_MAX && type != AST_NODE_INDEX_NONE;
         depth += 1) {
        Ast_Node const *node = &nodes[type];
        if (node->node_type == AST_NODE_TYPE_TYPE_NAME) {
            Str name = node->payload.type_name.name;
            for (size_t i = 0; i < name.length; i += 1) {
                if (name.bytes[i] == '$') {
                    return true;
                }
            }
            return false;
        }
        if (node->node_type != AST_NODE_TYPE_POINTER_TYPE &&
            node->node_type != AST_NODE_TYPE_ARRAY_TYPE) {
            return false;
        }
        type = node->first_child;
    }
    return false;
}

bool ast_definition_is_polymorphic(Ast_Node const *nodes, Ast_Node_Index definition) {
    assert(nodes != NULL);

    if (nodes[definition].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION) {
        return false;
    }
    Ast_Node_Index value = nodes[definition].first_child;
    if (nodes[value].node_type == AST_NODE_TYPE_STRUCT_TYPE) {
        // The type parameters of a struct are the children of its definition after it.
        Ast_Node_Index next = nodes[value].next_sibling;
        return next != AST_NODE_INDEX_NONE && nodes[next].node_type == AST_NODE_TYPE_PARAMETER;
    }
    if (nodes[value].node_type != AST_NODE_TYPE_PROCEDURE) {
        return false;
    }
    for (Ast_Node_Index child = nodes[value].first_child;
         child != AST_NODE_INDEX_NONE && nodes[child].node_type == AST_NODE_TYPE_PARAMETER;
         child = nodes[child].next_sibling) {
        if (ast_parameter_declares_type(nodes, child)) {
            return true;
        }
    }
    return false;
}

Ast_Foreign_Target ast_procedure_foreign_target(Ast_Node const *nodes, Ast_Node_Index procedure) {
    assert(nodes != NULL);
    assert(ast_procedure_is_foreign(nodes, procedure));

    return nodes[nodes[procedure].last_child].payload.foreign_body.target;
}

Str ast_procedure_foreign_library(Ast_Node const *nodes, Ast_Node_Index procedure) {
    assert(nodes != NULL);
    assert(ast_procedure_is_foreign(nodes, procedure));

    Ast_Node const *body = &nodes[nodes[procedure].last_child];
    if (body->payload.foreign_body.target != AST_FOREIGN_TARGET_SYSTEM) {
        return STR_EMPTY;
    }
    return str_make(body->payload.foreign_body.library_bytes,
                    body->payload.foreign_body.library_length);
}

Str ast_foreign_symbol(Str definition_name) {
    size_t start = definition_name.length;
    while (start > 0 && definition_name.bytes[start - 1] != '.') {
        start -= 1;
    }
    return str_make(definition_name.bytes + start, definition_name.length - start);
}

Str ast_procedure_symbol(Ast_Node const *nodes, Ast_Node_Index definition) {
    assert(nodes != NULL);
    assert(nodes[definition].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION);

    Ast_Node_Index procedure = nodes[definition].first_child;
    assert(ast_procedure_is_foreign(nodes, procedure));

    Ast_Node_Index link_name = nodes[nodes[procedure].last_child].first_child;
    if (link_name != AST_NODE_INDEX_NONE) {
        return nodes[link_name].payload.link_name.name;
    }
    return ast_foreign_symbol(nodes[definition].payload.constant_definition.name);
}

Str ast_import_path(Ast_Node const *import) {
    assert(import != NULL);
    assert(import->node_type == AST_NODE_TYPE_IMPORT);

    return str_make(import->payload.import_statement.path_bytes,
                    import->payload.import_statement.path_length);
}

Str ast_foreign_import_name(Ast_Node const *import) {
    assert(import != NULL);
    assert(import->node_type == AST_NODE_TYPE_FOREIGN_IMPORT);

    return str_make(import->payload.foreign_import.name_bytes,
                    import->payload.foreign_import.name_length);
}

// The name of the struct that the parser adds for `type_info_of`, which is told from a name of a
// source by where its bytes are.
static char const AST_REFLECTION_TYPE_NAME[] = "Enum_Member_Type_Info";

Str ast_reflection_type_name(void) {
    return str_make(AST_REFLECTION_TYPE_NAME, sizeof(AST_REFLECTION_TYPE_NAME) - 1);
}

bool ast_definition_is_reflection_type(Ast_Node const *definition) {
    assert(definition->node_type == AST_NODE_TYPE_CONSTANT_DEFINITION);

    return definition->payload.constant_definition.name.bytes == AST_REFLECTION_TYPE_NAME;
}

// The names that the parser gives the hidden context and its types, which are told from names of a
// source by where their bytes are, like the one of the types of `type_info_of`.
static char const AST_CONTEXT_NAME[] = "context";
static char const AST_CONTEXT_TYPE_NAME[] = "Context";
static char const AST_ARENA_ALLOCATOR_TYPE_NAME[] = "Arena_Allocator";
static char const AST_GENERAL_PURPOSE_ALLOCATOR_TYPE_NAME[] = "General_Purpose_Allocator";

static char const AST_ALLOCATOR_TYPE_NAME[] = "Allocator";

static char const AST_ALLOCATOR_FIELD_NAME[] = "allocator";

// Told from names of a source by where their bytes are, like the names above.
static char const AST_VECTOR_TYPE_NAMES[][5] = {"Vec2", "Vec3", "Vec4"};
static char const AST_VECTOR_FIELD_NAMES[][2] = {"x", "y", "z", "w"};

Str ast_vector_type_name(size_t dimension) {
    assert(dimension >= AST_VECTOR_DIMENSION_MIN && dimension <= AST_VECTOR_DIMENSION_MAX);

    return str_make(AST_VECTOR_TYPE_NAMES[dimension - AST_VECTOR_DIMENSION_MIN], 4);
}

size_t ast_vector_dimension(Str name) {
    for (size_t dimension = AST_VECTOR_DIMENSION_MIN; dimension <= AST_VECTOR_DIMENSION_MAX;
         dimension += 1) {
        if (str_equals(name, ast_vector_type_name(dimension))) {
            return dimension;
        }
    }
    return 0;
}

Str ast_vector_field_name(size_t index) {
    assert(index < AST_VECTOR_DIMENSION_MAX);

    return str_make(AST_VECTOR_FIELD_NAMES[index], 1);
}

Str ast_allocator_field_name(void) {
    return str_make(AST_ALLOCATOR_FIELD_NAME, sizeof(AST_ALLOCATOR_FIELD_NAME) - 1);
}

bool ast_literal_is_empty(Ast_Node const *nodes, Ast_Node_Index literal) {
    assert(nodes[literal].node_type == AST_NODE_TYPE_STRUCT_LITERAL);

    Ast_Node_Index first = nodes[literal].first_child;
    return first == AST_NODE_INDEX_NONE ||
           (nodes[first].next_sibling == AST_NODE_INDEX_NONE &&
            nodes[first].payload.field_initializer.name.bytes == AST_ALLOCATOR_FIELD_NAME);
}

Str ast_context_name(void) {
    return str_make(AST_CONTEXT_NAME, sizeof(AST_CONTEXT_NAME) - 1);
}

Str ast_context_type_name(void) {
    return str_make(AST_CONTEXT_TYPE_NAME, sizeof(AST_CONTEXT_TYPE_NAME) - 1);
}

Str ast_arena_allocator_type_name(void) {
    return str_make(AST_ARENA_ALLOCATOR_TYPE_NAME, sizeof(AST_ARENA_ALLOCATOR_TYPE_NAME) - 1);
}

Str ast_general_purpose_allocator_type_name(void) {
    return str_make(AST_GENERAL_PURPOSE_ALLOCATOR_TYPE_NAME,
                    sizeof(AST_GENERAL_PURPOSE_ALLOCATOR_TYPE_NAME) - 1);
}

Str ast_allocator_type_name(void) {
    return str_make(AST_ALLOCATOR_TYPE_NAME, sizeof(AST_ALLOCATOR_TYPE_NAME) - 1);
}

bool ast_definition_is_context_type(Ast_Node const *definition) {
    assert(definition->node_type == AST_NODE_TYPE_CONSTANT_DEFINITION);

    char const *bytes = definition->payload.constant_definition.name.bytes;
    return bytes == AST_CONTEXT_TYPE_NAME || bytes == AST_ARENA_ALLOCATOR_TYPE_NAME ||
           bytes == AST_GENERAL_PURPOSE_ALLOCATOR_TYPE_NAME ||
           bytes == AST_ALLOCATOR_TYPE_NAME || bytes == AST_VECTOR_TYPE_NAMES[0] ||
           bytes == AST_VECTOR_TYPE_NAMES[1] || bytes == AST_VECTOR_TYPE_NAMES[2];
}

bool ast_parameter_is_context(Ast_Node const *parameter) {
    assert(parameter->node_type == AST_NODE_TYPE_PARAMETER);

    return str_equals(parameter->payload.parameter.name, ast_context_name());
}

bool ast_signature_takes_context(Ast_Node const *nodes, Ast_Node_Index signature) {
    assert(nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE ||
           nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE_TYPE);

    Ast_Node_Index first = nodes[signature].first_child;
    if (first == AST_NODE_INDEX_NONE) {
        return false;
    }
    if (nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE) {
        return nodes[first].node_type == AST_NODE_TYPE_PARAMETER &&
               ast_parameter_is_context(&nodes[first]);
    }
    // The type of the hidden parameter is told from a `^Context` that the source writes by where
    // the bytes of its name are.
    if (nodes[first].node_type != AST_NODE_TYPE_POINTER_TYPE) {
        return false;
    }
    Ast_Node const *target = &nodes[nodes[first].first_child];
    return target->node_type == AST_NODE_TYPE_TYPE_NAME &&
           target->payload.type_name.name.bytes == AST_CONTEXT_TYPE_NAME;
}

bool ast_argument_is_context(Ast_Node const *argument) {
    return argument->node_type == AST_NODE_TYPE_IDENTIFIER &&
           argument->result_count == AST_CONTEXT_ARGUMENT_MARK;
}

void ast_call_context_take_out(Ast_Node *nodes, Ast_Node_Index call) {
    assert(nodes[call].node_type == AST_NODE_TYPE_CALL);

    // A tree is analyzed and built more than once, so what is first is only taken out when it is
    // the one that the parser made.
    Ast_Node_Index context = nodes[call].first_child;
    if (context == AST_NODE_INDEX_NONE || not ast_argument_is_context(&nodes[context])) {
        return;
    }

    nodes[call].first_child = nodes[context].next_sibling;
    if (nodes[call].first_child == AST_NODE_INDEX_NONE) {
        nodes[call].last_child = AST_NODE_INDEX_NONE;
    }
    nodes[context].next_sibling = AST_NODE_INDEX_NONE;
    nodes[context].node_type = AST_NODE_TYPE_LABEL;
    nodes[context].payload.label.name = STR_EMPTY;
}

bool ast_expression_is_name(Ast_Node const *nodes, Ast_Node_Index expression) {
    assert(nodes != NULL);

    // Each step goes to a child, so the chain ends.
    while (nodes[expression].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
        expression = nodes[expression].first_child;
    }
    return nodes[expression].node_type == AST_NODE_TYPE_IDENTIFIER;
}

bool ast_names_are_equal(Ast_Node const *nodes, Ast_Node_Index first, Ast_Node_Index second) {
    assert(nodes != NULL);

    // Each step goes to a child, so the chain ends.
    while (nodes[first].node_type == AST_NODE_TYPE_FIELD_ACCESS &&
           nodes[second].node_type == AST_NODE_TYPE_FIELD_ACCESS) {
        if (not str_equals(nodes[first].payload.field_access.name,
                           nodes[second].payload.field_access.name)) {
            return false;
        }
        first = nodes[first].first_child;
        second = nodes[second].first_child;
    }
    return nodes[first].node_type == AST_NODE_TYPE_IDENTIFIER &&
           nodes[second].node_type == AST_NODE_TYPE_IDENTIFIER &&
           str_equals(nodes[first].payload.identifier.name,
                      nodes[second].payload.identifier.name);
}

size_t ast_enum_member_count(Ast_Node const *nodes, Ast_Node_Index enum_node) {
    assert(nodes != NULL);
    assert(nodes[enum_node].node_type == AST_NODE_TYPE_ENUM_TYPE);

    size_t count = 0;
    for (Ast_Node_Index member = nodes[enum_node].first_child; member != AST_NODE_INDEX_NONE;
         member = nodes[member].next_sibling) {
        count += 1;
    }
    return count;
}

Str ast_definition_name(Ast_Node const *definition) {
    assert(definition != NULL);
    assert(definition->node_type == AST_NODE_TYPE_CONSTANT_DEFINITION ||
           definition->node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION);

    if (definition->node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION) {
        return definition->payload.global_variable_definition.name;
    }
    return definition->payload.constant_definition.name;
}

/**
 * Returns the word that names `target` in a program: `js`, `libc` or `system`.
 */
static char const *ast_foreign_target_name(Ast_Foreign_Target target) {
    switch (target) {
    case AST_FOREIGN_TARGET_JS:
        return "js";
    case AST_FOREIGN_TARGET_LIBC:
        return "libc";
    case AST_FOREIGN_TARGET_SYSTEM:
        return "system";
    }

    // Unreachable: every target is handled above.
    assert(false);
    return "";
}

/**
 * Returns the symbol of `operator`, as it is written in a program.
 */
static char const *ast_comparison_operator_name(Ast_Comparison_Operator operator) {
    switch (operator) {
    case AST_COMPARISON_OPERATOR_EQUAL:
        return "==";
    case AST_COMPARISON_OPERATOR_GREATER:
        return ">";
    case AST_COMPARISON_OPERATOR_GREATER_EQUAL:
        return ">=";
    case AST_COMPARISON_OPERATOR_LESS:
        return "<";
    case AST_COMPARISON_OPERATOR_LESS_EQUAL:
        return "<=";
    case AST_COMPARISON_OPERATOR_NOT_EQUAL:
        return "not=";
    }

    // Unreachable: every operator is handled above.
    assert(false);
    return "";
}

void ast_print(Array_Slice nodes, Ast_Node_Index root) {
    assert(nodes.elements != NULL);
    assert(root < nodes.length);

    Ast_Node const *node_elements = nodes.elements;

    // The nodes on the path from the root to the current node, excluding the current node. Its
    // size is the depth of the current node.
    Ast_Node_Index path[AST_PRINT_DEPTH_MAX] = {0};
    size_t path_count = 0;

    Ast_Node_Index current = root;
    // Every node is visited once, so `nodes.length` steps are enough.
    for (size_t step = 0; step < nodes.length; step += 1) {
        assert(current < nodes.length);
        Ast_Node node = node_elements[current];

        // The casts are needed because `%*s` and `%.*s` take an `int` width.
        printf("%*s", (int)(path_count * AST_PRINT_INDENT_SPACES), "");
        switch (node.node_type) {
        case AST_NODE_TYPE_ADDITION:
            printf("ADDITION\n");
            break;
        case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
            printf("ADDITION_ASSIGNMENT\n");
            break;
        case AST_NODE_TYPE_ADDRESS_OF:
            printf("ADDRESS_OF\n");
            break;
        case AST_NODE_TYPE_AND:
            printf("AND\n");
            break;
        case AST_NODE_TYPE_ARRAY_LITERAL:
            printf("ARRAY_LITERAL\n");
            break;
        case AST_NODE_TYPE_ARRAY_TYPE:
            switch (node.payload.array_type.length_kind) {
            case AST_ARRAY_LENGTH_CONSTANT:
                printf("ARRAY_TYPE constant %" PRId64 "\n", node.payload.array_type.length);
                break;
            case AST_ARRAY_LENGTH_DYNAMIC:
                printf("ARRAY_TYPE dynamic\n");
                break;
            case AST_ARRAY_LENGTH_FIXED:
                printf("ARRAY_TYPE %" PRId64 "\n", node.payload.array_type.length);
                break;
            case AST_ARRAY_LENGTH_INFERRED:
                printf("ARRAY_TYPE const\n");
                break;
            case AST_ARRAY_LENGTH_OMITTED:
                printf("ARRAY_TYPE slice\n");
                break;
            }
            break;
        case AST_NODE_TYPE_ASSIGNMENT:
            printf("ASSIGNMENT\n");
            break;
        case AST_NODE_TYPE_ATTRIBUTE:
            printf("ATTRIBUTE %.*s\n", (int)node.payload.attribute.name.length,
                   node.payload.attribute.name.bytes);
            break;
        case AST_NODE_TYPE_BITWISE_AND:
            printf("BITWISE_AND\n");
            break;
        case AST_NODE_TYPE_BITWISE_AND_NOT:
            printf("BITWISE_AND_NOT\n");
            break;
        case AST_NODE_TYPE_BITWISE_OR:
            printf("BITWISE_OR\n");
            break;
        case AST_NODE_TYPE_BITWISE_XOR:
            printf("BITWISE_XOR\n");
            break;
        case AST_NODE_TYPE_BLOCK:
            printf("BLOCK\n");
            break;
        case AST_NODE_TYPE_BOOL_LITERAL:
            printf("BOOL_LITERAL %s\n", node.payload.bool_literal.value ? "true" : "false");
            break;
        case AST_NODE_TYPE_BREAK_STATEMENT:
            printf("BREAK_STATEMENT\n");
            break;
        case AST_NODE_TYPE_CALL:
            printf("CALL %.*s\n", (int)node.payload.call.name.length, node.payload.call.name.bytes);
            break;
        case AST_NODE_TYPE_CALL_STATEMENT:
            printf("CALL_STATEMENT\n");
            break;
        case AST_NODE_TYPE_CAST:
            printf("CAST %.*s\n", (int)node.payload.cast.type_name.length,
                   node.payload.cast.type_name.bytes);
            break;
        case AST_NODE_TYPE_TRANSMUTE:
            printf("TRANSMUTE %.*s\n", (int)node.payload.cast.type_name.length,
                   node.payload.cast.type_name.bytes);
            break;
        case AST_NODE_TYPE_COMPARISON:
            printf("COMPARISON %s\n",
                   ast_comparison_operator_name(node.payload.comparison.operator));
            break;
        case AST_NODE_TYPE_CONCATENATION:
            printf("CONCATENATION\n");
            break;
        case AST_NODE_TYPE_CONSTANT_DEFINITION:
            printf("CONSTANT_DEFINITION %.*s\n", (int)node.payload.constant_definition.name.length,
                   node.payload.constant_definition.name.bytes);
            break;
        case AST_NODE_TYPE_CONTINUE_STATEMENT:
            printf("CONTINUE_STATEMENT\n");
            break;
        case AST_NODE_TYPE_DEFER_STATEMENT:
            printf("DEFER_STATEMENT\n");
            break;
        case AST_NODE_TYPE_DEREFERENCE:
            printf("DEREFERENCE\n");
            break;
        case AST_NODE_TYPE_DIVISION:
            printf("DIVISION\n");
            break;
        case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
            printf("DIVISION_ASSIGNMENT\n");
            break;
        case AST_NODE_TYPE_ENUM_LITERAL:
            printf("ENUM_LITERAL %.*s\n", (int)node.payload.enum_literal.name.length,
                   node.payload.enum_literal.name.bytes);
            break;
        case AST_NODE_TYPE_ATTRIBUTE_TYPE:
            printf("ATTRIBUTE_TYPE\n");
            break;
        case AST_NODE_TYPE_ATTRIBUTE_USE:
            printf("ATTRIBUTE_USE %.*s\n", (int)node.payload.attribute.name.length,
                   node.payload.attribute.name.bytes);
            break;
        case AST_NODE_TYPE_ENUM_MEMBER:
            printf("ENUM_MEMBER %.*s\n", (int)node.payload.enum_member.name.length,
                   node.payload.enum_member.name.bytes);
            break;
        case AST_NODE_TYPE_ENUM_TYPE:
            printf("ENUM_TYPE %.*s\n", (int)node.payload.enum_type.value_type.length,
                   node.payload.enum_type.value_type.bytes);
            break;
        case AST_NODE_TYPE_FIELD:
            printf("FIELD %.*s\n", (int)node.payload.field.name.length,
                   node.payload.field.name.bytes);
            break;
        case AST_NODE_TYPE_FIELD_ACCESS:
            printf("FIELD_ACCESS %.*s\n", (int)node.payload.field_access.name.length,
                   node.payload.field_access.name.bytes);
            break;
        case AST_NODE_TYPE_FIELD_INITIALIZER:
            printf("FIELD_INITIALIZER %.*s\n", (int)node.payload.field_initializer.name.length,
                   node.payload.field_initializer.name.bytes);
            break;
        case AST_NODE_TYPE_RUNE_LITERAL:
            printf("RUNE_LITERAL U+%04" PRIX32 "\n", node.payload.rune_literal.value);
            break;
        case AST_NODE_TYPE_FLOAT_LITERAL:
            // 17 significant digits tell every `double` apart from the others.
            printf("FLOAT_LITERAL %.17g\n", node.payload.float_literal.value);
            break;
        case AST_NODE_TYPE_FOR_STATEMENT:
            printf("FOR_STATEMENT %.*s\n", (int)node.payload.for_statement.name.length,
                   node.payload.for_statement.name.bytes);
            break;
        case AST_NODE_TYPE_FOREIGN_BODY:
            printf("FOREIGN_BODY %s\n", ast_foreign_target_name(node.payload.foreign_body.target));
            break;
        case AST_NODE_TYPE_LINK_NAME:
            printf("LINK_NAME \"%.*s\"\n", (int)node.payload.link_name.name.length,
                   node.payload.link_name.name.bytes);
            break;
        case AST_NODE_TYPE_FOREIGN_IMPORT:
            if (node.payload.foreign_import.target != AST_FOREIGN_TARGET_LIBC) {
                printf("FOREIGN_IMPORT %s \"%.*s\"\n",
                       ast_foreign_target_name(node.payload.foreign_import.target),
                       (int)node.payload.foreign_import.name_length,
                       node.payload.foreign_import.name_bytes);
            } else {
                printf("FOREIGN_IMPORT libc\n");
            }
            break;
        case AST_NODE_TYPE_IMPORT:
            printf("IMPORT \"%.*s\"\n", (int)node.payload.import_statement.path_length,
                   node.payload.import_statement.path_bytes);
            break;
        case AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION:
            printf("GLOBAL_VARIABLE_DEFINITION %.*s\n",
                   (int)node.payload.global_variable_definition.name.length,
                   node.payload.global_variable_definition.name.bytes);
            break;
        case AST_NODE_TYPE_IDENTIFIER:
            printf("IDENTIFIER %.*s\n", (int)node.payload.identifier.name.length,
                   node.payload.identifier.name.bytes);
            break;
        case AST_NODE_TYPE_IF_STATEMENT:
            printf("IF_STATEMENT\n");
            break;
        case AST_NODE_TYPE_INTEGER_LITERAL:
            printf("INTEGER_LITERAL %" PRId64 "\n", node.payload.integer_literal.value);
            break;
        case AST_NODE_TYPE_LABEL:
            printf("LABEL %.*s\n", (int)node.payload.label.name.length,
                   node.payload.label.name.bytes);
            break;
        case AST_NODE_TYPE_LABELED_STATEMENT:
            printf("LABELED_STATEMENT %.*s\n", (int)node.payload.label.name.length,
                   node.payload.label.name.bytes);
            break;
        case AST_NODE_TYPE_LOOP_STATEMENT:
            printf("LOOP_STATEMENT\n");
            break;
        case AST_NODE_TYPE_MATCH_CASE:
            // The default case has no pattern, which the line would not show otherwise.
            if (ast_match_case_pattern(node_elements, current) == AST_NODE_INDEX_NONE) {
                printf("MATCH_CASE default\n");
            } else {
                printf("MATCH_CASE\n");
            }
            break;
        case AST_NODE_TYPE_MATCH_STATEMENT:
            printf("MATCH_STATEMENT\n");
            break;
        case AST_NODE_TYPE_MEMBER_ACCESS:
            printf("MEMBER_ACCESS\n");
            break;
        case AST_NODE_TYPE_MODULE:
            printf("MODULE package %.*s\n", (int)node.payload.module.package_name.length,
                   node.payload.module.package_name.bytes);
            break;
        case AST_NODE_TYPE_MODULO:
            printf("MODULO\n");
            break;
        case AST_NODE_TYPE_MULTIPLICATION:
            printf("MULTIPLICATION\n");
            break;
        case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
            printf("MULTIPLICATION_ASSIGNMENT\n");
            break;
        case AST_NODE_TYPE_NAMED_ARGUMENT:
            printf("NAMED_ARGUMENT %.*s\n", (int)node.payload.named_argument.name.length,
                   node.payload.named_argument.name.bytes);
            break;
        case AST_NODE_TYPE_NIL_LITERAL:
            printf("NIL_LITERAL\n");
            break;
        case AST_NODE_TYPE_NOT:
            printf("NOT\n");
            break;
        case AST_NODE_TYPE_OR:
            printf("OR\n");
            break;
        case AST_NODE_TYPE_PARAMETER:
            printf("PARAMETER %.*s\n", (int)node.payload.parameter.name.length,
                   node.payload.parameter.name.bytes);
            break;
        case AST_NODE_TYPE_POINTER_TYPE:
            printf("POINTER_TYPE\n");
            break;
        case AST_NODE_TYPE_PROCEDURE:
            if (node.payload.procedure.return_type.bytes == NULL) {
                printf("PROCEDURE\n");
            } else {
                printf("PROCEDURE returns %.*s\n", (int)node.payload.procedure.return_type.length,
                       node.payload.procedure.return_type.bytes);
            }
            break;
        case AST_NODE_TYPE_PROCEDURE_GROUP:
            printf("PROCEDURE_GROUP\n");
            break;
        case AST_NODE_TYPE_PROCEDURE_TYPE:
            if (ast_procedure_return_type(&node).bytes == NULL) {
                printf("PROCEDURE_TYPE\n");
            } else {
                printf("PROCEDURE_TYPE returns %.*s\n",
                       (int)ast_procedure_return_type(&node).length,
                       ast_procedure_return_type(&node).bytes);
            }
            break;
        case AST_NODE_TYPE_RANGE:
            printf("RANGE %s\n", node.payload.range.is_inclusive ? "inclusive" : "exclusive");
            break;
        case AST_NODE_TYPE_REMAINDER:
            printf("REMAINDER\n");
            break;
        case AST_NODE_TYPE_RETURN_STATEMENT:
            printf("RETURN_STATEMENT\n");
            break;
        case AST_NODE_TYPE_SCOPE_STATEMENT:
            printf("SCOPE_STATEMENT\n");
            break;
        case AST_NODE_TYPE_SHIFT_LEFT:
            printf("SHIFT_LEFT\n");
            break;
        case AST_NODE_TYPE_SHIFT_RIGHT:
            printf("SHIFT_RIGHT\n");
            break;
        case AST_NODE_TYPE_SLICE:
            printf("SLICE%s%s\n", node.payload.slice.is_first_omitted ? " first omitted" : "",
                   node.payload.slice.is_end_omitted ? " end omitted" : "");
            break;
        case AST_NODE_TYPE_STRING_LITERAL:
            printf("STRING_LITERAL \"%.*s\"\n", (int)node.payload.string_literal.text.length,
                   node.payload.string_literal.text.bytes);
            break;
        case AST_NODE_TYPE_STRUCT_LITERAL:
            if (node.payload.struct_literal.name.bytes == NULL) {
                printf("STRUCT_LITERAL\n");
            } else {
                printf("STRUCT_LITERAL %.*s\n", (int)node.payload.struct_literal.name.length,
                       node.payload.struct_literal.name.bytes);
            }
            break;
        case AST_NODE_TYPE_STRUCT_TYPE:
            printf("STRUCT_TYPE\n");
            break;
        case AST_NODE_TYPE_SUBSCRIPT:
            printf("SUBSCRIPT\n");
            break;
        case AST_NODE_TYPE_SUBTRACTION:
            printf("SUBTRACTION\n");
            break;
        case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
            printf("SUBTRACTION_ASSIGNMENT\n");
            break;
        case AST_NODE_TYPE_TYPE_INFO_OF:
            printf("TYPE_INFO_OF\n");
            break;
        case AST_NODE_TYPE_TYPE_OF:
            printf("TYPE_OF\n");
            break;
        case AST_NODE_TYPE_TYPE_NAME:
            printf("TYPE_NAME %.*s\n", (int)node.payload.type_name.name.length,
                   node.payload.type_name.name.bytes);
            break;
        case AST_NODE_TYPE_UNION_CASE:
            printf("UNION_CASE %.*s\n", (int)node.payload.union_case.member.length,
                   node.payload.union_case.member.bytes);
            break;
        case AST_NODE_TYPE_UNION_MATCH:
            printf("UNION_MATCH %.*s\n", (int)node.payload.union_match.discriminant.length,
                   node.payload.union_match.discriminant.bytes);
            break;
        case AST_NODE_TYPE_VARIABLE_DEFINITION:
            printf("VARIABLE_DEFINITION %.*s", (int)node.payload.variable_definition.name.length,
                   node.payload.variable_definition.name.bytes);
            if (node.result_count > 0) {
                printf(" (the first of %u values)", (unsigned)node.result_count);
            } else if (node.result_index > 0) {
                printf(" (value %u)", (unsigned)node.result_index);
            }
            printf("\n");
            break;
        }

        // Depth first: go down to the first child if there is one.
        if (node.first_child != AST_NODE_INDEX_NONE) {
            assert(path_count < AST_PRINT_DEPTH_MAX);
            path[path_count] = current;
            path_count += 1;
            current = node.first_child;
            continue;
        }

        // Otherwise go to the next sibling, climbing up while there is none. The step budget above
        // bounds this loop too, because every climb pops a node that was pushed by a step.
        while (node_elements[current].next_sibling == AST_NODE_INDEX_NONE && path_count > 0) {
            path_count -= 1;
            current = path[path_count];
        }
        if (node_elements[current].next_sibling == AST_NODE_INDEX_NONE) {
            break;
        }
        current = node_elements[current].next_sibling;
    }
}

bool ast_cast_type_is_byte_array(Str type_name) {
    static char const EXPECTED[] = "[4]Byte";
    size_t matched = 0;
    for (size_t i = 0; i < type_name.length; i += 1) {
        char character = type_name.bytes[i];
        if (character == ' ' || character == '\t') {
            continue;
        }
        if (matched == sizeof(EXPECTED) - 1 || character != EXPECTED[matched]) {
            return false;
        }
        matched += 1;
    }
    return matched == sizeof(EXPECTED) - 1;
}
