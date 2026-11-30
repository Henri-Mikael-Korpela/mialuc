/**
 * What a target works out about each node of the syntax tree once, so that it does not search the
 * tree for it each time: the parent of a node, which the tree has no links to, the first signature
 * that a signature is the same as, and a number whose meaning is the target's, such as the place of
 * a string or the index of a function. It is in memory that the caller gives, so that it needs no
 * allocation.
 */
#ifndef MIALU_H_NODE_TABLE
#define MIALU_H_NODE_TABLE

#include <stddef.h>
#include <stdint.h>

#include <mialu/array_slice.h>
#include <mialu/ast.h>

/**
 * What is known about one node. `canonical` is set for a signature that
 * `node_table_signature_add` was given, and `bucket` and `next` link the signatures whose
 * parameters are alike, see `node_table_signature_first`.
 */
typedef struct {
    Ast_Node_Index parent;
    Ast_Node_Index canonical;
    // The first signature of the bucket at the place of this entry in the table, which is not about
    // the node of the entry.
    Ast_Node_Index bucket;
    Ast_Node_Index next;
    uint32_t number;
} Node_Entry;

/**
 * A table of the nodes of one tree, which `node_table_make` makes. The signatures below
 * `signature_cursor` have been added, and `signature_type_count` of them are procedure types that
 * are their own canonical one.
 */
typedef struct {
    Node_Entry *entries;
    size_t node_count;
    Ast_Node_Index signature_cursor;
    uint32_t signature_type_count;
} Node_Table;

/**
 * Makes the table of the tree whose nodes are `nodes`, in `entry_buffer`, which holds at least one
 * `Node_Entry` for each node: the parents are filled in, the numbers are zero, and there are no
 * signatures.
 */
Node_Table node_table_make(Array_Slice entry_buffer, Array_Slice nodes);

/**
 * Returns the first of the signatures that were added whose parameters are alike those of
 * `signature`, an `AST_NODE_TYPE_PROCEDURE` or an `AST_NODE_TYPE_PROCEDURE_TYPE`, or
 * `AST_NODE_INDEX_NONE`. The others follow through `Node_Entry.next`. Signatures that have the
 * same types are alike: as many parameters, written with the same carets, brackets and names. Two
 * that are alike need not be the same, which the target compares.
 */
Ast_Node_Index node_table_signature_first(Node_Table const *table, Ast_Node const *nodes,
                                          Ast_Node_Index signature);

/**
 * Adds `signature`, which `canonical` is the first signature of the tree that is the same as. A
 * signature that is its own canonical one is found by `node_table_signature_first` afterwards, and
 * when it is a procedure type, its number is its place among such procedure types, from 0 in the
 * order that they are added in.
 */
void node_table_signature_add(Node_Table *table, Ast_Node const *nodes, Ast_Node_Index signature,
                              Ast_Node_Index canonical);

#endif // MIALU_H_NODE_TABLE
