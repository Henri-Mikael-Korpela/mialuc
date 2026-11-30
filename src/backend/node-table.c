#include <assert.h>
#include <iso646.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <mialu/node-table.h>

// The start and the factor of the 64-bit FNV-1a hash.
static uint64_t const NODE_TABLE_HASH_START = 14695981039346656037u;
static uint64_t const NODE_TABLE_HASH_FACTOR = 1099511628211u;

static size_t node_table_signature_place(Node_Table const *table, Ast_Node const *nodes,
                                         Ast_Node_Index signature);

Node_Table node_table_make(Array_Slice entry_buffer, Array_Slice nodes) {
    assert(entry_buffer.elements != NULL);
    assert(entry_buffer.length >= nodes.length);

    Node_Table table = {
        .entries = entry_buffer.elements,
        .node_count = nodes.length,
        .signature_cursor = 0,
        .signature_type_count = 0,
    };
    for (size_t i = 0; i < nodes.length; i += 1) {
        table.entries[i] = (Node_Entry){
            .parent = AST_NODE_INDEX_NONE,
            .canonical = AST_NODE_INDEX_NONE,
            .bucket = AST_NODE_INDEX_NONE,
            .next = AST_NODE_INDEX_NONE,
            .number = 0,
        };
    }
    Ast_Node const *node_elements = nodes.elements;
    for (size_t i = 0; i < nodes.length; i += 1) {
        Ast_Node_Index child = node_elements[i].first_child;
        // Every child is a distinct node, so there cannot be more than there are nodes.
        for (size_t j = 0; j < nodes.length && child != AST_NODE_INDEX_NONE; j += 1) {
            table.entries[child].parent = (Ast_Node_Index)i;
            child = node_elements[child].next_sibling;
        }
    }
    return table;
}

Ast_Node_Index node_table_signature_first(Node_Table const *table, Ast_Node const *nodes,
                                          Ast_Node_Index signature) {
    assert(table != NULL);
    assert(signature < table->node_count);

    return table->entries[node_table_signature_place(table, nodes, signature)].bucket;
}

void node_table_signature_add(Node_Table *table, Ast_Node const *nodes, Ast_Node_Index signature,
                              Ast_Node_Index canonical) {
    assert(table != NULL);
    assert(signature < table->node_count);

    table->entries[signature].canonical = canonical;
    if (canonical != signature) {
        return;
    }
    size_t place = node_table_signature_place(table, nodes, signature);
    table->entries[signature].next = table->entries[place].bucket;
    table->entries[place].bucket = signature;
    if (nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE_TYPE) {
        table->entries[signature].number = table->signature_type_count;
        table->signature_type_count += 1;
    }
}

/**
 * Returns the place of the bucket of `signature`: a hash of its parameters, as many as there are,
 * and for each the kinds of the nodes of its type and the name at the end. The lengths of arrays
 * are left out, so that no two types that a target takes to be the same are apart.
 */
static size_t node_table_signature_place(Node_Table const *table, Ast_Node const *nodes,
                                         Ast_Node_Index signature) {
    bool is_procedure = nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE;
    assert(is_procedure || nodes[signature].node_type == AST_NODE_TYPE_PROCEDURE_TYPE);

    uint64_t hash = NODE_TABLE_HASH_START;
    Ast_Node_Index child = nodes[signature].first_child;
    // Every parameter is a distinct node, so there cannot be more than there are nodes.
    for (size_t i = 0; i < table->node_count && child != AST_NODE_INDEX_NONE; i += 1) {
        // The parameters of a procedure are its first children, each with its type as its child,
        // and the children of a procedure type are the types.
        Ast_Node_Index type = child;
        if (is_procedure) {
            if (nodes[child].node_type != AST_NODE_TYPE_PARAMETER) {
                break;
            }
            type = nodes[child].first_child;
        }
        // Each step goes down one level, so there are fewer steps than nodes.
        for (size_t j = 0; j < table->node_count && type != AST_NODE_INDEX_NONE; j += 1) {
            hash = (hash ^ (uint64_t)nodes[type].node_type) * NODE_TABLE_HASH_FACTOR;
            if (nodes[type].node_type == AST_NODE_TYPE_TYPE_NAME) {
                Str name = nodes[type].payload.type_name.name;
                for (size_t k = 0; k < name.length; k += 1) {
                    hash = (hash ^ (uint8_t)name.bytes[k]) * NODE_TABLE_HASH_FACTOR;
                }
                break;
            }
            if (nodes[type].node_type != AST_NODE_TYPE_ARRAY_TYPE &&
                nodes[type].node_type != AST_NODE_TYPE_POINTER_TYPE) {
                break;
            }
            type = nodes[type].first_child;
        }
        child = nodes[child].next_sibling;
    }
    return (size_t)(hash % table->node_count);
}
