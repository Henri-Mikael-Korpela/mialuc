#include <assert.h>
#include <iso646.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <mialu/constant.h>
#include <mialu/specialize.h>

enum {
    /**
     * The most rounds, see `specialize`.
     * A program needs as many as its polymorphic procedures call each other deep, plus one, so this
     * is far more than one needs, and a procedure that calls itself with a larger type each time,
     * which would need rounds without end, stops at it.
     * Such a type grows by three tokens in a round, so it stays within `SPECIALIZE_TYPE_TOKEN_MAX`.
     */
    SPECIALIZE_ROUND_MAX = 32,
    /**
     * The most type parameters of one procedure or struct, see
     * `AST_STRUCT_TYPE_PARAMETER_COUNT_MAX`.
     */
    SPECIALIZE_TYPE_PARAMETER_MAX = AST_STRUCT_TYPE_PARAMETER_COUNT_MAX,
    /**
     * The longest text of a type that is worked out, which is far longer than a type is written.
     */
    SPECIALIZE_TYPE_TEXT_SIZE_BYTES = 512,
    /**
     * The most tokens of the text of a type, see `Specialize_Type_Tokens`.
     */
    SPECIALIZE_TYPE_TOKEN_MAX = 128,
    /**
     * How deep the type of an expression is followed through the names and the expressions that it
     * is made of, which is the depth that a constant expression is allowed to have.
     */
    SPECIALIZE_TYPE_DEPTH_MAX = 64,
    /**
     * The most reflection constructs that one round takes the place of, see `Specialize_Plan`.
     * The ones after them wait for the next round, so this bounds the memory of a round and not
     * the program.
     */
    SPECIALIZE_PLAN_MAX = 256,
    /**
     * The most nodes of the expression of a `type_of` that are waiting to be visited when its end
     * is looked for, see `specialize_subtree_end`.
     */
    SPECIALIZE_SUBTREE_STACK_MAX = 256,
    /** The most procedures of a procedure group, and the most arguments of a call of one. */
    SPECIALIZE_GROUP_MEMBER_MAX = 64,
    SPECIALIZE_GROUP_ARGUMENT_MAX = 32,
};

/**
 * The length of `Specializer.rewrites` of a node that a reflection construct accounts for and that
 * nothing takes the place of, such as the `type_of` of a match that waits for its type. The text
 * itself is NULL, so it is no text to copy. Any other length of a NULL text is one more than the
 * index of the plan of the node.
 */
static size_t const SPECIALIZE_REWRITE_CONSUMED = SIZE_MAX;

/** What a value is when a vector is to be multiplied by it, see `specialize_scalar`. */
typedef enum {
    SPECIALIZE_SCALAR_NONE,
    SPECIALIZE_SCALAR_NUMBER,
    SPECIALIZE_SCALAR_U64
} Specialize_Scalar;

// The bit of a mark that says that a node was replaced by the nodes of a type, see
// `specialize_copy_range`. The generations of the marks are below it.
static uint32_t const SPECIALIZE_MARK_REPLACED = 0x80000000u;

/**
 * A token of the text of a type: a word, which is a name, a name of a package with a dot, a name
 * with `$` before it or a number, and `kind` is `w` for it, or one of the characters `^`, `[`, `]`,
 * `(`, `)` and `,`, which is its kind. The text is a view of the text of the type.
 */
typedef struct {
    Str text;
    char kind;
} Specialize_Type_Token;

/**
 * The tokens of the text of a type, which is not valid when it has a character that no type has,
 * or more tokens than there is room for.
 */
typedef struct {
    Specialize_Type_Token tokens[SPECIALIZE_TYPE_TOKEN_MAX];
    size_t count;
    bool is_valid;
    // Whether the text writes a map as `map[K]V`, whose tokens are then those of `mu.Map(K, V)`,
    // some of which are not views of the text.
    bool has_map;
} Specialize_Type_Tokens;

/**
 * Text that is made in place, which is not valid once it does not fit.
 */
typedef struct {
    char bytes[SPECIALIZE_TYPE_TEXT_SIZE_BYTES];
    size_t length;
    bool is_overflowed;
} Specialize_Type_Text;

/**
 * The type parameters of a polymorphic definition and what a copy of it makes of them: the names,
 * without `$`, and the types that the copy gives them, which are views of the texts of the
 * specialization, and the name of the copy.
 */
typedef struct {
    Str names[SPECIALIZE_TYPE_PARAMETER_MAX];
    Str arguments[SPECIALIZE_TYPE_PARAMETER_MAX];
    Str name;
    size_t count;
} Specialize_Substitution;

// What came of deducing the types of a call. Alphabetical, because nothing depends on the order.
typedef enum {
    SPECIALIZE_DEDUCTION_DONE,
    SPECIALIZE_DEDUCTION_FAILED,
    /**
     * The type of an argument is not known yet, because it is the result of a call that is not
     * specialized yet, so the call is looked at again in the next round.
     */
    SPECIALIZE_DEDUCTION_PENDING,
} Specialize_Deduction;

/**
 * How well a procedure of a group takes the arguments of a call: `ranks` has one for each argument,
 * the lower the better, see `specialize_group_argument_rank`.
 */
typedef struct {
    Ast_Node_Index definition;
    uint8_t ranks[SPECIALIZE_GROUP_ARGUMENT_MAX];
} Specialize_Candidate;

// What an argument of a call of a procedure group is for a parameter. The order says what is
// better, which the ranks are compared by.
typedef enum {
    /** Of the type of the parameter, or a constant whose own type it is. */
    SPECIALIZE_RANK_EXACT,
    /** Becomes the type: an untyped constant, or an array that is given as a slice. */
    SPECIALIZE_RANK_CONVERTED,
    /** Taken by a parameter whose type is made of a type parameter, such as `[]$T`. */
    SPECIALIZE_RANK_POLYMORPHIC,
    /** Taken by a parameter whose type is a type parameter alone, `$T`, which takes any type. */
    SPECIALIZE_RANK_ANY,
    SPECIALIZE_RANK_NONE,
    /** The type of the argument is not known yet. */
    SPECIALIZE_RANK_PENDING,
} Specialize_Rank;

// What takes the place of a reflection construct. Alphabetical, because nothing depends on the
// order.
typedef enum {
    /**
     * A call with named arguments, or with fewer arguments than the procedure `target` has
     * parameters, becomes a call of the name `text`, or of its own name when that is empty, with
     * the arguments in the order of the parameters, and for the parameters that no argument is
     * for, the default values.
     */
    SPECIALIZE_PLAN_CALL,
    /**
     * `length_of(type_info_of(S).member_ids)` becomes the number `count`.
     */
    SPECIALIZE_PLAN_LENGTH,
    /**
     * A loop over member IDs becomes a copy of its block for each field of the struct type
     * `target`.
     */
    SPECIALIZE_PLAN_LOOP,
    /**
     * A match of a type becomes the block `target`, or nothing when it is `AST_NODE_INDEX_NONE`.
     */
    SPECIALIZE_PLAN_MATCH,
    /**
     * `type_info_of(S).name` becomes the string `text`.
     */
    SPECIALIZE_PLAN_NAME,
    /**
     * `type_of(x)` becomes the type `text`.
     */
    SPECIALIZE_PLAN_TYPE,
} Specialize_Plan_Kind;

/**
 * A reflection construct of the tree of the round whose copy is something else, see
 * `Specialize_Plan_Kind`. The node of the construct has the plan in `Specializer.rewrites`.
 */
typedef struct {
    Str text;
    size_t count;
    Ast_Node_Index target;
    Specialize_Plan_Kind kind;
} Specialize_Plan;

/**
 * The field that a member ID stands for while the block of its loop is copied: the iterator is
 * declared by `loop`, and `name` is the name of the field and `type` the text of its type, which is
 * empty for a type that has no name, such as the type of a field that is a struct of its own.
 */
typedef struct {
    Str name;
    Str type;
    Ast_Node_Index loop;
    Ast_Node_Index field;
} Specialize_Member;

// What came of looking for what a reflection construct is about. Alphabetical, because nothing
// depends on the order.
typedef enum {
    SPECIALIZE_LOOKUP_FOUND,
    SPECIALIZE_LOOKUP_NOT_FOUND,
    /**
     * Not known yet, such as the copy of a polymorphic struct that is not made yet.
     */
    SPECIALIZE_LOOKUP_PENDING,
} Specialize_Lookup;

/**
 * The state shared by the functions of the specialization. The tree of a round is the one that is
 * read, with its analysis and the origins of its nodes, and the next tree is the one that is made,
 * see `specialize_copy_tree`. A function that can fail returns false after it recorded the error
 * here, and its caller returns false too.
 */
typedef struct {
    Ast_Node const *nodes;
    Semantic_Binding const *bindings;
    Constant_Value const *constants;
    // The definitions of the tree of the round by their names, which its analysis made.
    Name_Table definitions;
    // The origins of the nodes of the tree of the round, or NULL when it is the tree that was
    // given, whose nodes are their own origins.
    Ast_Node_Index const *origins;
    size_t node_count;
    Ast_Node_Index root;
    size_t imported_end;
    Ast_Node *target;
    Ast_Node_Index *target_origins;
    size_t target_count;
    size_t target_max;
    // For each node of the tree of the round, where its copy is in the next tree, and the size of
    // the next tree after the node is copied, see `specialize_copy_range`.
    Ast_Node_Index *positions;
    Ast_Node_Index *ends;
    // For each node of the tree of the round, the generation of the copy that leaves it out, or
    // that replaces it, with `SPECIALIZE_MARK_REPLACED`.
    uint32_t *marks;
    // For each node of the tree of the round, the text that its copy has instead of its name or its
    // type, or a `Str` whose `bytes` is NULL.
    Str *rewrites;
    Specialize_Texts *texts;
    uint32_t generation;
    uint32_t round_generation;
    // The copies that are requested, `request_count` of the `SPECIALIZE_REQUEST_MAX` that the
    // caller has room for.
    Specialize_Request *requests;
    size_t request_count;
    // What the round found: the nodes whose copies are not the same, and the calls whose types are
    // not known yet, with the first of them and its type parameter that is not known, for the error
    // when they stay so.
    size_t change_count;
    size_t pending_count;
    Ast_Node_Index pending_call;
    Str pending_parameter;
    // The error when the first thing that is not known is a reflection construct and it stays so,
    // or `SPECIALIZE_STATUS_OK` when it is a call.
    Specialize_Status pending_status;
    Str pending_subject;
    // Whether the untyped constants say types although an argument is of a type that is not known,
    // which they do once a round has nothing else left to do.
    bool is_guessing;
    // Whether the tree that is made is the last, which has no default values of parameters.
    bool is_final;
    // Whether the program has a polymorphic definition or a procedure group, which the last tree
    // leaves out, also when nothing uses it.
    bool has_left_out;
    // The plans of the round, and the block or the cases that the scan leaves alone, from
    // `skip_start` up to `skip_end`, because they are only code once they are copied.
    Specialize_Plan plans[SPECIALIZE_PLAN_MAX];
    size_t plan_count;
    Ast_Node_Index skip_start;
    Ast_Node_Index skip_end;
    Str subject;
    Str detail;
    Str other;
    Str target_text;
    int64_t number;
    Specialize_Call call;
    Specialize_Status status;
} Specializer;

/**
 * How the arguments of a call and the parameters of the procedure that it calls go together, see
 * `specialize_arrange`: `parameters` are the ones that take an argument, which are all but the
 * context, and `given[i]` is the node of the argument for the parameter `i`, which is the value of a
 * named one, or `AST_NODE_INDEX_NONE` when the call gives none and the default value is taken.
 * `argument_of` is the index of the parameter of each argument of the call, in the order of the
 * source, which a call of a procedure group is ranked by.
 */
typedef struct {
    Ast_Node_Index parameters[SPECIALIZE_GROUP_ARGUMENT_MAX];
    Ast_Node_Index given[SPECIALIZE_GROUP_ARGUMENT_MAX];
    size_t argument_of[SPECIALIZE_GROUP_ARGUMENT_MAX];
    size_t parameter_count;
    size_t argument_count;
    bool has_names;
    // The argument or the parameter that an error is about.
    Ast_Node_Index culprit;
} Specialize_Arrangement;

typedef enum {
    /** The call needs nothing done: it gives as many arguments as there are parameters. */
    SPECIALIZE_ARRANGE_PLAIN,
    /** The arguments are put in the order of the parameters, and the defaults are given. */
    SPECIALIZE_ARRANGE_NEEDED,
    SPECIALIZE_ARRANGE_MISSING,
    SPECIALIZE_ARRANGE_NAME_UNKNOWN,
    SPECIALIZE_ARRANGE_REPEATED,
    SPECIALIZE_ARRANGE_UNSUPPORTED,
    /** More arguments or parameters than the compiler keeps. */
    SPECIALIZE_ARRANGE_LIMIT,
} Specialize_Arrange_Status;

static bool specialize_is_group(Ast_Node const *nodes, Ast_Node_Index definition);
static Ast_Node_Index specialize_argument_value(Ast_Node const *nodes, Ast_Node_Index argument);
static Ast_Node_Index specialize_parameter_default(Ast_Node const *nodes,
                                                   Ast_Node_Index parameter);
static bool specialize_is_untyped(Constant_Value constant);
static Specialize_Arrange_Status specialize_arrange(Specializer const *specializer,
                                                    Ast_Node_Index call, Ast_Node_Index procedure,
                                                    Specialize_Arrangement *arrangement);
static bool specialize_call_arrange(Specializer *specializer, Ast_Node_Index call,
                                    Ast_Node_Index definition, Str name, bool *is_planned);
static bool specialize_group_resolve(Specializer *specializer, Ast_Node_Index call,
                                     Ast_Node_Index group, Ast_Node_Index *member);
static bool             specialize_map_built_in        (Specializer *specializer,
                                                        Ast_Node_Index call);
static bool             specialize_map_delete          (Specializer *specializer,
                                                        Ast_Node_Index call);
static void             specialize_map_delete_link     (Specializer *specializer,
                                                        Ast_Node_Index call);
static bool             specialize_map_read            (Specializer *specializer,
                                                        Ast_Node_Index subscript,
                                                        Str procedure);
static bool             specialize_map_write           (Specializer *specializer,
                                                        Ast_Node_Index assignment);
static Specialize_Scalar specialize_scalar(Specializer const *specializer,
                                           Ast_Node_Index expression);
static size_t           specialize_vector_dimension(Specializer const *specializer,
                                                    Ast_Node_Index expression);
static Str              specialize_vector_procedure(size_t dimension, char const *operation);
static bool             specialize_vector_field(Specializer *specializer, Ast_Node_Index subscript,
                                                size_t dimension, bool *is_field);
static bool             specialize_vector_read(Specializer *specializer, Ast_Node_Index subscript,
                                               size_t dimension);
static bool             specialize_vector_write(Specializer *specializer, Ast_Node_Index assignment,
                                                size_t dimension);
static bool             specialize_takes_address(Str name);
static char const      *specialize_vector_operation(Ast_Node_Type node_type);
static bool             specialize_vector_operator(Specializer *specializer, Ast_Node_Index node,
                                                   size_t dimension, char const *operation);
static void             specialize_vector_assignment_link(Specializer *specializer,
                                                          Ast_Node_Index assignment);
static void             specialize_map_write_link      (Specializer *specializer,
                                                        Ast_Node_Index assignment);
static bool             specialize_has_address         (Specializer const *specializer,
                                                        Ast_Node_Index expression);
static bool             specialize_is_map              (Specializer const *specializer,
                                                        Ast_Node_Index expression);
static bool             specialize_is_map_key          (Specializer const *specializer, Str key);
static bool             specialize_call_scan           (Specializer *specializer,
                                                        Ast_Node_Index call,
                                                        Ast_Node_Index definition);
static Specialize_Deduction specialize_call_deduce     (Specializer *specializer,
                                                        Ast_Node_Index call,
                                                        Ast_Node_Index procedure,
                                                        Specialize_Substitution *deduced,
                                                        bool *is_explicit);
static Specialize_Type_Text specialize_canonical       (Specialize_Type_Tokens const *tokens,
                                                        size_t start, size_t end);
static bool             specialize_copy_range          (Specializer *specializer,
                                                        Ast_Node_Index start, Ast_Node_Index end,
                                                        Specialize_Substitution const *substitution,
                                                        Specialize_Member const *member,
                                                        bool is_span, Ast_Node_Index *copy);
static bool             specialize_copy_tree           (Specializer *specializer, bool is_final);
static Ast_Node_Index   specialize_definition_end      (Specializer const *specializer,
                                                        Ast_Node_Index definition);
static Ast_Node_Index   specialize_definition_find     (Specializer const *specializer, Str name);
static void             specialize_definition_link     (Specializer *specializer,
                                                        Ast_Node_Index definitions[2],
                                                        Ast_Node_Index copy);
static bool             specialize_built_in_result_text(Str name, size_t result_index,
                                                       Specialize_Type_Text *text);
static bool             specialize_definition_type     (Specializer const *specializer,
                                                        Ast_Node_Index target, size_t depth,
                                                        Specialize_Type_Text *text);
static Ast_Node_Index   specialize_call_arguments      (Specializer const *specializer,
                                                        Ast_Node_Index call);
static void             specialize_call_count_parameters(Specializer const *specializer,
                                                         Ast_Node_Index definition,
                                                         size_t *parameter_count,
                                                         size_t *value_count);
static void             specialize_call_note           (Specializer const *specializer,
                                                        Ast_Node_Index node,
                                                        Ast_Node_Index definition,
                                                        Specialize_Call *call);
static void             specialize_call_note_append    (Specialize_Call *call, Str part);
static void             specialize_call_note_append_count(Specialize_Call *call, size_t count);
static bool             specialize_expression_type     (Specializer const *specializer,
                                                        Ast_Node_Index expression, size_t depth,
                                                        Specialize_Type_Text *text);
static bool             specialize_fail                (Specializer *specializer,
                                                        Specialize_Status status, Str subject);
static bool             specialize_attribute_call_check(Specializer *specializer,
                                                        Ast_Node_Index block,
                                                        Ast_Node_Index call);
static bool             specialize_attribute_value_emit(Specializer *specializer,
                                                        Ast_Node_Index call,
                                                        Specialize_Member const *member,
                                                        size_t index, bool is_typed,
                                                        Ast_Node_Index *root);
static Ast_Node_Index   specialize_attribute_use_find  (Specializer const *specializer,
                                                        Ast_Node_Index call,
                                                        Ast_Node_Index field);
static bool             specialize_is_attribute_call   (Specializer const *specializer,
                                                        Ast_Node_Index node);
static bool             specialize_call_reflect        (Specializer *specializer,
                                                        Ast_Node_Index call, bool *is_handled);
static Ast_Node_Index   specialize_chain_end           (Specializer const *specializer,
                                                        Ast_Node_Index node);
static bool             specialize_field_access_reflect(Specializer *specializer,
                                                        Ast_Node_Index access);
static bool             specialize_for_reflect         (Specializer *specializer,
                                                        Ast_Node_Index loop);
static bool             specialize_is_member_ids       (Specializer const *specializer,
                                                        Ast_Node_Index node);
static bool             specialize_is_planned          (Specializer const *specializer,
                                                        Ast_Node_Index node);
static bool             specialize_match_reflect       (Specializer *specializer,
                                                        Ast_Node_Index match);
static void             specialize_pend                (Specializer *specializer,
                                                        Specialize_Status status, Str subject);
static void             specialize_plan_add            (Specializer *specializer,
                                                        Ast_Node_Index node, Specialize_Plan plan);
static bool             specialize_plan_emit           (Specializer *specializer,
                                                        Ast_Node_Index node,
                                                        Specialize_Plan const *plan,
                                                        Ast_Node_Index *copy);
static bool             specialize_plan_mark           (Specializer *specializer,
                                                        Ast_Node_Index node,
                                                        Specialize_Plan const *plan,
                                                        uint32_t generation);
static bool             specialize_reflect             (Specializer *specializer,
                                                        Ast_Node_Index node, bool *is_handled);
static Specialize_Lookup specialize_struct_find        (Specializer const *specializer,
                                                        Ast_Node_Index type,
                                                        Ast_Node_Index *struct_type);
static bool             specialize_struct_has_union    (Specializer const *specializer,
                                                        Ast_Node_Index struct_type);
static bool             specialize_subtree_bounds      (Specializer *specializer,
                                                        Ast_Node_Index node, Ast_Node_Index *first,
                                                        Ast_Node_Index *end);
static bool             specialize_subtree_end         (Specializer *specializer,
                                                        Ast_Node_Index node, Ast_Node_Index *end);
static bool             specialize_type_is_known       (Specializer const *specializer,
                                                        Specialize_Type_Tokens const *tokens);
static Specialize_Lookup specialize_type_of_text       (Specializer const *specializer,
                                                        Ast_Node_Index type_of,
                                                        Specialize_Type_Text *text);
static bool             specialize_wrapper_emit        (Specializer *specializer,
                                                        Ast_Node const *place,
                                                        Ast_Node_Index source,
                                                        Specialize_Member const *member,
                                                        Ast_Node_Index *statement);
static Ast_Node_Index   specialize_origin              (Specializer const *specializer,
                                                        Ast_Node_Index node);
static void             specialize_nodes_clear         (Specializer *specializer,
                                                        size_t *cleared_count);
static bool             specialize_parameters_collect  (Specializer *specializer,
                                                        Ast_Node_Index definition,
                                                        Specialize_Substitution *substitution);
static bool             specialize_request             (Specializer *specializer,
                                                        Ast_Node_Index generic, Str arguments,
                                                        Str source, Str *name);
static bool             specialize_round_scan          (Specializer *specializer);
static Str              specialize_store               (Specializer *specializer, Str text,
                                                        Str source);
static Str              specialize_substitute          (Specializer *specializer, Str text,
                                                        Specialize_Substitution const *substitution,
                                                        bool *is_failed);
static bool             specialize_has_parameter       (Str text,
                                                        Specialize_Substitution const *substitution);
static void             specialize_text_append         (Specialize_Type_Text *text, Str part);
static Str              specialize_text_str            (Specialize_Type_Text const *text);
static bool             specialize_type_match          (Specializer *specializer, Str pattern,
                                                        Str actual, Specialize_Substitution *deduced,
                                                        bool is_untyped, bool is_trial, Ast_Node_Index call,
                                                        bool *is_matched);
static bool             specialize_type_nodes_emit     (Specializer *specializer, Str text,
                                                        Ast_Node const *place,
                                                        Ast_Node_Index *root);
static bool             specialize_type_node_text      (Ast_Node const *nodes, Ast_Node_Index type,
                                                        Specialize_Type_Text *text);
static bool             specialize_type_text_process   (Specializer *specializer, Str text,
                                                        Str *canonical);
static Specialize_Type_Tokens specialize_type_tokenize (Str text);
static void             specialize_type_tokens_expand_maps(Specialize_Type_Tokens *tokens);
static size_t           specialize_type_extent         (Specialize_Type_Tokens const *tokens,
                                                        size_t start);

Specialize_Result specialize(Array_Slice nodes, Ast_Node_Index root, size_t imported_end,
                             Semantic_Result analyzed, Specialize_Buffers buffers,
                             Specialize_Texts *texts) {
    assert(nodes.elements != NULL);
    assert(root < nodes.length);
    assert(analyzed.status == SEMANTIC_STATUS_OK);
    assert(analyzed.bindings.length == nodes.length);
    assert(texts != NULL);
    assert(buffers.nodes.length == buffers.spare_nodes.length);
    assert(buffers.origins.length >= buffers.nodes.length);
    assert(buffers.spare_origins.length >= buffers.nodes.length);
    assert(buffers.positions.length > nodes.length);
    assert(buffers.ends.length > nodes.length);
    assert(buffers.marks.length > nodes.length);
    assert(buffers.rewrites.length >= nodes.length);
    assert(buffers.requests.length >= SPECIALIZE_REQUEST_MAX);

    Specializer specializer_state;
    Specializer *specializer = &specializer_state;
    *specializer = (Specializer){
        .nodes = nodes.elements,
        .bindings = analyzed.bindings.elements,
        .constants = analyzed.constants.elements,
        .definitions = analyzed.definitions,
        .origins = NULL,
        .node_count = nodes.length,
        .root = root,
        .imported_end = imported_end,
        .target = NULL,
        .target_origins = NULL,
        .target_count = 0,
        .target_max = buffers.nodes.length,
        .positions = buffers.positions.elements,
        .ends = buffers.ends.elements,
        .marks = buffers.marks.elements,
        .rewrites = buffers.rewrites.elements,
        .texts = texts,
        .generation = 1,
        .round_generation = 1,
        .requests = buffers.requests.elements,
        .request_count = 0,
        .change_count = 0,
        .pending_count = 0,
        .pending_call = AST_NODE_INDEX_NONE,
        .pending_parameter = STR_EMPTY,
        .pending_status = SPECIALIZE_STATUS_OK,
        .pending_subject = STR_EMPTY,
        .is_guessing = false,
        .is_final = false,
        .has_left_out = false,
        .plan_count = 0,
        .skip_start = AST_NODE_INDEX_NONE,
        .skip_end = AST_NODE_INDEX_NONE,
        .subject = STR_EMPTY,
        .detail = STR_EMPTY,
        .other = STR_EMPTY,
        .target_text = STR_EMPTY,
        .number = 0,
        .status = SPECIALIZE_STATUS_OK,
    };

    Specialize_Result result = {
        .nodes = nodes,
        .origins = buffers.origins,
        .semantic = analyzed,
        .subject = STR_EMPTY,
        .detail = STR_EMPTY,
        .other = STR_EMPTY,
        .target = STR_EMPTY,
        .number = 0,
        .root = root,
        .imported_end = imported_end,
        .status = SPECIALIZE_STATUS_OK,
    };

    // The last tree has no default values of parameters, which the calls have been given, so a
    // program that has some is copied.
    for (size_t i = 0; i < nodes.length; i += 1) {
        Ast_Node_Index type = ((Ast_Node const *)nodes.elements)[i].first_child;
        if (((Ast_Node const *)nodes.elements)[i].node_type == AST_NODE_TYPE_PARAMETER &&
            ((Ast_Node const *)nodes.elements)[type].next_sibling != AST_NODE_INDEX_NONE) {
            specializer->has_left_out = true;
        }
    }

    // The trees of the rounds alternate between the two buffers, and the first round reads the
    // tree that was given.
    Array_Slice node_buffers[2] = {buffers.nodes, buffers.spare_nodes};
    Array_Slice origin_buffers[2] = {buffers.origins, buffers.spare_origins};
    size_t next = 0;
    bool is_original = true;
    bool is_ok = true;
    size_t round = 0;
    // The marks and the texts of the nodes below this one are cleared, see
    // `specialize_nodes_clear`.
    size_t cleared_count = 0;
    for (round = 0; round < SPECIALIZE_ROUND_MAX && is_ok; round += 1) {
        specialize_nodes_clear(specializer, &cleared_count);
        specializer->change_count = 0;
        specializer->pending_count = 0;
        specializer->pending_call = AST_NODE_INDEX_NONE;
        specializer->pending_status = SPECIALIZE_STATUS_OK;
        specializer->plan_count = 0;
        specializer->generation += 1;
        specializer->round_generation = specializer->generation;
        is_ok = specialize_round_scan(specializer);
        if (not is_ok) {
            break;
        }
        if (specializer->change_count == 0) {
            // Nothing says the types that are not known any more, so another round lets the untyped
            // constants say what they would be by themselves.
            if (specializer->pending_count > 0 && not specializer->is_guessing) {
                specializer->is_guessing = true;
                continue;
            }
            if (specializer->pending_status != SPECIALIZE_STATUS_OK) {
                is_ok = specialize_fail(specializer, specializer->pending_status,
                                        specializer->pending_subject);
            } else if (specializer->pending_count > 0) {
                specializer->detail = specializer->pending_parameter;
                is_ok = specialize_fail(
                    specializer, SPECIALIZE_STATUS_TYPE_PARAMETER_UNDEDUCED,
                    specializer->nodes[specializer->pending_call].payload.call.name);
            }
            break;
        }
        specializer->is_guessing = false;

        specializer->target = node_buffers[next].elements;
        specializer->target_origins = origin_buffers[next].elements;
        is_ok = specialize_copy_tree(specializer, false);
        if (not is_ok) {
            break;
        }
        Semantic_Result semantic = semantic_analyze(
            array_slice_make(specializer->target, specializer->target_count),
            specializer->root, specializer->imported_end, buffers.bindings, buffers.constants,
            buffers.text, buffers.names);
        if (semantic.status != SEMANTIC_STATUS_OK) {
            result.semantic = semantic;
            result.status = SPECIALIZE_STATUS_SEMANTIC;
            return result;
        }
        specializer->nodes = specializer->target;
        specializer->origins = specializer->target_origins;
        specializer->node_count = specializer->target_count;
        specializer->bindings = semantic.bindings.elements;
        specializer->constants = semantic.constants.elements;
        specializer->definitions = semantic.definitions;
        is_original = false;
        next = 1 - next;
    }
    if (is_ok && round == SPECIALIZE_ROUND_MAX) {
        // The copy that was requested last is the one that goes on growing, and its name is told
        // at the place that needed it.
        assert(specializer->request_count > 0);
        specializer->number = SPECIALIZE_ROUND_MAX;
        is_ok = specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT,
                                specializer->requests[specializer->request_count - 1].name);
    }
    if (not is_ok) {
        result.subject = specializer->subject;
        result.detail = specializer->detail;
        result.other = specializer->other;
        result.target = specializer->target_text;
        result.number = specializer->number;
        result.call = specializer->call;
        result.status = specializer->status;
        return result;
    }

    // A program without polymorphic definitions, and without types to make canonical, is the tree
    // that was given, whose nodes are their own origins.
    if (is_original && not specializer->has_left_out) {
        Ast_Node_Index *origins = buffers.origins.elements;
        for (size_t i = 0; i < nodes.length; i += 1) {
            origins[i] = (Ast_Node_Index)i;
        }
        result.origins = array_slice_make(buffers.origins.elements, nodes.length);
        return result;
    }

    // The last tree has the polymorphic definitions, which nothing uses any more, and the targets
    // are given a tree without them.
    specializer->target = node_buffers[next].elements;
    specializer->target_origins = origin_buffers[next].elements;
    specializer->generation += 1;
    specializer->round_generation = specializer->generation;
    specializer->is_final = true;
    if (not specialize_copy_tree(specializer, true)) {
        result.subject = specializer->subject;
        result.number = specializer->number;
        result.call = specializer->call;
        result.status = specializer->status;
        return result;
    }
    Array_Slice final_nodes = array_slice_make(specializer->target, specializer->target_count);
    Semantic_Result semantic =
        semantic_analyze(final_nodes, specializer->root, specializer->imported_end,
                         buffers.bindings, buffers.constants, buffers.text, buffers.names);
    result.nodes = final_nodes;
    result.origins = array_slice_make(specializer->target_origins, specializer->target_count);
    result.semantic = semantic;
    result.root = specializer->root;
    result.imported_end = specializer->imported_end;
    if (semantic.status != SEMANTIC_STATUS_OK) {
        result.status = SPECIALIZE_STATUS_SEMANTIC;
    }
    return result;
}

Str specialize_source_of(Specialize_Texts const *texts, Str subject) {
    if (texts == NULL) {
        return subject;
    }
    // A text can be made of another text that was written, such as the name of a copy of a
    // procedure that a copy calls, which is followed back to the source. A text is only made of the
    // ones that were written before it, so there are no more steps than texts.
    for (size_t step = 0; step <= texts->entry_count; step += 1) {
        if (subject.bytes == NULL || subject.bytes < texts->bytes ||
            subject.bytes >= texts->bytes + texts->length) {
            return subject;
        }
        Str source = STR_EMPTY;
        for (size_t i = 0; i < texts->entry_count; i += 1) {
            Specialize_Text const *entry = &texts->entries[i];
            if (subject.bytes >= entry->text.bytes &&
                subject.bytes < entry->text.bytes + entry->text.length) {
                source = entry->source;
            }
        }
        if (source.bytes == NULL) {
            return subject;
        }
        subject = source;
    }
    return subject;
}

/**
 * Looks at every definition of the tree of the round that is not polymorphic, and notes what the
 * copy of it in the next tree has that is not the same: the calls of polymorphic procedures, whose
 * types are deduced, and which call the copy of the procedure for those types, and the types that
 * name a polymorphic struct with type arguments, which are made canonical, so that the same types
 * are one text, which is the name of the copy of the struct. Each copy that is needed is requested.
 * A polymorphic definition is only checked, because it is no code: the copies of it are. Returns
 * false after it recorded an error.
 */
static bool specialize_round_scan(Specializer *specializer) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index definition = nodes[specializer->root].first_child;
    // Every definition is a distinct node, so there cannot be more than there are nodes.
    for (size_t step = 0; step < specializer->node_count && definition != AST_NODE_INDEX_NONE;
         step += 1) {
        Ast_Node_Index end = specialize_definition_end(specializer, definition);
        if (ast_definition_is_polymorphic(nodes, definition)) {
            specializer->has_left_out = true;
            Specialize_Substitution parameters = {0};
            if (not specialize_parameters_collect(specializer, definition, &parameters)) {
                return false;
            }
            definition = nodes[definition].next_sibling;
            continue;
        }

        // The names of the members of a group are not uses of them as values.
        if (specialize_is_group(nodes, definition)) {
            specializer->has_left_out = true;
            definition = nodes[definition].next_sibling;
            continue;
        }

        for (Ast_Node_Index node = definition; node < end; node += 1) {
            if (node == specializer->skip_start) {
                node = specializer->skip_end - 1;
                specializer->skip_start = AST_NODE_INDEX_NONE;
                continue;
            }
            Ast_Node const *current = &nodes[node];
            bool is_handled = false;
            if (not specialize_reflect(specializer, node, &is_handled)) {
                return false;
            }
            if (is_handled) {
                continue;
            }
            Str text = STR_EMPTY;
            switch (current->node_type) {
            case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
            case AST_NODE_TYPE_ASSIGNMENT:
            case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
            case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
            case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT: {
                // What is assigned to is not read, so it is not the value of a key of a map. The
                // target of an assignment comes after it.
                Ast_Node_Index target = current->first_child;
                // `v += w` of vectors is a call with the address of `v`. The value of a key of a
                // map has no address, and its own error comes below.
                char const *operation = specialize_vector_operation(current->node_type);
                if (operation != NULL && (nodes[target].node_type != AST_NODE_TYPE_SUBSCRIPT ||
                                          not specialize_is_map(specializer,
                                                                nodes[target].first_child))) {
                    size_t assigned = specialize_vector_dimension(specializer, target);
                    if (assigned != 0 &&
                        assigned == specialize_vector_dimension(specializer, current->last_child)) {
                        if (not specialize_vector_operator(specializer, node, assigned,
                                                           operation)) {
                            return false;
                        }
                        break;
                    }
                    bool is_product =
                        current->node_type == AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT;
                    bool is_quotient = current->node_type == AST_NODE_TYPE_DIVISION_ASSIGNMENT;
                    Specialize_Scalar scalar = SPECIALIZE_SCALAR_NONE;
                    if (assigned != 0 && (is_product || is_quotient)) {
                        scalar = specialize_scalar(specializer, current->last_child);
                    }
                    if (scalar != SPECIALIZE_SCALAR_NONE) {
                        bool is_u64 = scalar == SPECIALIZE_SCALAR_U64;
                        char const *by_number =
                            is_product ? (is_u64 ? "scale_assign_u64" : "scale_assign")
                                       : (is_u64 ? "shrink_assign_u64" : "shrink_assign");
                        if (not specialize_vector_operator(specializer, node, assigned,
                                                           by_number)) {
                            return false;
                        }
                        break;
                    }
                }
                if (nodes[target].node_type == AST_NODE_TYPE_SUBSCRIPT) {
                    size_t dimension =
                        specialize_vector_dimension(specializer, nodes[target].first_child);
                    if (dimension != 0) {
                        if (not specialize_vector_write(specializer, node, dimension)) {
                            return false;
                        }
                        break;
                    }
                    specializer->rewrites[target] =
                        (Str){.bytes = NULL, .length = SPECIALIZE_REWRITE_CONSUMED};
                    if (not specialize_map_write(specializer, node)) {
                        return false;
                    }
                }
                break;
            }
            case AST_NODE_TYPE_SUBTRACTION:
            case AST_NODE_TYPE_MULTIPLICATION:
            case AST_NODE_TYPE_DIVISION:
            case AST_NODE_TYPE_ADDITION: {
                size_t dimension =
                    specialize_vector_dimension(specializer, current->first_child);
                size_t right = specialize_vector_dimension(specializer, current->last_child);
                char const *operation = specialize_vector_operation(current->node_type);
                if (dimension != 0 && dimension == right) {
                    if (not specialize_vector_operator(specializer, node, dimension, operation)) {
                        return false;
                    }
                } else if (current->node_type == AST_NODE_TYPE_MULTIPLICATION &&
                           (dimension == 0) != (right == 0)) {
                    // A vector is multiplied by a number on either side of it.
                    bool is_left = dimension != 0;
                    Specialize_Scalar scalar = specialize_scalar(
                        specializer, is_left ? current->last_child : current->first_child);
                    if (scalar == SPECIALIZE_SCALAR_NONE) {
                        break;
                    }
                    bool is_u64 = scalar == SPECIALIZE_SCALAR_U64;
                    char const *scale = is_left ? (is_u64 ? "scale_u64" : "scale")
                                                : (is_u64 ? "scaled_u64" : "scaled");
                    if (not specialize_vector_operator(specializer, node,
                                                       is_left ? dimension : right, scale)) {
                        return false;
                    }
                } else if (current->node_type == AST_NODE_TYPE_DIVISION && dimension != 0 &&
                           right == 0) {
                    // A vector is divided by a number, which is not divided by a vector.
                    Specialize_Scalar scalar = specialize_scalar(specializer, current->last_child);
                    if (scalar == SPECIALIZE_SCALAR_NONE) {
                        break;
                    }
                    if (not specialize_vector_operator(
                            specializer, node, dimension,
                            scalar == SPECIALIZE_SCALAR_U64 ? "shrink_u64" : "shrink")) {
                        return false;
                    }
                }
                break;
            }
            case AST_NODE_TYPE_SUBSCRIPT: {
                if (specializer->rewrites[node].length != 0) {
                    break;
                }
                size_t dimension = specialize_vector_dimension(specializer, current->first_child);
                if (dimension != 0) {
                    if (not specialize_vector_read(specializer, node, dimension)) {
                        return false;
                    }
                } else if (not specialize_map_read(specializer, node, STR("mu.map_get"))) {
                    return false;
                }
                break;
            }
            case AST_NODE_TYPE_VARIABLE_DEFINITION:
                // `value, exists := m[key]` asks for the value and whether the key is there. The
                // value comes after the definition of the first name.
                if (current->result_count > 1 && current->first_child != AST_NODE_INDEX_NONE &&
                    nodes[current->first_child].node_type == AST_NODE_TYPE_SUBSCRIPT &&
                    not specialize_map_read(specializer, current->first_child,
                                            STR("mu.map_lookup"))) {
                    return false;
                }
                break;
            case AST_NODE_TYPE_CALL:
                if (not specialize_call_scan(specializer, node, definition)) {
                    return false;
                }
                break;
            case AST_NODE_TYPE_PARAMETER: {
                // A default value that is a constant is of the type of the parameter, which the
                // calls that use it would find out, but a procedure that no call uses it of
                // would not say.
                Ast_Node_Index type = current->first_child;
                Ast_Node_Index value = specialize_parameter_default(nodes, node);
                if (value != AST_NODE_INDEX_NONE &&
                    nodes[type].node_type == AST_NODE_TYPE_TYPE_NAME &&
                    specialize_is_untyped(specializer->constants[value]) &&
                    constant_convert_to(nodes, type, value, specializer->constants[value]).status !=
                        CONSTANT_STATUS_OK) {
                    specializer->detail = nodes[type].payload.type_name.name;
                    return specialize_fail(specializer,
                                           SPECIALIZE_STATUS_ARGUMENT_DEFAULT_MISMATCH,
                                           current->payload.parameter.name);
                }
                break;
            }
            case AST_NODE_TYPE_IDENTIFIER: {
                Semantic_Binding binding = specializer->bindings[node];
                if (binding.kind == SEMANTIC_BINDING_KIND_CONSTANT &&
                    specialize_is_group(nodes, binding.target)) {
                    return specialize_fail(specializer,
                                           SPECIALIZE_STATUS_PROCEDURE_GROUP_NOT_CALLED,
                                           current->payload.identifier.name);
                }
                if (binding.kind == SEMANTIC_BINDING_KIND_CONSTANT &&
                    ast_definition_is_polymorphic(nodes, binding.target)) {
                    return specialize_fail(specializer, SPECIALIZE_STATUS_PROCEDURE_NOT_CALLED,
                                           current->payload.identifier.name);
                }
                break;
            }
            case AST_NODE_TYPE_TYPE_NAME:
                text = current->payload.type_name.name;
                break;
            case AST_NODE_TYPE_STRUCT_LITERAL:
                text = current->payload.struct_literal.name;
                break;
            case AST_NODE_TYPE_CAST:
            case AST_NODE_TYPE_TRANSMUTE:
                text = current->payload.cast.type_name;
                break;
            case AST_NODE_TYPE_PROCEDURE:
            case AST_NODE_TYPE_PROCEDURE_TYPE:
                text = current->payload.procedure.return_type;
                break;
            default:
                break;
            }
            if (text.bytes == NULL) {
                continue;
            }
            // A type is made canonical, and the copies of the structs that it names are requested.
            // The children of a type name are its type arguments, which its text has, so the copy
            // has none.
            Str canonical = STR_EMPTY;
            if (not specialize_type_text_process(specializer, text, &canonical)) {
                return false;
            }
            bool has_arguments = current->node_type == AST_NODE_TYPE_TYPE_NAME &&
                                 current->first_child != AST_NODE_INDEX_NONE;
            if (canonical.bytes != text.bytes || has_arguments) {
                specializer->rewrites[node] = canonical;
                specializer->change_count += 1;
            }
            if (has_arguments) {
                for (Ast_Node_Index child = current->first_child; child != AST_NODE_INDEX_NONE;
                     child = nodes[child].next_sibling) {
                    // A type is its node and the nodes after it up to its last descendant, which
                    // is the last child of the last child, and so on.
                    Ast_Node_Index last = child;
                    for (size_t depth = 0; depth < specializer->node_count &&
                                           nodes[last].last_child != AST_NODE_INDEX_NONE;
                         depth += 1) {
                        last = nodes[last].last_child;
                    }
                    for (Ast_Node_Index dropped = child; dropped <= last; dropped += 1) {
                        specializer->marks[dropped] = specializer->round_generation;
                    }
                }
            }
        }
        definition = nodes[definition].next_sibling;
    }
    return true;
}

/**
 * Looks at how `call` of the procedure `definition` gives its arguments, see `specialize_arrange`:
 * when they must be put in the order of the parameters, or the default values given, the call is
 * planned to be made again that way, with the name `name`, or its own when that has no bytes, and
 * `*is_planned` is true. The arguments are left alone until the next round, which finds the call
 * with all of them in place. Returns false after it recorded an error.
 */
static bool specialize_call_arrange(Specializer *specializer, Ast_Node_Index call,
                                    Ast_Node_Index definition, Str name, bool *is_planned) {
    Ast_Node const *nodes = specializer->nodes;
    *is_planned = false;
    Ast_Node_Index procedure = nodes[definition].first_child;
    Specialize_Arrangement arrangement;
    switch (specialize_arrange(specializer, call, procedure, &arrangement)) {
    case SPECIALIZE_ARRANGE_PLAIN:
        return true;
    case SPECIALIZE_ARRANGE_LIMIT:
        specializer->number = SPECIALIZE_GROUP_ARGUMENT_MAX;
        return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, nodes[call].payload.call.name);
    case SPECIALIZE_ARRANGE_UNSUPPORTED:
        return specialize_fail(specializer, SPECIALIZE_STATUS_ARGUMENT_NAME_UNSUPPORTED,
                               nodes[call].payload.call.name);
    case SPECIALIZE_ARRANGE_MISSING:
        specializer->detail = nodes[arrangement.culprit].payload.parameter.name;
        return specialize_fail(specializer, SPECIALIZE_STATUS_ARGUMENT_MISSING,
                               nodes[call].payload.call.name);
    case SPECIALIZE_ARRANGE_NAME_UNKNOWN:
        specializer->detail = ast_definition_name(&nodes[definition]);
        return specialize_fail(specializer, SPECIALIZE_STATUS_ARGUMENT_NAME_UNKNOWN,
                               nodes[arrangement.culprit].payload.named_argument.name);
    case SPECIALIZE_ARRANGE_REPEATED:
        specializer->detail = ast_definition_name(&nodes[definition]);
        return specialize_fail(specializer, SPECIALIZE_STATUS_ARGUMENT_REPEATED,
                               nodes[arrangement.culprit].payload.named_argument.name);
    case SPECIALIZE_ARRANGE_NEEDED:
        break;
    }

    Specialize_Plan plan = {
        .text = name,
        .count = 0,
        .target = procedure,
        .kind = SPECIALIZE_PLAN_CALL,
    };
    specialize_plan_add(specializer, call, plan);
    if (not specialize_is_planned(specializer, call)) {
        return true;
    }
    *is_planned = true;
    // The arguments are copied with the call, and looked at again in the next round.
    Ast_Node_Index end = call + 1;
    if (not specialize_subtree_end(specializer, call, &end)) {
        return false;
    }
    if (end > call + 1) {
        specializer->skip_start = call + 1;
        specializer->skip_end = end;
    }
    return true;
}

/**
 * Looks at `call` of `definition`, which is not polymorphic: a call of a polymorphic procedure has
 * its types deduced, the copy for them is requested, and the call is noted to call it, without the
 * arguments that are types when it gives them. A call whose types are not known yet is counted, to
 * be looked at in the next round. Returns false after it recorded an error.
 */
static bool specialize_call_scan(Specializer *specializer, Ast_Node_Index call,
                                 Ast_Node_Index definition) {
    (void)definition;
    Ast_Node const *nodes = specializer->nodes;
    Semantic_Binding binding = specializer->bindings[call];
    // Only the parameters of a procedure that the program defines have names.
    bool has_names = false;
    for (Ast_Node_Index argument = nodes[call].first_child; argument != AST_NODE_INDEX_NONE;
         argument = nodes[argument].next_sibling) {
        has_names = has_names || nodes[argument].node_type == AST_NODE_TYPE_NAMED_ARGUMENT;
    }
    if (binding.kind != SEMANTIC_BINDING_KIND_CONSTANT && has_names) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_ARGUMENT_NAME_UNSUPPORTED,
                               nodes[call].payload.call.name);
    }
    if (binding.kind == SEMANTIC_BINDING_KIND_NONE) {
        return specialize_map_built_in(specializer, call);
    }
    if (binding.kind != SEMANTIC_BINDING_KIND_CONSTANT) {
        return true;
    }
    if (specialize_is_group(nodes, binding.target)) {
        Ast_Node_Index member = AST_NODE_INDEX_NONE;
        if (not specialize_group_resolve(specializer, call, binding.target, &member)) {
            return false;
        }
        if (member == AST_NODE_INDEX_NONE) {
            return true;
        }
        binding.target = member;
        // The next round binds the call to the member, with its arguments in the order of the
        // parameters, so it is polymorphic or not as the member is.
        Str stored = specialize_store(specializer, ast_definition_name(&nodes[member]),
                                      nodes[call].payload.call.name);
        if (stored.bytes == NULL) {
            return false;
        }
        bool is_planned = false;
        if (not specialize_call_arrange(specializer, call, member, stored, &is_planned)) {
            return false;
        }
        if (is_planned) {
            return true;
        }
        if (not ast_definition_is_polymorphic(nodes, member)) {
            specializer->rewrites[call] = stored;
            specializer->change_count += 1;
            return true;
        }
    } else {
        bool is_planned = false;
        if (not specialize_call_arrange(specializer, call, binding.target, STR_EMPTY,
                                        &is_planned)) {
            return false;
        }
        if (is_planned) {
            return true;
        }
        if (not ast_definition_is_polymorphic(nodes, binding.target)) {
            return true;
        }
    }

    Specialize_Substitution deduced = {0};
    bool is_explicit = false;
    Specialize_Deduction deduction =
        specialize_call_deduce(specializer, call, binding.target, &deduced, &is_explicit);
    if (deduction == SPECIALIZE_DEDUCTION_FAILED) {
        return false;
    }
    if (deduction == SPECIALIZE_DEDUCTION_PENDING) {
        if (specializer->pending_count == 0) {
            specializer->pending_call = call;
        }
        specializer->pending_count += 1;
        return true;
    }

    // The types as one text, in the order of the type parameters.
    Specialize_Type_Text arguments = {.length = 0, .is_overflowed = false};
    for (size_t i = 0; i < deduced.count; i += 1) {
        if (i > 0) {
            specialize_text_append(&arguments, STR(", "));
        }
        specialize_text_append(&arguments, deduced.arguments[i]);
    }
    if (arguments.is_overflowed) {
        specializer->number = SPECIALIZE_TYPE_TEXT_SIZE_BYTES;
        return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, nodes[call].payload.call.name);
    }
    Str name = STR_EMPTY;
    if (not specialize_request(specializer, binding.target, specialize_text_str(&arguments),
                               nodes[call].payload.call.name, &name)) {
        return false;
    }
    Str stored = specialize_store(specializer, name, nodes[call].payload.call.name);
    if (stored.bytes == NULL) {
        return false;
    }
    specializer->rewrites[call] = stored;
    specializer->change_count += 1;

    // The arguments that are types are left out of the copy, because the copy of the procedure has
    // no type parameters. They are types, whose nodes are each one after the other.
    if (is_explicit) {
        Ast_Node_Index procedure = nodes[binding.target].first_child;
        Ast_Node_Index parameter = nodes[procedure].first_child;
        for (Ast_Node_Index argument = nodes[call].first_child; argument != AST_NODE_INDEX_NONE;
             argument = nodes[argument].next_sibling) {
            if (ast_parameter_is_type(nodes, parameter)) {
                Ast_Node_Index last = argument;
                for (size_t depth = 0; depth < specializer->node_count &&
                                       nodes[last].last_child != AST_NODE_INDEX_NONE;
                     depth += 1) {
                    last = nodes[last].last_child;
                }
                for (Ast_Node_Index dropped = argument; dropped <= last; dropped += 1) {
                    specializer->marks[dropped] = specializer->round_generation;
                }
            }
            parameter = nodes[parameter].next_sibling;
        }
    }
    return true;
}

static bool specialize_is_group(Ast_Node const *nodes, Ast_Node_Index definition) {
    return nodes[definition].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
           nodes[nodes[definition].first_child].node_type == AST_NODE_TYPE_PROCEDURE_GROUP;
}

/** Returns `text` in the one form that two texts of the same type have. */
static Specialize_Type_Text specialize_type_normalize(Str text) {
    Specialize_Type_Tokens const tokens = specialize_type_tokenize(text);
    if (not tokens.is_valid) {
        Specialize_Type_Text copy = {.length = 0, .is_overflowed = false};
        specialize_text_append(&copy, text);
        return copy;
    }
    return specialize_canonical(&tokens, 0, tokens.count);
}

/** Returns whether an untyped constant of the kind `type` can become the type named `name`. */
static bool specialize_constant_fits_name(Constant_Type type, Str name) {
    static char const *const floats[] = {"F32", "F64"};
    // An integer becomes a float of C, but not one of Mialu.
    static char const *const c_floats[] = {"C_Float", "C_Double"};
    static char const *const integers[] = {"Int",  "Byte", "I8",  "I16",   "I32",
                                           "I64",  "U8",   "U16", "U32",   "U64",
                                           "Rune", "C_Int", "C_UInt"};
    bool is_integer = type == CONSTANT_TYPE_UNTYPED_INTEGER;
    bool is_number = is_integer || type == CONSTANT_TYPE_UNTYPED_FLOAT;
    for (size_t i = 0; type == CONSTANT_TYPE_UNTYPED_FLOAT && i < sizeof(floats) / sizeof(floats[0]);
         i += 1) {
        if (str_equals(name, str_make(floats[i], strlen(floats[i])))) {
            return true;
        }
    }
    for (size_t i = 0; is_number && i < sizeof(c_floats) / sizeof(c_floats[0]); i += 1) {
        if (str_equals(name, str_make(c_floats[i], strlen(c_floats[i])))) {
            return true;
        }
    }
    for (size_t i = 0; is_integer && i < sizeof(integers) / sizeof(integers[0]); i += 1) {
        if (str_equals(name, str_make(integers[i], strlen(integers[i])))) {
            return true;
        }
    }
    if (type == CONSTANT_TYPE_UNTYPED_RUNE || type == CONSTANT_TYPE_RUNE) {
        return str_equals(name, STR("Rune")) || str_equals(name, STR("Byte"));
    }
    if (type == CONSTANT_TYPE_UNTYPED_BOOL) {
        return str_equals(name, STR("Bool")) || str_equals(name, STR("C_Bool"));
    }
    if (type == CONSTANT_TYPE_UNTYPED_STRING) {
        return str_equals(name, STR("Str")) || str_equals(name, STR("C_Str"));
    }
    return false;
}

/** Returns whether `constant` is one whose type is given by where it is. */
static bool specialize_is_untyped(Constant_Value constant) {
    return constant.status == CONSTANT_STATUS_OK &&
           (constant.type == CONSTANT_TYPE_UNTYPED_BOOL ||
            constant.type == CONSTANT_TYPE_UNTYPED_FLOAT ||
            constant.type == CONSTANT_TYPE_UNTYPED_INTEGER ||
            constant.type == CONSTANT_TYPE_UNTYPED_RUNE ||
            constant.type == CONSTANT_TYPE_UNTYPED_STRING || constant.type == CONSTANT_TYPE_RUNE);
}

/** Returns the expression of an argument: the value of a named one, and otherwise itself. */
static Ast_Node_Index specialize_argument_value(Ast_Node const *nodes, Ast_Node_Index argument) {
    if (nodes[argument].node_type == AST_NODE_TYPE_NAMED_ARGUMENT) {
        return nodes[argument].first_child;
    }
    return argument;
}

/** Returns the default value of `parameter`, or `AST_NODE_INDEX_NONE` when it has none. */
static Ast_Node_Index specialize_parameter_default(Ast_Node const *nodes,
                                                   Ast_Node_Index parameter) {
    return nodes[nodes[parameter].first_child].next_sibling;
}

/**
 * Works out how `call` gives its arguments to the parameters of `procedure`, an
 * `AST_NODE_TYPE_PROCEDURE`: the arguments without a name are for the first parameters in the order
 * that they are written, and each one with a name is for the parameter of that name. A parameter
 * that gets no argument takes its default value, and one that has none is an error when the call
 * has named arguments. A call without names that gives fewer arguments than there are parameters,
 * of which one has no default value, is left as it is, for the target to say that it has too few.
 */
static Specialize_Arrange_Status specialize_arrange(Specializer const *specializer,
                                                    Ast_Node_Index call, Ast_Node_Index procedure,
                                                    Specialize_Arrangement *arrangement) {
    Ast_Node const *nodes = specializer->nodes;
    *arrangement = (Specialize_Arrangement){
        .parameter_count = 0, .argument_count = 0, .has_names = false, .culprit = AST_NODE_INDEX_NONE};

    bool has_type_parameter = false;
    for (Ast_Node_Index parameter = nodes[procedure].first_child;
         parameter != AST_NODE_INDEX_NONE && nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER;
         parameter = nodes[parameter].next_sibling) {
        if (str_equals(nodes[parameter].payload.parameter.name, ast_context_name())) {
            continue;
        }
        if (ast_parameter_is_type(nodes, parameter)) {
            has_type_parameter = true;
        }
        if (arrangement->parameter_count == SPECIALIZE_GROUP_ARGUMENT_MAX) {
            return SPECIALIZE_ARRANGE_LIMIT;
        }
        arrangement->parameters[arrangement->parameter_count] = parameter;
        arrangement->given[arrangement->parameter_count] = AST_NODE_INDEX_NONE;
        arrangement->parameter_count += 1;
    }

    Ast_Node_Index first = nodes[call].first_child;
    if (first != AST_NODE_INDEX_NONE && ast_argument_is_context(&nodes[first])) {
        first = nodes[first].next_sibling;
    }
    size_t positional_count = 0;
    for (Ast_Node_Index argument = first; argument != AST_NODE_INDEX_NONE;
         argument = nodes[argument].next_sibling) {
        if (nodes[argument].node_type == AST_NODE_TYPE_NAMED_ARGUMENT) {
            arrangement->has_names = true;
        } else {
            positional_count += 1;
        }
    }
    // A procedure with a type parameter takes its types as arguments, which the names and the
    // defaults would be mixed up with.
    if (has_type_parameter) {
        return arrangement->has_names ? SPECIALIZE_ARRANGE_UNSUPPORTED : SPECIALIZE_ARRANGE_PLAIN;
    }
    if (not arrangement->has_names && positional_count >= arrangement->parameter_count) {
        for (size_t i = 0; i < positional_count && i < SPECIALIZE_GROUP_ARGUMENT_MAX; i += 1) {
            arrangement->argument_of[i] = i;
        }
        arrangement->argument_count = positional_count;
        return SPECIALIZE_ARRANGE_PLAIN;
    }

    // The arguments without a name are for the first parameters.
    size_t index = 0;
    for (Ast_Node_Index argument = first; argument != AST_NODE_INDEX_NONE;
         argument = nodes[argument].next_sibling) {
        if (index == SPECIALIZE_GROUP_ARGUMENT_MAX) {
            return SPECIALIZE_ARRANGE_LIMIT;
        }
        if (nodes[argument].node_type == AST_NODE_TYPE_NAMED_ARGUMENT) {
            size_t found = arrangement->parameter_count;
            for (size_t i = 0; i < arrangement->parameter_count; i += 1) {
                if (str_equals(nodes[arrangement->parameters[i]].payload.parameter.name,
                               nodes[argument].payload.named_argument.name)) {
                    found = i;
                }
            }
            if (found == arrangement->parameter_count) {
                arrangement->culprit = argument;
                return SPECIALIZE_ARRANGE_NAME_UNKNOWN;
            }
            // By position, or by an earlier name.
            if (found < positional_count || arrangement->given[found] != AST_NODE_INDEX_NONE) {
                arrangement->culprit = argument;
                return SPECIALIZE_ARRANGE_REPEATED;
            }
            arrangement->given[found] = specialize_argument_value(nodes, argument);
            arrangement->argument_of[index] = found;
        } else if (index < arrangement->parameter_count) {
            arrangement->given[index] = argument;
            arrangement->argument_of[index] = index;
        } else {
            // More arguments than parameters, which the target counts.
            return SPECIALIZE_ARRANGE_PLAIN;
        }
        index += 1;
    }
    arrangement->argument_count = index;

    for (size_t i = 0; i < arrangement->parameter_count; i += 1) {
        if (arrangement->given[i] != AST_NODE_INDEX_NONE) {
            continue;
        }
        if (specialize_parameter_default(nodes, arrangement->parameters[i]) ==
            AST_NODE_INDEX_NONE) {
            arrangement->culprit = arrangement->parameters[i];
            return arrangement->has_names ? SPECIALIZE_ARRANGE_MISSING : SPECIALIZE_ARRANGE_PLAIN;
        }
    }
    return SPECIALIZE_ARRANGE_NEEDED;
}

/**
 * Makes the call that the plan of `call` says, at the end of the next tree, and sets `*copy` to it:
 * the arguments are copies of the ones of `call`, in the order of the parameters of
 * `plan->target`, and the parameters that none is for have a copy of the default value, which is a
 * literal. Returns false after it recorded an error.
 */
static bool specialize_call_emit(Specializer *specializer, Ast_Node_Index call,
                                 Specialize_Plan const *plan, Ast_Node_Index *copy) {
    Ast_Node const *nodes = specializer->nodes;
    Specialize_Arrangement arrangement;
    Specialize_Arrange_Status status = specialize_arrange(specializer, call, plan->target,
                                                          &arrangement);
    assert(status == SPECIALIZE_ARRANGE_NEEDED);
    (void)status;

    if (specializer->target_count == specializer->target_max) {
        specializer->number = (int64_t)specializer->target_max;
        return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, nodes[call].payload.call.name);
    }
    Ast_Node_Index made = (Ast_Node_Index)specializer->target_count;
    specializer->target[made] = nodes[call];
    specializer->target[made].first_child = AST_NODE_INDEX_NONE;
    specializer->target[made].last_child = AST_NODE_INDEX_NONE;
    specializer->target[made].next_sibling = AST_NODE_INDEX_NONE;
    if (plan->text.bytes != NULL) {
        specializer->target[made].payload.call.name = plan->text;
    }
    specializer->target_origins[made] = specialize_origin(specializer, call);
    specializer->target_count += 1;

    // The context, then an argument for each parameter, whose default value is a literal of the
    // definition of the procedure, which is not under the call.
    Ast_Node_Index sources[SPECIALIZE_GROUP_ARGUMENT_MAX + 1];
    bool is_default[SPECIALIZE_GROUP_ARGUMENT_MAX + 1];
    size_t source_count = 0;
    Ast_Node_Index context = nodes[call].first_child;
    if (context != AST_NODE_INDEX_NONE && ast_argument_is_context(&nodes[context])) {
        sources[source_count] = context;
        is_default[source_count] = false;
        source_count += 1;
    }
    for (size_t i = 0; i < arrangement.parameter_count; i += 1) {
        Ast_Node_Index source = arrangement.given[i];
        bool is_taken = source == AST_NODE_INDEX_NONE;
        if (is_taken) {
            source = specialize_parameter_default(nodes, arrangement.parameters[i]);
        }
        sources[source_count] = source;
        is_default[source_count] = is_taken;
        source_count += 1;
    }

    Ast_Node_Index previous = AST_NODE_INDEX_NONE;
    for (size_t i = 0; i < source_count; i += 1) {
        Ast_Node_Index source = sources[i];
        Ast_Node_Index root = AST_NODE_INDEX_NONE;
        if (is_default[i]) {
            if (specializer->target_count == specializer->target_max) {
                specializer->number = (int64_t)specializer->target_max;
                return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT,
                                       nodes[call].payload.call.name);
            }
            root = (Ast_Node_Index)specializer->target_count;
            specializer->target[root] = nodes[source];
            specializer->target[root].first_child = AST_NODE_INDEX_NONE;
            specializer->target[root].last_child = AST_NODE_INDEX_NONE;
            specializer->target[root].next_sibling = AST_NODE_INDEX_NONE;
            specializer->target_origins[root] = specialize_origin(specializer, source);
            specializer->target_count += 1;
        } else {
            Ast_Node_Index start = source;
            Ast_Node_Index end = source + 1;
            if (not specialize_subtree_bounds(specializer, source, &start, &end)) {
                return false;
            }
            // The link to the node that comes after the argument is of no use here.
            Ast_Node_Index after = nodes[source].next_sibling;
            if (after != AST_NODE_INDEX_NONE) {
                specializer->positions[after] = AST_NODE_INDEX_NONE;
            }
            Ast_Node_Index first = AST_NODE_INDEX_NONE;
            if (not specialize_copy_range(specializer, start, end, NULL, NULL, true, &first)) {
                return false;
            }
            root = specializer->positions[source];
        }
        if (previous == AST_NODE_INDEX_NONE) {
            specializer->target[made].first_child = root;
        } else {
            specializer->target[specialize_chain_end(specializer, previous)].next_sibling = root;
        }
        previous = root;
    }
    specializer->target[made].last_child = previous == AST_NODE_INDEX_NONE
                                               ? AST_NODE_INDEX_NONE
                                               : specialize_chain_end(specializer, previous);
    *copy = made;
    return true;
}

/**
 * Says how well the argument `argument` is taken by the parameter whose type is the node `type`,
 * in a procedure whose type parameters are `deduced`, which it gives types to. Returns false after
 * it recorded an error.
 */
static bool specialize_group_argument_rank(Specializer *specializer, Ast_Node_Index call,
                                           Ast_Node_Index argument, Ast_Node_Index type,
                                           Specialize_Substitution *deduced,
                                           Specialize_Rank *rank) {
    Ast_Node const *nodes = specializer->nodes;
    Constant_Value constant = specializer->constants[argument];
    bool is_untyped = specialize_is_untyped(constant);
    *rank = SPECIALIZE_RANK_NONE;

    // A type that has no text, such as a pointer to a procedure, is only for the target to check.
    Specialize_Type_Text pattern = {.length = 0, .is_overflowed = false};
    bool has_pattern = specialize_type_node_text(nodes, type, &pattern);
    bool is_polymorphic =
        has_pattern && specialize_has_parameter(specialize_text_str(&pattern), deduced);
    Specialize_Type_Text wanted = specialize_type_normalize(specialize_text_str(&pattern));
    Str name = specialize_text_str(&wanted);

    Specialize_Type_Text actual = {.length = 0, .is_overflowed = false};
    if (not specialize_expression_type(specializer, argument, 0, &actual)) {
        Ast_Node_Type node_type = nodes[argument].node_type;
        if (node_type == AST_NODE_TYPE_NIL_LITERAL) {
            if (not has_pattern || (name.length > 0 && name.bytes[0] == '^') ||
                str_equals(name, STR("C_Str"))) {
                *rank = SPECIALIZE_RANK_CONVERTED;
            }
            return true;
        }
        if (node_type == AST_NODE_TYPE_ENUM_LITERAL) {
            Ast_Node_Index definition = has_pattern
                                            ? specialize_definition_find(specializer, name)
                                            : AST_NODE_INDEX_NONE;
            if (definition == AST_NODE_INDEX_NONE ||
                nodes[nodes[definition].first_child].node_type != AST_NODE_TYPE_ENUM_TYPE) {
                return true;
            }
            for (Ast_Node_Index member = nodes[nodes[definition].first_child].first_child;
                 member != AST_NODE_INDEX_NONE; member = nodes[member].next_sibling) {
                if (str_equals(nodes[member].payload.enum_member.name,
                               nodes[argument].payload.enum_literal.name)) {
                    *rank = SPECIALIZE_RANK_CONVERTED;
                }
            }
            return true;
        }
        // A later round may know the type. When none does, every parameter may take it.
        *rank = specializer->is_guessing ? SPECIALIZE_RANK_CONVERTED : SPECIALIZE_RANK_PENDING;
        return true;
    }
    Specialize_Type_Text given = specialize_type_normalize(specialize_text_str(&actual));
    Str got = specialize_text_str(&given);

    if (is_polymorphic) {
        bool is_matched = false;
        if (not specialize_type_match(specializer, specialize_text_str(&pattern), got, deduced,
                                      is_untyped, true, call, &is_matched)) {
            return false;
        }
        // An untyped constant must become the type that other arguments gave the type parameter.
        for (size_t i = 0; is_matched && is_untyped && i < deduced->count; i += 1) {
            Str parameter = name;
            if (parameter.length > 0 && parameter.bytes[0] == '$') {
                parameter = str_make(parameter.bytes + 1, parameter.length - 1);
            }
            if (str_equals(deduced->names[i], parameter)) {
                Str bound = deduced->arguments[i];
                is_matched = str_equals(bound, got) ||
                             specialize_constant_fits_name(constant.type, bound);
            }
        }
        if (is_matched) {
            Specialize_Type_Tokens const tokens = specialize_type_tokenize(name);
            *rank = tokens.count == 1 ? SPECIALIZE_RANK_ANY : SPECIALIZE_RANK_POLYMORPHIC;
        }
        return true;
    }

    if (not has_pattern) {
        *rank = SPECIALIZE_RANK_CONVERTED;
        return true;
    }
    if (str_equals(name, got)) {
        *rank = SPECIALIZE_RANK_EXACT;
    } else if (is_untyped) {
        if (nodes[type].node_type == AST_NODE_TYPE_TYPE_NAME &&
            specialize_constant_fits_name(constant.type, name)) {
            // An integer that does not fit in the type is not taken, as `300` is not by a `Byte`.
            bool is_checked = not str_equals(name, STR("C_Str"));
            if (not is_checked || constant_convert_to(nodes, type, argument, constant).status ==
                                      CONSTANT_STATUS_OK) {
                *rank = SPECIALIZE_RANK_CONVERTED;
            }
        }
    } else if (name.length > 2 && name.bytes[0] == '[' && name.bytes[1] == ']' && got.length > 2 &&
               got.bytes[0] == '[') {
        // An array is given where a slice of its element type is wanted.
        size_t close = 0;
        while (close < got.length && got.bytes[close] != ']') {
            close += 1;
        }
        if (close < got.length && str_equals(str_make(got.bytes + close + 1, got.length - close - 1),
                                             str_make(name.bytes + 2, name.length - 2))) {
            *rank = SPECIALIZE_RANK_CONVERTED;
        }
    }
    return true;
}

/** Returns whether no argument is taken worse by `left` than by `right`, and one is better. */
static bool specialize_group_is_better(Specialize_Candidate const *left,
                                       Specialize_Candidate const *right, size_t count) {
    bool is_better_once = false;
    for (size_t i = 0; i < count; i += 1) {
        if (left->ranks[i] > right->ranks[i]) {
            return false;
        }
        is_better_once = is_better_once || left->ranks[i] < right->ranks[i];
    }
    return is_better_once;
}

/**
 * Writes the types of the arguments of `call` from `first` on to the texts, separated by `, `, for
 * an error about the call.
 */
static Str specialize_group_argument_types(Specializer *specializer, Ast_Node_Index first) {
    Specialize_Type_Text types = {.length = 0, .is_overflowed = false};
    for (Ast_Node_Index argument = first; argument != AST_NODE_INDEX_NONE;
         argument = specializer->nodes[argument].next_sibling) {
        Specialize_Type_Text type = {.length = 0, .is_overflowed = false};
        if (argument != first) {
            specialize_text_append(&types, STR(", "));
        }
        if (specialize_expression_type(
                specializer, specialize_argument_value(specializer->nodes, argument), 0, &type)) {
            specialize_text_append(&types, specialize_text_str(&type));
        } else {
            specialize_text_append(&types, STR("?"));
        }
    }
    return specialize_store(specializer, specialize_text_str(&types), STR_EMPTY);
}

/**
 * Picks the procedure of the group `group` that `call` calls: of the ones that take its arguments,
 * the one that takes every argument at least as well as each of the others does, and one of them
 * better. `*member` is its definition, or `AST_NODE_INDEX_NONE` when the type of an argument is not
 * known yet. Returns false after it recorded an error.
 */
static bool specialize_group_resolve(Specializer *specializer, Ast_Node_Index call,
                                     Ast_Node_Index group, Ast_Node_Index *member) {
    Ast_Node const *nodes = specializer->nodes;
    Str name = nodes[call].payload.call.name;
    *member = AST_NODE_INDEX_NONE;

    Ast_Node_Index first = nodes[call].first_child;
    bool has_context = first != AST_NODE_INDEX_NONE && ast_argument_is_context(&nodes[first]);
    if (has_context) {
        first = nodes[first].next_sibling;
    }
    // The expressions of the arguments, in the order that they are written.
    Ast_Node_Index values[SPECIALIZE_GROUP_ARGUMENT_MAX];
    size_t argument_count = 0;
    for (Ast_Node_Index argument = first; argument != AST_NODE_INDEX_NONE;
         argument = nodes[argument].next_sibling) {
        if (argument_count < SPECIALIZE_GROUP_ARGUMENT_MAX) {
            values[argument_count] = specialize_argument_value(nodes, argument);
        }
        argument_count += 1;
    }

    Specialize_Candidate candidates[SPECIALIZE_GROUP_MEMBER_MAX];
    size_t candidate_count = 0;
    bool is_pending = false;
    Ast_Node_Index value = nodes[group].first_child;
    for (Ast_Node_Index entry = nodes[value].first_child; entry != AST_NODE_INDEX_NONE;
         entry = nodes[entry].next_sibling) {
        Ast_Node_Index definition = specializer->bindings[entry].target;
        Ast_Node_Index procedure = nodes[definition].first_child;
        if (ast_signature_takes_context(nodes, procedure) && not has_context) {
            continue;
        }

        Specialize_Substitution deduced = {0};
        if (ast_definition_is_polymorphic(nodes, definition) &&
            not specialize_parameters_collect(specializer, definition, &deduced)) {
            return false;
        }
        // A member takes the call when the arguments that it gives are for parameters and the
        // others have defaults, or it gives as many arguments as there are parameters.
        Specialize_Arrangement arrangement;
        Specialize_Arrange_Status arranged =
            specialize_arrange(specializer, call, procedure, &arrangement);
        if (arranged == SPECIALIZE_ARRANGE_LIMIT) {
            specializer->number = SPECIALIZE_GROUP_ARGUMENT_MAX;
            return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, name);
        }
        bool is_fitting = arranged == SPECIALIZE_ARRANGE_NEEDED ||
                          (arranged == SPECIALIZE_ARRANGE_PLAIN && not arrangement.has_names &&
                           arrangement.argument_count == arrangement.parameter_count);
        if (not is_fitting) {
            continue;
        }
        if (argument_count > SPECIALIZE_GROUP_ARGUMENT_MAX ||
            candidate_count == SPECIALIZE_GROUP_MEMBER_MAX) {
            specializer->number = argument_count > SPECIALIZE_GROUP_ARGUMENT_MAX
                                      ? SPECIALIZE_GROUP_ARGUMENT_MAX
                                      : SPECIALIZE_GROUP_MEMBER_MAX;
            return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, name);
        }

        Specialize_Candidate *candidate = &candidates[candidate_count];
        candidate->definition = definition;
        bool is_taken = true;
        // The typed arguments say what the type parameters are before the untyped constants do.
        for (int pass = 0; pass < 2 && is_taken; pass += 1) {
            for (size_t i = 0; i < argument_count && is_taken; i += 1) {
                Ast_Node_Index argument = values[i];
                Ast_Node_Index parameter = arrangement.parameters[arrangement.argument_of[i]];
                if (specialize_is_untyped(specializer->constants[argument]) == (pass == 1)) {
                    Specialize_Rank rank = SPECIALIZE_RANK_NONE;
                    if (not specialize_group_argument_rank(
                            specializer, call, argument, nodes[parameter].first_child, &deduced,
                            &rank)) {
                        return false;
                    }
                    is_pending = is_pending || rank == SPECIALIZE_RANK_PENDING;
                    is_taken = rank != SPECIALIZE_RANK_NONE;
                    candidate->ranks[i] = (uint8_t)rank;
                }
            }
        }
        if (is_taken) {
            candidate_count += 1;
        }
    }

    if (is_pending) {
        specialize_pend(specializer, SPECIALIZE_STATUS_PROCEDURE_GROUP_NO_MATCH, name);
        return true;
    }
    if (candidate_count == 0) {
        specializer->detail = specialize_group_argument_types(specializer, first);
        return specialize_fail(specializer, SPECIALIZE_STATUS_PROCEDURE_GROUP_NO_MATCH, name);
    }
    size_t best = 0;
    for (size_t i = 1; i < candidate_count; i += 1) {
        if (specialize_group_is_better(&candidates[i], &candidates[best], argument_count)) {
            best = i;
        }
    }
    for (size_t i = 0; i < candidate_count; i += 1) {
        if (i != best &&
            not specialize_group_is_better(&candidates[best], &candidates[i], argument_count)) {
            specializer->detail = specialize_group_argument_types(specializer, first);
            specializer->other = ast_definition_name(&nodes[candidates[best].definition]);
            specializer->target_text = ast_definition_name(&nodes[candidates[i].definition]);
            return specialize_fail(specializer, SPECIALIZE_STATUS_PROCEDURE_GROUP_AMBIGUOUS, name);
        }
    }
    *member = candidates[best].definition;
    return true;
}

/**
 * Gives `call` of a built-in procedure the procedure of `mu:map` that does it, when it is about a
 * map: the calls that a map literal is made of, see `parse_map_literal`, and `length_of` and
 * `destroy` of a map. The next round specializes the procedure like any other that is polymorphic.
 * Returns false after it recorded an error.
 */
static bool specialize_map_built_in(Specializer *specializer, Ast_Node_Index call) {
    Ast_Node const *nodes = specializer->nodes;
    Str name = nodes[call].payload.call.name;
    Ast_Node_Index first = nodes[call].first_child;

    Str procedure = STR_EMPTY;
    if (str_equals(name, STR("map"))) {
        // The types of a literal are checked here, so that the error is at the literal and not at
        // the procedure of the library that makes the map. A type parameter is checked in the
        // copies of the definition.
        Str key = nodes[first].payload.type_name.name;
        if (key.bytes[0] != '$' && not specialize_is_map_key(specializer, key)) {
            specializer->detail = key;
            return specialize_fail(specializer, SPECIALIZE_STATUS_MAP_KEY_TYPE_INVALID, key);
        }
        procedure = STR("mu.map_make");
    } else if (str_equals(name, STR("="))) {
        procedure = STR("mu.map_set");
    } else if (str_equals(name, STR("delete_key"))) {
        return specialize_map_delete(specializer, call);
    } else if (first != AST_NODE_INDEX_NONE && specialize_is_map(specializer, first)) {
        if (str_equals(name, STR("length_of"))) {
            procedure = STR("mu.map_length");
        } else if (str_equals(name, STR("destroy"))) {
            procedure = STR("mu.map_destroy");
        }
    }
    if (procedure.bytes == NULL) {
        return true;
    }
    // An error about the call points at what the source writes for it.
    Str stored = specialize_store(specializer, procedure, name);
    if (stored.bytes == NULL) {
        return false;
    }
    specializer->rewrites[call] = stored;
    specializer->change_count += 1;
    return true;
}

/**
 * Gives `call` of `delete_key` the procedure of `mu:map` that removes a key. In `delete_key(@m, k)`
 * the `@` is left out and the map itself is given, which refers to its entries, so it also works for
 * a map that has no address, such as a parameter, see `specialize_map_delete_link`. A pointer to a
 * map, such as `delete_key(pointer, k)`, is given as it is. Returns false after it recorded an
 * error.
 */
static bool specialize_map_delete(Specializer *specializer, Ast_Node_Index call) {
    Ast_Node const *nodes = specializer->nodes;
    Str name = nodes[call].payload.call.name;
    Ast_Node_Index first = nodes[call].first_child;
    if (first == AST_NODE_INDEX_NONE || nodes[first].next_sibling == AST_NODE_INDEX_NONE ||
        nodes[nodes[first].next_sibling].next_sibling != AST_NODE_INDEX_NONE) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_DELETE_KEY_INVALID, name);
    }

    Str procedure = STR_EMPTY;
    bool is_address = nodes[first].node_type == AST_NODE_TYPE_ADDRESS_OF;
    Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
    if (not specialize_expression_type(specializer, is_address ? nodes[first].first_child : first,
                                       0, &text)) {
        // Not known yet, and the error when it stays so.
        specialize_pend(specializer, SPECIALIZE_STATUS_DELETE_KEY_INVALID, name);
        return true;
    }
    Str type = specialize_text_str(&text);
    if (not is_address && type.length > 0 && type.bytes[0] == '^') {
        type = str_make(type.bytes + 1, type.length - 1);
        procedure = STR("mu.map_delete_key_at");
    } else if (is_address) {
        procedure = STR("mu.map_delete_key");
    }
    Specialize_Type_Tokens const tokens = specialize_type_tokenize(type);
    if (procedure.bytes == NULL || not tokens.is_valid || tokens.count == 0 ||
        tokens.tokens[0].kind != 'w' || not str_equals(tokens.tokens[0].text, STR("mu.Map"))) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_DELETE_KEY_INVALID, name);
    }

    Str stored = specialize_store(specializer, procedure, name);
    if (stored.bytes == NULL) {
        return false;
    }
    specializer->rewrites[call] = stored;
    specializer->change_count += 1;
    if (is_address) {
        specializer->marks[first] = specializer->round_generation;
    }
    return true;
}

/**
 * Makes the links of the copy of `call`, a `delete_key(@m, k)` whose `@` is left out: its arguments
 * are the map and the key.
 */
static void specialize_map_delete_link(Specializer *specializer, Ast_Node_Index call) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index address = nodes[call].first_child;
    Ast_Node *target = specializer->target;
    Ast_Node_Index copy = specializer->positions[call];
    Ast_Node_Index map = specializer->positions[nodes[address].first_child];
    Ast_Node_Index key = specializer->positions[nodes[address].next_sibling];

    target[copy].first_child = map;
    target[copy].last_child = key;
    target[map].next_sibling = key;
}

/**
 * Gives `subscript`, whose value is read, `procedure` of `mu:map`, which reads the value of a key,
 * when its base is a map: the node of the subscript becomes the call, whose arguments are the base
 * and the key. Returns false after it recorded an error.
 */
static bool specialize_map_read(Specializer *specializer, Ast_Node_Index subscript,
                                Str procedure) {
    Ast_Node const *node = &specializer->nodes[subscript];
    if (not specialize_is_map(specializer, node->first_child)) {
        return true;
    }
    Str stored = specialize_store(specializer, procedure, node->payload.subscript.bracket);
    if (stored.bytes == NULL) {
        return false;
    }
    specializer->rewrites[subscript] = stored;
    specializer->change_count += 1;
    return true;
}

/**
 * Gives `assignment`, whose target is a subscript, the procedure of `mu:map` that sets the value of
 * a key when the base of the subscript is a map: the assignment becomes a call statement and the
 * subscript the call, see `specialize_map_write_link`. The map is given by its address when it has
 * one, so that a map that has no table yet gets one. A compound assignment is an error. Returns
 * false after it recorded an error.
 */
static bool specialize_map_write(Specializer *specializer, Ast_Node_Index assignment) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index target = nodes[assignment].first_child;
    Ast_Node_Index base = nodes[target].first_child;
    if (not specialize_is_map(specializer, base)) {
        return true;
    }
    Str bracket = nodes[target].payload.subscript.bracket;
    if (nodes[assignment].node_type != AST_NODE_TYPE_ASSIGNMENT) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_MAP_COMPOUND_ASSIGNMENT, bracket);
    }
    Str procedure = specialize_has_address(specializer, base) ? STR("mu.map_set")
                                                              : STR("mu.map_put");
    Str stored = specialize_store(specializer, procedure, bracket);
    if (stored.bytes == NULL) {
        return false;
    }
    specializer->rewrites[target] = stored;
    specializer->change_count += 1;
    return true;
}

/**
 * Returns whether the value of `expression` is somewhere that `@` can take the address of: a
 * variable, what a pointer points to, and the fields and elements of those.
 */
static bool specialize_has_address(Specializer const *specializer, Ast_Node_Index expression) {
    Ast_Node const *nodes = specializer->nodes;
    // Every step goes to the base of an expression, so there are fewer steps than nodes.
    for (size_t step = 0; step < specializer->node_count; step += 1) {
        Ast_Node const *node = &nodes[expression];
        if (node->node_type == AST_NODE_TYPE_DEREFERENCE) {
            return true;
        }
        if (node->node_type == AST_NODE_TYPE_IDENTIFIER) {
            Semantic_Binding binding = specializer->bindings[expression];
            if (binding.kind == SEMANTIC_BINDING_KIND_NONE) {
                return false;
            }
            Ast_Node_Type type = nodes[binding.target].node_type;
            return type == AST_NODE_TYPE_VARIABLE_DEFINITION ||
                   type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION;
        }
        if (node->node_type != AST_NODE_TYPE_FIELD_ACCESS &&
            node->node_type != AST_NODE_TYPE_SUBSCRIPT) {
            return false;
        }
        // The field behind a pointer, and the element of a slice, have an address whatever the
        // pointer or the slice is.
        Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
        if (specialize_expression_type(specializer, node->first_child, 0, &text)) {
            Str type = specialize_text_str(&text);
            bool is_through = (type.length > 0 && type.bytes[0] == '^') ||
                              (type.length > 1 && type.bytes[0] == '[' && type.bytes[1] == ']');
            if (is_through) {
                return true;
            }
            // The value of a key of a map is a copy.
            if (node->node_type == AST_NODE_TYPE_SUBSCRIPT &&
                specialize_is_map(specializer, node->first_child)) {
                return false;
            }
        }
        expression = node->first_child;
    }
    return false;
}

/**
 * Makes the links of the copy of an assignment of the value of a key of a map, `m[k] = v`, which is
 * the statement of the call of a procedure of `mu:map` with the map, the key and the value as its
 * arguments: `assignment` of the tree of the round is copied as the statement, its subscript as the
 * call, and with the procedure that takes the address of the map the node after the call is the
 * address. The nodes of the map and the key were made before the one of the subscript, as the
 * parser makes them, and it is the links that say the order of the arguments.
 */
static void specialize_map_write_link(Specializer *specializer, Ast_Node_Index assignment) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index subscript = nodes[assignment].first_child;
    Ast_Node *target = specializer->target;
    Ast_Node_Index statement = specializer->positions[assignment];
    Ast_Node_Index call = specializer->positions[subscript];
    Ast_Node_Index map = specializer->positions[nodes[subscript].first_child];
    Ast_Node_Index key = specializer->positions[nodes[subscript].last_child];
    Ast_Node_Index value = specializer->positions[nodes[assignment].last_child];
    bool is_address = specialize_takes_address(target[call].payload.call.name);

    Ast_Node_Index first = map;
    if (is_address) {
        first = call + 1;
        target[first].first_child = map;
        target[first].last_child = map;
        target[map].next_sibling = AST_NODE_INDEX_NONE;
    }
    target[statement].first_child = call;
    target[statement].last_child = call;
    target[call].next_sibling = AST_NODE_INDEX_NONE;
    target[call].first_child = first;
    target[call].last_child = value;
    target[first].next_sibling = key;
    target[key].next_sibling = value;
    target[value].next_sibling = AST_NODE_INDEX_NONE;
}

/**
 * Returns the dimension of the vector that the value of `expression` is, or 0 when it is none, or
 * its type is not known yet.
 */
static size_t specialize_vector_dimension(Specializer const *specializer,
                                          Ast_Node_Index expression) {
    Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
    if (not specialize_expression_type(specializer, expression, 0, &text)) {
        return 0;
    }
    return ast_vector_dimension(specialize_text_str(&text));
}

/**
 * Returns the name of the procedure of `mu:vector` that does `operation`, such as `get`, with the
 * vectors of `dimension` components: `mu.vec3_get`.
 */
static Str specialize_vector_procedure(size_t dimension, char const *operation) {
    static struct {
        char const *operation;
        char const *names[AST_VECTOR_DIMENSION_MAX - AST_VECTOR_DIMENSION_MIN + 1];
    } const PROCEDURES[] = {
        {"get", {"mu.vec2_get", "mu.vec3_get", "mu.vec4_get"}},
        {"set", {"mu.vec2_set", "mu.vec3_set", "mu.vec4_set"}},
        {"add", {"mu.vec2_add", "mu.vec3_add", "mu.vec4_add"}},
        {"add_assign", {"mu.vec2_add_assign", "mu.vec3_add_assign", "mu.vec4_add_assign"}},
        {"subtract", {"mu.vec2_subtract", "mu.vec3_subtract", "mu.vec4_subtract"}},
        {"subtract_assign", {"mu.vec2_subtract_assign", "mu.vec3_subtract_assign", "mu.vec4_subtract_assign"}},
        {"multiply", {"mu.vec2_multiply", "mu.vec3_multiply", "mu.vec4_multiply"}},
        {"multiply_assign", {"mu.vec2_multiply_assign", "mu.vec3_multiply_assign", "mu.vec4_multiply_assign"}},
        {"divide", {"mu.vec2_divide", "mu.vec3_divide", "mu.vec4_divide"}},
        {"divide_assign", {"mu.vec2_divide_assign", "mu.vec3_divide_assign", "mu.vec4_divide_assign"}},
        {"scale", {"mu.vec2_scale", "mu.vec3_scale", "mu.vec4_scale"}},
        {"scaled", {"mu.vec2_scaled", "mu.vec3_scaled", "mu.vec4_scaled"}},
        {"scale_assign", {"mu.vec2_scale_assign", "mu.vec3_scale_assign", "mu.vec4_scale_assign"}},
        {"scale_u64", {"mu.vec2_scale_u64", "mu.vec3_scale_u64", "mu.vec4_scale_u64"}},
        {"scaled_u64", {"mu.vec2_scaled_u64", "mu.vec3_scaled_u64", "mu.vec4_scaled_u64"}},
        {"scale_assign_u64", {"mu.vec2_scale_assign_u64", "mu.vec3_scale_assign_u64", "mu.vec4_scale_assign_u64"}},
        {"shrink", {"mu.vec2_shrink", "mu.vec3_shrink", "mu.vec4_shrink"}},
        {"shrink_assign", {"mu.vec2_shrink_assign", "mu.vec3_shrink_assign", "mu.vec4_shrink_assign"}},
        {"shrink_u64", {"mu.vec2_shrink_u64", "mu.vec3_shrink_u64", "mu.vec4_shrink_u64"}},
        {"shrink_assign_u64", {"mu.vec2_shrink_assign_u64", "mu.vec3_shrink_assign_u64", "mu.vec4_shrink_assign_u64"}},
    };

    assert(dimension >= AST_VECTOR_DIMENSION_MIN && dimension <= AST_VECTOR_DIMENSION_MAX);
    for (size_t i = 0; i < sizeof(PROCEDURES) / sizeof(PROCEDURES[0]); i += 1) {
        if (strcmp(PROCEDURES[i].operation, operation) == 0) {
            char const *name = PROCEDURES[i].names[dimension - AST_VECTOR_DIMENSION_MIN];
            return str_make(name, strlen(name));
        }
    }
    assert(false);
    return STR_EMPTY;
}

/**
 * Makes `subscript` of a vector of `dimension` components the field of its component when its index
 * is known when the program is compiled, and leaves it when it is not, in which case `*is_field` is
 * false. An index that the vector has no component at is an error. Returns false after it recorded
 * an error.
 */
static bool specialize_vector_field(Specializer *specializer, Ast_Node_Index subscript,
                                    size_t dimension, bool *is_field) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index index = nodes[subscript].last_child;
    Constant_Value constant = specializer->constants[index];
    *is_field = false;
    if (constant.status != CONSTANT_STATUS_OK ||
        (constant.type != CONSTANT_TYPE_INT && constant.type != CONSTANT_TYPE_UNTYPED_INTEGER)) {
        return true;
    }
    if (constant.integer < 0 || constant.integer >= (int64_t)dimension) {
        specializer->number = (int64_t)dimension;
        return specialize_fail(specializer, SPECIALIZE_STATUS_VECTOR_INDEX_OUT_OF_RANGE,
                               nodes[subscript].payload.subscript.bracket);
    }
    // The name of the field is written after a dot, which tells it from the name of a procedure.
    static char const *const FIELDS[] = {".x", ".y", ".z", ".w"};
    specializer->rewrites[subscript] = str_make(FIELDS[constant.integer], 2);
    specializer->change_count += 1;
    // The index, which a field has none of, is left out, with what is under it.
    Ast_Node_Index last = index;
    for (size_t depth = 0; depth < specializer->node_count &&
                           nodes[last].last_child != AST_NODE_INDEX_NONE;
         depth += 1) {
        last = nodes[last].last_child;
    }
    for (Ast_Node_Index dropped = index; dropped <= last; dropped += 1) {
        specializer->marks[dropped] = specializer->round_generation;
    }
    *is_field = true;
    return true;
}

/**
 * Makes `subscript`, whose base is a vector of `dimension` components and whose value is read, the
 * field of the component, or the call that picks it when the program runs. Returns false after it
 * recorded an error.
 */
static bool specialize_vector_read(Specializer *specializer, Ast_Node_Index subscript,
                                   size_t dimension) {
    bool is_field = false;
    if (not specialize_vector_field(specializer, subscript, dimension, &is_field)) {
        return false;
    }
    if (is_field) {
        return true;
    }
    Str stored = specialize_store(specializer, specialize_vector_procedure(dimension, "get"),
                                  specializer->nodes[subscript].payload.subscript.bracket);
    if (stored.bytes == NULL) {
        return false;
    }
    specializer->rewrites[subscript] = stored;
    specializer->change_count += 1;
    return true;
}

/**
 * Like `specialize_vector_read`, for the target of `assignment`. A component that is picked when
 * the program runs is set by a call, which `specialize_map_write_link` makes the statement, as it
 * does for the value of a key of a map, and it has no compound assignment.
 */
static bool specialize_vector_write(Specializer *specializer, Ast_Node_Index assignment,
                                    size_t dimension) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index target = nodes[assignment].first_child;
    bool is_field = false;
    if (not specialize_vector_field(specializer, target, dimension, &is_field)) {
        return false;
    }
    if (is_field) {
        return true;
    }
    Str bracket = nodes[target].payload.subscript.bracket;
    if (nodes[assignment].node_type != AST_NODE_TYPE_ASSIGNMENT) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_VECTOR_COMPOUND_ASSIGNMENT, bracket);
    }
    Str stored =
        specialize_store(specializer, specialize_vector_procedure(dimension, "set"), bracket);
    if (stored.bytes == NULL) {
        return false;
    }
    specializer->rewrites[target] = stored;
    specializer->change_count += 1;
    return true;
}

/**
 * Returns whether the value of `expression` is a number that a vector can be multiplied by: an
 * integer or a float. A `U64` is told apart, because it is not cast to a float.
 */
static Specialize_Scalar specialize_scalar(Specializer const *specializer,
                                           Ast_Node_Index expression) {
    static char const *const NUMBERS[] = {
        "Int", "I8",  "I16",   "I32",   "I64",    "U8",      "U16",
        "U32", "F32", "F64",   "C_Int", "C_UInt", "C_Float", "C_Double",
    };
    Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
    if (not specialize_expression_type(specializer, expression, 0, &text)) {
        return SPECIALIZE_SCALAR_NONE;
    }
    Str type = specialize_text_str(&text);
    if (str_equals(type, STR("U64"))) {
        return SPECIALIZE_SCALAR_U64;
    }
    for (size_t i = 0; i < sizeof(NUMBERS) / sizeof(NUMBERS[0]); i += 1) {
        if (str_equals(type, str_make(NUMBERS[i], strlen(NUMBERS[i])))) {
            return SPECIALIZE_SCALAR_NUMBER;
        }
    }
    return SPECIALIZE_SCALAR_NONE;
}

/**
 * Returns the operation of `mu:vector` of the operator `node_type` or of its compound assignment,
 * `add` for `+` and `add_assign` for `+=`, or NULL when vectors do not have it.
 */
static char const *specialize_vector_operation(Ast_Node_Type node_type) {
    switch (node_type) {
    case AST_NODE_TYPE_ADDITION:
        return "add";
    case AST_NODE_TYPE_ADDITION_ASSIGNMENT:
        return "add_assign";
    case AST_NODE_TYPE_SUBTRACTION:
        return "subtract";
    case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
        return "subtract_assign";
    case AST_NODE_TYPE_MULTIPLICATION:
        return "multiply";
    case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
        return "multiply_assign";
    case AST_NODE_TYPE_DIVISION:
        return "divide";
    case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
        return "divide_assign";
    default:
        return NULL;
    }
}

/**
 * Makes `node`, an operator or a compound assignment of two vectors of `dimension` components, the
 * call of the procedure that does `operation`. Returns false after it recorded an error.
 */
static bool specialize_vector_operator(Specializer *specializer, Ast_Node_Index node,
                                       size_t dimension, char const *operation) {
    Str procedure = specialize_vector_procedure(dimension, operation);
    specializer->rewrites[node] = specialize_store(specializer, procedure, procedure);
    if (specializer->rewrites[node].bytes == NULL) {
        return false;
    }
    specializer->change_count += 1;
    return true;
}

/**
 * Makes the links of the copy of a compound assignment of vectors, `v += w`, which is the statement
 * of the call of a procedure with the address of `v` and with `w`. The copy made the nodes of the
 * call and of the address right after the one of the statement.
 */
static void specialize_vector_assignment_link(Specializer *specializer,
                                              Ast_Node_Index assignment) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node *target = specializer->target;
    Ast_Node_Index statement = specializer->positions[assignment];
    Ast_Node_Index call = statement + 1;
    Ast_Node_Index assigned = specializer->positions[nodes[assignment].first_child];
    Ast_Node_Index address = assigned + 1;
    Ast_Node_Index value = specializer->positions[nodes[assignment].last_child];

    target[statement].first_child = call;
    target[statement].last_child = call;
    target[call].next_sibling = AST_NODE_INDEX_NONE;
    target[call].first_child = address;
    target[call].last_child = value;
    target[address].first_child = assigned;
    target[address].last_child = assigned;
    target[address].next_sibling = value;
    target[assigned].next_sibling = AST_NODE_INDEX_NONE;
    target[value].next_sibling = AST_NODE_INDEX_NONE;
}

/**
 * Returns whether the call that an assignment or a subscript became, whose procedure is `name`, is
 * given the address of its first argument, which the copy makes a node for.
 */
static bool specialize_takes_address(Str name) {
    if (str_equals(name, STR("mu.map_set"))) {
        return true;
    }
    for (size_t dimension = AST_VECTOR_DIMENSION_MIN; dimension <= AST_VECTOR_DIMENSION_MAX;
         dimension += 1) {
        if (str_equals(name, specialize_vector_procedure(dimension, "set"))) {
            return true;
        }
    }
    return false;
}

/**
 * Returns whether the value of `expression` is a map.
 */
static bool specialize_is_map(Specializer const *specializer, Ast_Node_Index expression) {
    Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
    if (not specialize_expression_type(specializer, expression, 0, &text)) {
        return false;
    }
    Specialize_Type_Tokens const tokens = specialize_type_tokenize(specialize_text_str(&text));
    return tokens.is_valid && tokens.count > 0 && tokens.tokens[0].kind == 'w' &&
           str_equals(tokens.tokens[0].text, STR("mu.Map"));
}

/**
 * Returns whether `key`, the name of a type, can be the type of the keys of a map: a string, an
 * integer, a character, a truth value or an enum, which are compared with `==` and hashed.
 */
static bool specialize_is_map_key(Specializer const *specializer, Str key) {
    char const *const names[] = {"Str", "Int",   "I8",    "I16",   "I32",    "I64",   "U8",
                                 "U16", "U32",   "U64",   "Byte",  "Bool",   "Rune",  "C_Int",
                                 "C_UInt",       "C_Bool"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i += 1) {
        if (str_equals(key, str_make(names[i], strlen(names[i])))) {
            return true;
        }
    }
    Ast_Node_Index definition = specialize_definition_find(specializer, key);
    return definition != AST_NODE_INDEX_NONE &&
           specializer->nodes[specializer->nodes[definition].first_child].node_type ==
               AST_NODE_TYPE_ENUM_TYPE;
}

/**
 * Collects the type parameters of the polymorphic definition `definition` in `substitution`, in the
 * order that they are declared: the parameters `$T: type_id`, and each name with `$` before it in
 * the type of a parameter, of a procedure, and the type parameters of a struct. Returns false after
 * it recorded an error, which is a type parameter that is declared twice, or more of them than
 * there is room for.
 */
static bool specialize_parameters_collect(Specializer *specializer, Ast_Node_Index definition,
                                          Specialize_Substitution *substitution) {
    Ast_Node const *nodes = specializer->nodes;
    assert(ast_definition_is_polymorphic(nodes, definition));

    substitution->count = 0;
    Ast_Node_Index value = nodes[definition].first_child;
    Ast_Node_Index parameter = nodes[value].first_child;
    if (nodes[value].node_type == AST_NODE_TYPE_STRUCT_TYPE) {
        parameter = nodes[value].next_sibling;
    }
    for (; parameter != AST_NODE_INDEX_NONE &&
           nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER;
         parameter = nodes[parameter].next_sibling) {
        // The names that the parameter declares: its own, or the ones with `$` in its type.
        Str declared[SPECIALIZE_TYPE_PARAMETER_MAX];
        size_t declared_count = 0;
        if (ast_parameter_is_type(nodes, parameter)) {
            declared[0] = nodes[parameter].payload.parameter.name;
            declared_count = 1;
        } else {
            // The type is carets and brackets down to a name, whose text has the names with `$`,
            // also in its type arguments, and which views the source, so the names do too.
            Ast_Node_Index name_node = nodes[parameter].first_child;
            for (size_t depth = 0;
                 depth < AST_BLOCK_DEPTH_MAX && name_node != AST_NODE_INDEX_NONE &&
                 (nodes[name_node].node_type == AST_NODE_TYPE_POINTER_TYPE ||
                  nodes[name_node].node_type == AST_NODE_TYPE_ARRAY_TYPE);
                 depth += 1) {
                name_node = nodes[name_node].first_child;
            }
            Specialize_Type_Tokens tokens = {.count = 0, .is_valid = false};
            if (name_node != AST_NODE_INDEX_NONE &&
                nodes[name_node].node_type == AST_NODE_TYPE_TYPE_NAME) {
                tokens = specialize_type_tokenize(nodes[name_node].payload.type_name.name);
            }
            for (size_t i = 0; tokens.is_valid && i < tokens.count; i += 1) {
                Str word = tokens.tokens[i].text;
                if (tokens.tokens[i].kind != 'w' || word.bytes[0] != '$') {
                    continue;
                }
                if (declared_count == SPECIALIZE_TYPE_PARAMETER_MAX) {
                    specializer->number = SPECIALIZE_TYPE_PARAMETER_MAX;
                    return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, word);
                }
                declared[declared_count] = str_make(word.bytes + 1, word.length - 1);
                declared_count += 1;
            }
        }
        for (size_t i = 0; i < declared_count; i += 1) {
            for (size_t j = 0; j < substitution->count; j += 1) {
                if (str_equals(substitution->names[j], declared[i])) {
                    return specialize_fail(specializer,
                                           SPECIALIZE_STATUS_TYPE_PARAMETER_DUPLICATE,
                                           declared[i]);
                }
            }
            if (substitution->count == SPECIALIZE_TYPE_PARAMETER_MAX) {
                specializer->number = SPECIALIZE_TYPE_PARAMETER_MAX;
                return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, declared[i]);
            }
            substitution->names[substitution->count] = declared[i];
            substitution->arguments[substitution->count] = STR_EMPTY;
            substitution->count += 1;
        }
    }
    return true;
}

/**
 * Deduces the types that `call` gives the type parameters of the polymorphic procedure that
 * `definition` defines, in `deduced`, which gets the names of the type parameters and their types,
 * as canonical texts. A call that gives every parameter, the ones that are types too, has
 * `*is_explicit` set, and those types are its arguments. The types of the other arguments are
 * matched with the types of their parameters, first the ones whose type is known, and then the
 * untyped constants, which only say the type of a type parameter that nothing else said, because
 * they can become several, and a rune that is known when the program is compiled is one of them,
 * because a `Byte` parameter is given it as the byte that it is. Returns what came of it: an error
 * is recorded when it failed.
 */
static Specialize_Deduction specialize_call_deduce(Specializer *specializer, Ast_Node_Index call,
                                                   Ast_Node_Index definition,
                                                   Specialize_Substitution *deduced,
                                                   bool *is_explicit) {
    Ast_Node const *nodes = specializer->nodes;
    Str name = nodes[call].payload.call.name;
    Ast_Node_Index procedure = nodes[definition].first_child;
    assert(nodes[procedure].node_type == AST_NODE_TYPE_PROCEDURE);

    if (not specialize_parameters_collect(specializer, definition, deduced)) {
        return SPECIALIZE_DEDUCTION_FAILED;
    }

    size_t parameter_count = 0;
    size_t value_count = 0;
    for (Ast_Node_Index parameter = nodes[procedure].first_child;
         parameter != AST_NODE_INDEX_NONE &&
         nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER;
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
    *is_explicit = parameter_count != value_count && argument_count == parameter_count;
    if (not *is_explicit && argument_count != value_count) {
        specialize_call_note(specializer, call, definition, &specializer->call);
        (void)specialize_fail(specializer, SPECIALIZE_STATUS_ARGUMENT_COUNT_MISMATCH, name);
        return SPECIALIZE_DEDUCTION_FAILED;
    }

    // The two passes: the arguments whose type is known, and the untyped constants.
    bool is_pending = false;
    for (int pass = 0; pass < 2; pass += 1) {
        bool is_untyped_pass = pass == 1;
        // An untyped constant must not say a type that an argument whose type is not known yet may
        // say otherwise, as `7` does of the key of a map of `U8` whose type is the result of a call.
        bool is_unbound = false;
        for (size_t i = 0; i < deduced->count; i += 1) {
            is_unbound = is_unbound || deduced->arguments[i].bytes == NULL;
        }
        if (is_untyped_pass && is_pending && is_unbound && not specializer->is_guessing) {
            break;
        }
        Ast_Node_Index parameter = nodes[procedure].first_child;
        Ast_Node_Index argument = nodes[call].first_child;
        for (size_t i = 0; i < parameter_count; i += 1) {
            assert(parameter != AST_NODE_INDEX_NONE);
            bool is_type = ast_parameter_is_type(nodes, parameter);
            if (is_type && not *is_explicit) {
                parameter = nodes[parameter].next_sibling;
                continue;
            }
            assert(argument != AST_NODE_INDEX_NONE);
            Constant_Value constant = specializer->constants[argument];
            bool is_untyped = constant.status == CONSTANT_STATUS_OK &&
                              (constant.type == CONSTANT_TYPE_UNTYPED_BOOL ||
                               constant.type == CONSTANT_TYPE_UNTYPED_FLOAT ||
                               constant.type == CONSTANT_TYPE_UNTYPED_INTEGER ||
                               constant.type == CONSTANT_TYPE_UNTYPED_RUNE ||
                               constant.type == CONSTANT_TYPE_UNTYPED_STRING ||
                               constant.type == CONSTANT_TYPE_RUNE);
            if (is_type && not is_untyped_pass) {
                // The type that is given is the argument itself.
                Specialize_Type_Text given = {.length = 0, .is_overflowed = false};
                if (not specialize_type_node_text(nodes, argument, &given)) {
                    (void)specialize_fail(specializer, SPECIALIZE_STATUS_ARGUMENT_TYPE_MISMATCH,
                                          name);
                    return SPECIALIZE_DEDUCTION_FAILED;
                }
                bool is_matched = false;
                Str pattern = nodes[parameter].payload.parameter.name;
                if (not specialize_type_match(specializer, pattern, specialize_text_str(&given),
                                              deduced, false, false, call,
                                              &is_matched)) {
                    return SPECIALIZE_DEDUCTION_FAILED;
                }
                assert(is_matched);
            } else if (not is_type && is_untyped == is_untyped_pass) {
                // Only the type of a parameter that has a type parameter in it says anything about
                // the types, and the type of any other argument is checked by the target, which
                // also knows what an untyped constant becomes there.
                Specialize_Type_Text pattern = {.length = 0, .is_overflowed = false};
                bool has_pattern = specialize_type_node_text(nodes, nodes[parameter].first_child,
                                                             &pattern) &&
                                   specialize_has_parameter(specialize_text_str(&pattern),
                                                            deduced);
                Specialize_Type_Text actual = {.length = 0, .is_overflowed = false};
                if (has_pattern && not specialize_expression_type(specializer, argument, 0,
                                                                  &actual)) {
                    is_pending = true;
                } else if (has_pattern) {
                    bool is_matched = false;
                    if (not specialize_type_match(specializer, specialize_text_str(&pattern),
                                                  specialize_text_str(&actual), deduced,
                                                  is_untyped, false, call, &is_matched)) {
                        return SPECIALIZE_DEDUCTION_FAILED;
                    }
                    if (not is_matched) {
                        (void)specialize_fail(specializer,
                                              SPECIALIZE_STATUS_ARGUMENT_TYPE_MISMATCH, name);
                        return SPECIALIZE_DEDUCTION_FAILED;
                    }
                }
            }
            argument = nodes[argument].next_sibling;
            parameter = nodes[parameter].next_sibling;
        }
    }

    for (size_t i = 0; i < deduced->count; i += 1) {
        if (deduced->arguments[i].bytes == NULL) {
            if (is_pending) {
                if (specializer->pending_count == 0) {
                    specializer->pending_parameter = deduced->names[i];
                }
                return SPECIALIZE_DEDUCTION_PENDING;
            }
            specializer->detail = deduced->names[i];
            (void)specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_PARAMETER_UNDEDUCED, name);
            return SPECIALIZE_DEDUCTION_FAILED;
        }
    }
    return SPECIALIZE_DEDUCTION_DONE;
}

/**
 * Matches the type `actual` with `pattern`, the type of a parameter, in which a name that is a type
 * parameter of `deduced`, with or without `$`, stands for any one type, and gives the type
 * parameter that type in `deduced`. Everything else must be the same. `*is_matched` says whether
 * the types match. A type parameter that has a type already must be given the same, or the call
 * gives it two, which is an error, except for `is_untyped`, an untyped constant, which only gives a
 * type to a type parameter that has none, and for `is_trial`, when the types only do not match. Returns false after it recorded an error.
 */
static bool specialize_type_match(Specializer *specializer, Str pattern, Str actual,
                                  Specialize_Substitution *deduced, bool is_untyped,
                                  bool is_trial, Ast_Node_Index call, bool *is_matched) {
    Specialize_Type_Tokens const pattern_tokens = specialize_type_tokenize(pattern);
    Specialize_Type_Tokens const actual_tokens = specialize_type_tokenize(actual);
    *is_matched = false;
    if (not pattern_tokens.is_valid || not actual_tokens.is_valid) {
        return true;
    }

    size_t j = 0;
    for (size_t i = 0; i < pattern_tokens.count; i += 1) {
        Specialize_Type_Token token = pattern_tokens.tokens[i];
        size_t parameter = deduced->count;
        if (token.kind == 'w') {
            Str word = token.text;
            if (word.bytes[0] == '$') {
                word = str_make(word.bytes + 1, word.length - 1);
            }
            for (size_t k = 0; k < deduced->count; k += 1) {
                if (str_equals(deduced->names[k], word)) {
                    parameter = k;
                }
            }
        }
        if (parameter < deduced->count) {
            // The type parameter is as much of the actual type as one type is.
            size_t end = specialize_type_extent(&actual_tokens, j);
            if (end == 0) {
                return true;
            }
            Specialize_Type_Text canonical = specialize_canonical(&actual_tokens, j, end);
            Str given = specialize_text_str(&canonical);
            Str *bound = &deduced->arguments[parameter];
            if (bound->bytes == NULL) {
                *bound = specialize_store(specializer, given, STR_EMPTY);
                if (bound->bytes == NULL) {
                    return false;
                }
            } else if (not str_equals(*bound, given) && not is_untyped) {
                // A procedure of a group that is only tried does not take the arguments.
                if (is_trial) {
                    return true;
                }
                specializer->detail = deduced->names[parameter];
                specializer->other = *bound;
                specializer->target_text = specialize_store(specializer, given, STR_EMPTY);
                return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_PARAMETER_CONFLICT,
                                       specializer->nodes[call].payload.call.name);
            }
            j = end;
            continue;
        }
        // An array, and a dynamic array, is given where an array slice is wanted, as a slice of all
        // of its elements, so `[]` matches brackets with a length between them.
        bool is_slice_of_array = token.kind == '[' && i + 1 < pattern_tokens.count &&
                                 pattern_tokens.tokens[i + 1].kind == ']' &&
                                 j + 2 < actual_tokens.count &&
                                 actual_tokens.tokens[j].kind == '[' &&
                                 actual_tokens.tokens[j + 1].kind == 'w' &&
                                 actual_tokens.tokens[j + 2].kind == ']';
        if (is_slice_of_array) {
            i += 1;
            j += 3;
            continue;
        }
        if (j >= actual_tokens.count || actual_tokens.tokens[j].kind != token.kind ||
            (token.kind == 'w' && not str_equals(actual_tokens.tokens[j].text, token.text))) {
            return true;
        }
        j += 1;
    }
    *is_matched = j == actual_tokens.count;
    return true;
}

/**
 * Returns whether the text of a type, `text`, has a word that is a type parameter of
 * `substitution`, with or without `$`.
 */
static bool specialize_has_parameter(Str text, Specialize_Substitution const *substitution) {
    Specialize_Type_Tokens const tokens = specialize_type_tokenize(text);
    for (size_t i = 0; tokens.is_valid && i < tokens.count; i += 1) {
        Str word = tokens.tokens[i].text;
        if (tokens.tokens[i].kind != 'w') {
            continue;
        }
        if (word.bytes[0] == '$') {
            word = str_make(word.bytes + 1, word.length - 1);
        }
        for (size_t k = 0; k < substitution->count; k += 1) {
            if (str_equals(substitution->names[k], word)) {
                return true;
            }
        }
    }
    return false;
}

/**
 * Returns the index after the last token of the type that starts at the token `start` of
 * `tokens`: the carets and brackets before it, its name, and the type arguments after the name
 * with their parentheses. Returns 0 when no type starts there.
 */
static size_t specialize_type_extent(Specialize_Type_Tokens const *tokens, size_t start) {
    size_t index = start;
    // Every step consumes a token, so there are fewer steps than tokens.
    for (size_t step = 0; step < SPECIALIZE_TYPE_TOKEN_MAX && index < tokens->count; step += 1) {
        char kind = tokens->tokens[index].kind;
        if (kind == '^') {
            index += 1;
        } else if (kind == '[') {
            index += 1;
            if (index < tokens->count && tokens->tokens[index].kind == 'w') {
                index += 1;
            }
            if (index >= tokens->count || tokens->tokens[index].kind != ']') {
                return 0;
            }
            index += 1;
        } else {
            break;
        }
    }
    if (index >= tokens->count || tokens->tokens[index].kind != 'w') {
        return 0;
    }
    index += 1;
    if (index < tokens->count && tokens->tokens[index].kind == '(') {
        size_t depth = 0;
        for (; index < tokens->count; index += 1) {
            if (tokens->tokens[index].kind == '(') {
                depth += 1;
            } else if (tokens->tokens[index].kind == ')') {
                depth -= 1;
                if (depth == 0) {
                    return index + 1;
                }
            }
        }
        return 0;
    }
    return index;
}

/**
 * Makes the text of a type, `text`, canonical, so that two texts of one type are the same text:
 * no spaces, except one after each comma. Every word that is followed by type arguments must be a
 * polymorphic struct with as many type parameters, and the copy of it for the canonical types is
 * requested, and every other word must not be a polymorphic struct, which has no type without its
 * type arguments. A name with `$` before it declares a type parameter, which is only done in the
 * type of a parameter of a procedure, and a polymorphic definition is not read here. Sets
 * `*canonical` to the canonical text, which is `text` when it is canonical already, and otherwise a
 * text of the specialization. Returns false after it recorded an error.
 */
static bool specialize_type_text_process(Specializer *specializer, Str text, Str *canonical) {
    Specialize_Type_Tokens const tokens = specialize_type_tokenize(text);
    *canonical = text;
    // A text that is no type, such as the word `proc` of a procedure type that returns nothing,
    // is left to what reads it.
    if (not tokens.is_valid) {
        return true;
    }
    // Only a text that has type arguments is made canonical, so that a program whose types have
    // none is the tree that it is, with every text a view of its source.
    bool has_instantiation = false;
    for (size_t i = 0; i < tokens.count; i += 1) {
        Specialize_Type_Token token = tokens.tokens[i];
        if (token.kind != 'w') {
            continue;
        }
        if (token.text.bytes[0] == '$') {
            return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_PARAMETER_MISPLACED,
                                   token.text);
        }
        bool has_arguments = i + 1 < tokens.count && tokens.tokens[i + 1].kind == '(';
        has_instantiation = has_instantiation || has_arguments;
        Ast_Node_Index definition = specialize_definition_find(specializer, token.text);
        bool is_polymorphic_struct =
            definition != AST_NODE_INDEX_NONE &&
            ast_definition_is_polymorphic(specializer->nodes, definition) &&
            specializer->nodes[specializer->nodes[definition].first_child].node_type ==
                AST_NODE_TYPE_STRUCT_TYPE;
        if (not has_arguments && not is_polymorphic_struct) {
            continue;
        }
        // The text from the name to the `)` of its arguments is the subject of an error about it.
        size_t end = specialize_type_extent(&tokens, i);
        Str subject = token.text;
        if (tokens.has_map) {
            // Some of the tokens are not views of the text, which is the subject as a whole.
            subject = text;
        } else if (end > i) {
            Str last = tokens.tokens[end - 1].text;
            subject = str_make(token.text.bytes,
                               (size_t)(last.bytes + last.length - token.text.bytes));
        }
        if (has_arguments && not is_polymorphic_struct) {
            return specialize_fail(specializer, SPECIALIZE_STATUS_STRUCT_NOT_POLYMORPHIC,
                                   subject);
        }
        Specialize_Substitution parameters = {0};
        if (not specialize_parameters_collect(specializer, definition, &parameters)) {
            return false;
        }
        // The arguments are the types between the parentheses, which are counted at the depth of
        // the parentheses of the name.
        size_t argument_count = 0;
        if (has_arguments && end > i + 2) {
            argument_count = 1;
            size_t depth = 0;
            for (size_t k = i + 1; k < end; k += 1) {
                char kind = tokens.tokens[k].kind;
                if (kind == '(') {
                    depth += 1;
                } else if (kind == ')') {
                    depth -= 1;
                } else if (kind == ',' && depth == 1) {
                    argument_count += 1;
                }
            }
        }
        if (argument_count != parameters.count) {
            specializer->number = (int64_t)parameters.count;
            return specialize_fail(specializer,
                                   SPECIALIZE_STATUS_STRUCT_TYPE_ARGUMENT_COUNT_MISMATCH, subject);
        }
        if (str_equals(token.text, STR("mu.Map")) && i + 2 < tokens.count &&
            not specialize_is_map_key(specializer, tokens.tokens[i + 2].text)) {
            specializer->detail =
                specialize_store(specializer, tokens.tokens[i + 2].text, text);
            return specialize_fail(specializer, SPECIALIZE_STATUS_MAP_KEY_TYPE_INVALID, subject);
        }
        // The arguments are between the parentheses after the name, up to the last token.
        Specialize_Type_Text arguments = specialize_canonical(&tokens, i + 2, end - 1);
        if (arguments.is_overflowed) {
            specializer->number = SPECIALIZE_TYPE_TEXT_SIZE_BYTES;
            return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, subject);
        }
        Str name = STR_EMPTY;
        if (not specialize_request(specializer, definition, specialize_text_str(&arguments),
                                   subject, &name)) {
            return false;
        }
    }

    if (not has_instantiation) {
        return true;
    }
    Specialize_Type_Text text_canonical = specialize_canonical(&tokens, 0, tokens.count);
    if (text_canonical.is_overflowed) {
        specializer->number = SPECIALIZE_TYPE_TEXT_SIZE_BYTES;
        return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, text);
    }
    Str made = specialize_text_str(&text_canonical);
    if (not str_equals(made, text)) {
        // It is stored with the text that it is made of, which an error about it points at.
        *canonical = specialize_store(specializer, made, text);
        if (canonical->bytes == NULL) {
            return false;
        }
    }
    return true;
}

/**
 * Requests the copy of the polymorphic definition `generic` of the tree of the round for the types
 * `arguments`, which is stored with a new request, and sets `*name` to the name of the copy. A copy that
 * was requested before, also in an earlier round, is the same copy. `source` is what an error about
 * it points at. Returns false after it recorded an error.
 */
static bool specialize_request(Specializer *specializer, Ast_Node_Index generic, Str arguments,
                               Str source, Str *name) {
    Ast_Node_Index origin = specialize_origin(specializer, generic);
    for (size_t i = 0; i < specializer->request_count; i += 1) {
        Specialize_Request const *request = &specializer->requests[i];
        if (request->generic == origin && str_equals(request->arguments, arguments)) {
            *name = request->name;
            return true;
        }
    }
    Str generic_name = ast_definition_name(&specializer->nodes[generic]);
    if (specializer->request_count == SPECIALIZE_REQUEST_MAX) {
        specializer->number = SPECIALIZE_REQUEST_MAX;
        return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, generic_name);
    }
    Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
    specialize_text_append(&text, generic_name);
    specialize_text_append(&text, STR("("));
    specialize_text_append(&text, arguments);
    specialize_text_append(&text, STR(")"));
    if (text.is_overflowed) {
        specializer->number = SPECIALIZE_TYPE_TEXT_SIZE_BYTES;
        return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, generic_name);
    }
    Str stored = specialize_store(specializer, specialize_text_str(&text), source);
    if (stored.bytes == NULL) {
        return false;
    }
    // The types are the part of the name between the parentheses, which is stored.
    Str stored_arguments = str_make(stored.bytes + generic_name.length + 1, arguments.length);
    specializer->requests[specializer->request_count] = (Specialize_Request){
        .arguments = stored_arguments,
        .name = stored,
        .generic = origin,
        .is_emitted = false,
    };
    specializer->request_count += 1;
    specializer->change_count += 1;
    *name = stored;
    return true;
}

/**
 * Looks at `node` of a definition of the tree of the round for reflection, and adds the plan of
 * what takes its place, when what it needs is known. `*is_handled` is set when there is nothing
 * else for the scan to do with the node. Returns false after it recorded an error.
 */
static bool specialize_reflect(Specializer *specializer, Ast_Node_Index node, bool *is_handled) {
    assert(node < specializer->node_count);

    Ast_Node const *current = &specializer->nodes[node];
    *is_handled = false;
    // A node that a construct before it accounts for.
    bool is_consumed = specializer->rewrites[node].bytes == NULL &&
                       specializer->rewrites[node].length != 0;
    if (current->node_type == AST_NODE_TYPE_CALL) {
        return specialize_call_reflect(specializer, node, is_handled);
    }
    if (current->node_type == AST_NODE_TYPE_FIELD_ACCESS && not is_consumed) {
        return specialize_field_access_reflect(specializer, node);
    }
    if (current->node_type == AST_NODE_TYPE_FOR_STATEMENT) {
        return specialize_for_reflect(specializer, node);
    }
    if (current->node_type == AST_NODE_TYPE_MATCH_STATEMENT) {
        return specialize_match_reflect(specializer, node);
    }
    if (current->node_type == AST_NODE_TYPE_MEMBER_ACCESS) {
        // The blocks of the loops over member IDs are skipped, so this one is in none.
        return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_ID_EXPECTED,
                               specializer->nodes[current->last_child].payload.identifier.name);
    }
    if (current->node_type == AST_NODE_TYPE_TYPE_OF && not is_consumed) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_OF_MISPLACED,
                               current->payload.jump.keyword);
    }
    return true;
}

/**
 * Plans what takes the place of a call that has to do with reflection:
 * `length_of(type_info_of(S).member_ids)` is a number, and the `type_of` that a call of a
 * polymorphic procedure gives a type parameter is a type, which the call is looked at again with in
 * the next round. Sets `*is_handled` when the call is one of these. Returns false after it recorded
 * an error.
 */
static bool specialize_call_reflect(Specializer *specializer, Ast_Node_Index call,
                                    bool *is_handled) {
    Ast_Node const *nodes = specializer->nodes;
    Semantic_Binding binding = specializer->bindings[call];
    Ast_Node_Index first = nodes[call].first_child;

    // The blocks of the loops over member IDs are skipped, so a call that is seen here is in none,
    // or is one that the copy of a block left for a member without the attribute.
    if (specialize_is_attribute_call(specializer, call)) {
        if (first != AST_NODE_INDEX_NONE && nodes[first].node_type == AST_NODE_TYPE_STRING_LITERAL &&
            nodes[first].result_count == AST_ATTRIBUTE_MISSING_MARK) {
            specializer->detail = nodes[first].payload.string_literal.text;
            return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_ATTRIBUTE_MISSING,
                                   nodes[nodes[first].next_sibling].payload.string_literal.text);
        }
        return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_ATTRIBUTE_CALL_INVALID,
                               nodes[call].payload.call.name);
    }

    if (binding.kind == SEMANTIC_BINDING_KIND_NONE &&
        str_equals(nodes[call].payload.call.name, STR("length_of")) &&
        first != AST_NODE_INDEX_NONE && nodes[first].next_sibling == AST_NODE_INDEX_NONE &&
        specialize_is_member_ids(specializer, first)) {
        Ast_Node_Index type = nodes[nodes[first].first_child].first_child;
        Ast_Node_Index struct_type = AST_NODE_INDEX_NONE;
        Specialize_Lookup lookup = specialize_struct_find(specializer, type, &struct_type);
        // What is not a struct is told by the access of the field.
        if (lookup == SPECIALIZE_LOOKUP_NOT_FOUND) {
            return true;
        }
        specializer->rewrites[first] =
            (Str){.bytes = NULL, .length = SPECIALIZE_REWRITE_CONSUMED};
        *is_handled = true;
        Str field_name = nodes[first].payload.field_access.name;
        if (lookup == SPECIALIZE_LOOKUP_PENDING) {
            specialize_pend(specializer, SPECIALIZE_STATUS_TYPE_INFO_FIELD_UNKNOWN, field_name);
            return true;
        }
        if (specialize_struct_has_union(specializer, struct_type)) {
            return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_INFO_FIELD_UNKNOWN,
                                   field_name);
        }
        Specialize_Plan plan = {
            .text = STR_EMPTY,
            .count = 0,
            .target = struct_type,
            .kind = SPECIALIZE_PLAN_LENGTH,
        };
        for (Ast_Node_Index field = nodes[struct_type].first_child; field != AST_NODE_INDEX_NONE;
             field = nodes[field].next_sibling) {
            plan.count += 1;
        }
        specialize_plan_add(specializer, call, plan);
        return true;
    }

    if (binding.kind != SEMANTIC_BINDING_KIND_CONSTANT ||
        not ast_definition_is_polymorphic(nodes, binding.target)) {
        return true;
    }
    Ast_Node_Index procedure = nodes[binding.target].first_child;
    size_t parameter_count = 0;
    for (Ast_Node_Index parameter = nodes[procedure].first_child;
         parameter != AST_NODE_INDEX_NONE && nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER;
         parameter = nodes[parameter].next_sibling) {
        parameter_count += 1;
    }
    size_t argument_count = 0;
    for (Ast_Node_Index argument = first; argument != AST_NODE_INDEX_NONE;
         argument = nodes[argument].next_sibling) {
        argument_count += 1;
    }
    // Only a call that gives every parameter gives types.
    if (argument_count != parameter_count) {
        return true;
    }
    Ast_Node_Index parameter = nodes[procedure].first_child;
    for (Ast_Node_Index argument = first; argument != AST_NODE_INDEX_NONE;
         argument = nodes[argument].next_sibling) {
        bool is_wanted = ast_parameter_is_type(nodes, parameter) &&
                         nodes[argument].node_type == AST_NODE_TYPE_TYPE_OF;
        parameter = nodes[parameter].next_sibling;
        if (not is_wanted) {
            continue;
        }
        *is_handled = true;
        specializer->rewrites[argument] =
            (Str){.bytes = NULL, .length = SPECIALIZE_REWRITE_CONSUMED};
        Str keyword = nodes[argument].payload.jump.keyword;
        Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
        if (specialize_type_of_text(specializer, argument, &text) != SPECIALIZE_LOOKUP_FOUND) {
            specialize_pend(specializer, SPECIALIZE_STATUS_TYPE_OF_UNKNOWN, keyword);
            continue;
        }
        if (text.length == 0) {
            return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_OF_UNKNOWN, keyword);
        }
        Str stored = specialize_store(specializer, specialize_text_str(&text), keyword);
        if (stored.bytes == NULL) {
            return false;
        }
        Specialize_Plan plan = {
            .text = stored,
            .count = 0,
            .target = AST_NODE_INDEX_NONE,
            .kind = SPECIALIZE_PLAN_TYPE,
        };
        specialize_plan_add(specializer, argument, plan);
    }
    return true;
}

/**
 * Plans what takes the place of `access` when it is a field of the information about a struct,
 * `type_info_of(S).name`, and checks the fields of the information that the front end knows.
 * The information about an enum is for the target, except that it has no `member_ids`. Returns
 * false after it recorded an error.
 */
static bool specialize_field_access_reflect(Specializer *specializer, Ast_Node_Index access) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index info = nodes[access].first_child;
    if (nodes[info].node_type != AST_NODE_TYPE_TYPE_INFO_OF) {
        return true;
    }

    Str field = nodes[access].payload.field_access.name;
    bool is_member_ids = str_equals(field, STR("member_ids"));
    Ast_Node_Index type = nodes[info].first_child;
    Ast_Node_Index struct_type = AST_NODE_INDEX_NONE;
    Specialize_Lookup lookup = specialize_struct_find(specializer, type, &struct_type);
    if (lookup == SPECIALIZE_LOOKUP_PENDING) {
        specialize_pend(specializer, SPECIALIZE_STATUS_TYPE_INFO_FIELD_UNKNOWN, field);
        return true;
    }
    if (lookup == SPECIALIZE_LOOKUP_NOT_FOUND) {
        if (is_member_ids) {
            return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_INFO_FIELD_UNKNOWN, field);
        }
        return true;
    }
    if (is_member_ids) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_IDS_MISPLACED, field);
    }
    if (not str_equals(field, STR("name"))) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_INFO_FIELD_UNKNOWN, field);
    }

    // The name is the one of the type as it is written, and the copy of a polymorphic struct has
    // its types in it, such as `Pair(Int)`.
    Str written = nodes[type].payload.type_name.name;
    Specialize_Type_Tokens const tokens = specialize_type_tokenize(written);
    Specialize_Type_Text name = specialize_canonical(&tokens, 0, tokens.count);
    Str stored = specialize_store(specializer, specialize_text_str(&name), written);
    if (stored.bytes == NULL) {
        return false;
    }
    Specialize_Plan plan = {
        .text = stored,
        .count = 0,
        .target = struct_type,
        .kind = SPECIALIZE_PLAN_NAME,
    };
    specialize_plan_add(specializer, access, plan);
    return true;
}

/**
 * Plans the copies of the block of `loop` when it goes through the member IDs of a struct, and
 * checks how the block uses the iterator. The block is skipped by the scan, because it is only code
 * once it is copied. Returns false after it recorded an error.
 */
static bool specialize_for_reflect(Specializer *specializer, Ast_Node_Index loop) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index sequence = nodes[loop].first_child;
    if (not specialize_is_member_ids(specializer, sequence)) {
        return true;
    }

    Str iterator = nodes[loop].payload.for_statement.name;
    // The label and the `defer` of a statement come right before it.
    if (loop > 0 && (nodes[loop - 1].node_type == AST_NODE_TYPE_LABELED_STATEMENT ||
                     nodes[loop - 1].node_type == AST_NODE_TYPE_DEFER_STATEMENT)) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_LOOP_INVALID, iterator);
    }
    Ast_Node_Index block = nodes[loop].last_child;
    Ast_Node_Index block_end = nodes[block].payload.block.end;

    // The identifiers that may use the iterator are marked first, because the node of `x.{id}`
    // comes after its identifier.
    specializer->generation += 1;
    uint32_t allowed = specializer->generation;
    for (Ast_Node_Index node = block; node < block_end; node += 1) {
        if (nodes[node].node_type == AST_NODE_TYPE_MEMBER_ACCESS) {
            specializer->marks[nodes[node].last_child] = allowed;
        } else if (nodes[node].node_type == AST_NODE_TYPE_TYPE_OF) {
            specializer->marks[nodes[node].first_child] = allowed;
        }
    }
    // The first argument of `type_member_get_attr` is a member ID too.
    for (Ast_Node_Index node = block; node < block_end; node += 1) {
        if (not specialize_is_attribute_call(specializer, node)) {
            continue;
        }
        Ast_Node_Index id = nodes[node].first_child;
        if (id == AST_NODE_INDEX_NONE || nodes[id].node_type != AST_NODE_TYPE_IDENTIFIER ||
            specializer->bindings[id].target != loop) {
            continue;
        }
        if (not specialize_attribute_call_check(specializer, block, node)) {
            return false;
        }
        specializer->marks[id] = allowed;
    }
    for (Ast_Node_Index node = block; node < block_end; node += 1) {
        Semantic_Binding binding = specializer->bindings[node];
        if (binding.kind == SEMANTIC_BINDING_KIND_NONE || binding.target != loop) {
            continue;
        }
        if (binding.kind == SEMANTIC_BINDING_KIND_JUMP_TARGET) {
            return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_LOOP_INVALID,
                                   nodes[node].payload.jump.keyword);
        }
        if (nodes[node].node_type == AST_NODE_TYPE_CALL) {
            return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_ID_MISPLACED,
                                   nodes[node].payload.call.name);
        }
        if (specializer->marks[node] != allowed) {
            return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_ID_MISPLACED,
                                   nodes[node].payload.identifier.name);
        }
    }

    specializer->rewrites[sequence] = (Str){.bytes = NULL, .length = SPECIALIZE_REWRITE_CONSUMED};
    specializer->skip_start = block;
    specializer->skip_end = block_end;

    Str field = nodes[sequence].payload.field_access.name;
    Ast_Node_Index struct_type = AST_NODE_INDEX_NONE;
    Specialize_Lookup lookup = specialize_struct_find(
        specializer, nodes[nodes[sequence].first_child].first_child, &struct_type);
    if (lookup == SPECIALIZE_LOOKUP_PENDING) {
        specialize_pend(specializer, SPECIALIZE_STATUS_TYPE_INFO_FIELD_UNKNOWN, field);
        return true;
    }
    if (lookup == SPECIALIZE_LOOKUP_NOT_FOUND ||
        specialize_struct_has_union(specializer, struct_type)) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_INFO_FIELD_UNKNOWN, field);
    }
    Specialize_Plan plan = {
        .text = STR_EMPTY,
        .count = 0,
        .target = struct_type,
        .kind = SPECIALIZE_PLAN_LOOP,
    };
    specialize_plan_add(specializer, loop, plan);
    return true;
}

/**
 * Returns whether the struct `struct_type` has a union. A field of a case of a union can only be
 * read where the program tells that the case is the one, which the copies of a loop cannot, so a
 * struct with a union has no member IDs.
 */
static bool specialize_struct_has_union(Specializer const *specializer,
                                        Ast_Node_Index struct_type) {
    Ast_Node const *nodes = specializer->nodes;
    for (Ast_Node_Index field = nodes[struct_type].first_child; field != AST_NODE_INDEX_NONE;
         field = nodes[field].next_sibling) {
        for (Ast_Node_Index part = nodes[field].first_child; part != AST_NODE_INDEX_NONE;
             part = nodes[part].next_sibling) {
            if (nodes[part].node_type == AST_NODE_TYPE_UNION_MATCH) {
                return true;
            }
        }
    }
    return false;
}

/**
 * Plans the block that takes the place of `match` when its subject is `type_of`: the block of the
 * case that names the type, or of the default case. The cases are skipped by the scan, because
 * only the block that is chosen is code. Every case must name a type that there is. Returns false
 * after it recorded an error.
 */
static bool specialize_match_reflect(Specializer *specializer, Ast_Node_Index match) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index subject = ast_match_subject(nodes, match);
    if (nodes[subject].node_type != AST_NODE_TYPE_TYPE_OF) {
        return true;
    }

    Ast_Node_Index first_child = nodes[match].first_child;
    if (first_child != subject) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_MATCH_ATTRIBUTE_INVALID,
                               nodes[first_child].payload.attribute.name);
    }
    Ast_Node_Index last_block = ast_match_case_block(nodes, nodes[match].last_child);
    assert(last_block != AST_NODE_INDEX_NONE);
    specializer->rewrites[subject] = (Str){.bytes = NULL, .length = SPECIALIZE_REWRITE_CONSUMED};
    specializer->skip_start = nodes[subject].next_sibling;
    specializer->skip_end = nodes[last_block].payload.block.end;

    Str keyword = nodes[subject].payload.jump.keyword;
    Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
    if (specialize_type_of_text(specializer, subject, &text) != SPECIALIZE_LOOKUP_FOUND) {
        specialize_pend(specializer, SPECIALIZE_STATUS_TYPE_OF_UNKNOWN, keyword);
        return true;
    }
    Specialize_Type_Tokens const text_tokens = specialize_type_tokenize(specialize_text_str(&text));
    Specialize_Type_Text actual = specialize_canonical(&text_tokens, 0, text_tokens.count);

    Ast_Node_Index matched = AST_NODE_INDEX_NONE;
    Ast_Node_Index fallback = AST_NODE_INDEX_NONE;
    for (Ast_Node_Index match_case = nodes[subject].next_sibling;
         match_case != AST_NODE_INDEX_NONE; match_case = nodes[match_case].next_sibling) {
        Ast_Node_Index pattern = ast_match_case_pattern(nodes, match_case);
        if (pattern == AST_NODE_INDEX_NONE) {
            fallback = match_case;
            continue;
        }
        Specialize_Type_Text written = {.length = 0, .is_overflowed = false};
        if (not specialize_type_node_text(nodes, pattern, &written)) {
            return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_PATTERN_UNKNOWN, keyword);
        }
        Specialize_Type_Tokens const tokens =
            specialize_type_tokenize(specialize_text_str(&written));
        if (not specialize_type_is_known(specializer, &tokens)) {
            // The text of the pattern is made here, so the error points at the name in the source.
            Ast_Node_Index leaf = pattern;
            for (size_t depth = 0; depth < AST_BLOCK_DEPTH_MAX &&
                                   nodes[leaf].node_type != AST_NODE_TYPE_TYPE_NAME;
                 depth += 1) {
                leaf = nodes[leaf].first_child;
            }
            return specialize_fail(specializer, SPECIALIZE_STATUS_TYPE_PATTERN_UNKNOWN,
                                   nodes[leaf].payload.type_name.name);
        }

        Specialize_Type_Text canonical = specialize_canonical(&tokens, 0, tokens.count);
        if (matched == AST_NODE_INDEX_NONE &&
            str_equals(specialize_text_str(&canonical), specialize_text_str(&actual))) {
            matched = match_case;
        }
    }
    if (matched == AST_NODE_INDEX_NONE) {
        matched = fallback;
    }
    // A case without a block runs the block of the next case.
    while (matched != AST_NODE_INDEX_NONE &&
           ast_match_case_block(nodes, matched) == AST_NODE_INDEX_NONE) {
        matched = nodes[matched].next_sibling;
    }

    Specialize_Plan plan = {
        .text = STR_EMPTY,
        .count = 0,
        .target = AST_NODE_INDEX_NONE,
        .kind = SPECIALIZE_PLAN_MATCH,
    };
    if (matched != AST_NODE_INDEX_NONE) {
        plan.target = ast_match_case_block(nodes, matched);
    }
    specialize_plan_add(specializer, match, plan);
    return true;
}

/**
 * Returns whether the name of the type of `tokens`, which is the first word that is not the length
 * of an array, is a type that there is: a primitive type, a struct or an enum.
 */
static bool specialize_type_is_known(Specializer const *specializer,
                                     Specialize_Type_Tokens const *tokens) {
    static char const *const primitives[] = {
        "Bool", "Byte", "C_Bool", "C_Double", "C_Float", "C_Int", "C_Str", "C_UInt", "F32",
        "F64",  "I16",  "I32",    "I64",      "I8",      "Int",   "Rune",  "Str",
        "U16",  "U32",  "U64",    "U8",
    };

    Str name = STR_EMPTY;
    for (size_t i = 0; tokens->is_valid && i < tokens->count && name.bytes == NULL; i += 1) {
        if (tokens->tokens[i].kind == 'w' && (i == 0 || tokens->tokens[i - 1].kind != '[')) {
            name = tokens->tokens[i].text;
        }
    }
    if (name.bytes == NULL) {
        return false;
    }
    for (size_t i = 0; i < sizeof(primitives) / sizeof(primitives[0]); i += 1) {
        if (str_equals(name, str_make(primitives[i], strlen(primitives[i])))) {
            return true;
        }
    }
    Ast_Node_Index definition = specialize_definition_find(specializer, name);
    if (definition == AST_NODE_INDEX_NONE) {
        return false;
    }
    Ast_Node_Type value =
        specializer->nodes[specializer->nodes[definition].first_child].node_type;
    return value == AST_NODE_TYPE_STRUCT_TYPE || value == AST_NODE_TYPE_ENUM_TYPE;
}

/**
 * Returns whether `node` is a call of the built-in `type_member_get_attr`.
 */
static bool specialize_is_attribute_call(Specializer const *specializer, Ast_Node_Index node) {
    Ast_Node const *nodes = specializer->nodes;
    return nodes[node].node_type == AST_NODE_TYPE_CALL &&
           specializer->bindings[node].kind == SEMANTIC_BINDING_KIND_NONE &&
           str_equals(nodes[node].payload.call.name, STR("type_member_get_attr"));
}

/**
 * Checks `call`, a `type_member_get_attr` in the block `block` whose first argument is the member
 * ID of its loop: the second is an attribute that has values, and every value is taken, by an
 * expression for one value and by as many names for several. Returns false after it recorded an
 * error.
 */
static bool specialize_attribute_call_check(Specializer *specializer, Ast_Node_Index block,
                                            Ast_Node_Index call) {
    Ast_Node const *nodes = specializer->nodes;
    Str name = nodes[call].payload.call.name;
    Ast_Node_Index attribute = nodes[nodes[call].first_child].next_sibling;
    size_t value_count = 0;
    if (attribute != AST_NODE_INDEX_NONE && nodes[attribute].next_sibling == AST_NODE_INDEX_NONE &&
        nodes[attribute].node_type == AST_NODE_TYPE_IDENTIFIER &&
        specializer->bindings[attribute].kind == SEMANTIC_BINDING_KIND_CONSTANT) {
        Ast_Node_Index type = nodes[specializer->bindings[attribute].target].first_child;
        if (nodes[type].node_type == AST_NODE_TYPE_ATTRIBUTE_TYPE) {
            for (Ast_Node_Index parameter = nodes[type].first_child;
                 parameter != AST_NODE_INDEX_NONE; parameter = nodes[parameter].next_sibling) {
                value_count += 1;
            }
        }
    }

    size_t name_count = 1;
    bool is_statement = false;
    for (Ast_Node_Index node = block; node < nodes[block].payload.block.end; node += 1) {
        if (nodes[node].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
            nodes[node].result_count > 1 && nodes[node].last_child == call) {
            name_count = nodes[node].result_count;
        }
        if (nodes[node].node_type != AST_NODE_TYPE_BLOCK) {
            continue;
        }
        for (Ast_Node_Index child = nodes[node].first_child; child != AST_NODE_INDEX_NONE;
             child = nodes[child].next_sibling) {
            is_statement = is_statement || child == call;
        }
    }
    if (value_count == 0 || value_count > SPECIALIZE_TYPE_PARAMETER_MAX ||
        value_count != name_count || is_statement) {
        return specialize_fail(specializer, SPECIALIZE_STATUS_MEMBER_ATTRIBUTE_CALL_INVALID,
                               name);
    }
    return true;
}

/**
 * Returns the attribute of `field` that `call`, a `type_member_get_attr`, asks for, or
 * `AST_NODE_INDEX_NONE` when the field does not have it.
 */
static Ast_Node_Index specialize_attribute_use_find(Specializer const *specializer,
                                                    Ast_Node_Index call, Ast_Node_Index field) {
    Ast_Node const *nodes = specializer->nodes;
    Str name = nodes[nodes[nodes[call].first_child].next_sibling].payload.identifier.name;
    for (Ast_Node_Index use = nodes[field].first_child; use != AST_NODE_INDEX_NONE;
         use = nodes[use].next_sibling) {
        if (nodes[use].node_type == AST_NODE_TYPE_ATTRIBUTE_USE &&
            str_equals(nodes[use].payload.attribute.name, name)) {
            return use;
        }
    }
    return AST_NODE_INDEX_NONE;
}

/**
 * Makes the value at `index` of the attribute that `call` asks for, which the field of `member`
 * has: a literal. With `is_typed`, which is for the value of a variable, the type of the parameter
 * comes before it when a literal on its own would not have it. Sets `*root` to the first node.
 * Returns false after it recorded an error.
 */
static bool specialize_attribute_value_emit(Specializer *specializer, Ast_Node_Index call,
                                            Specialize_Member const *member, size_t index,
                                            bool is_typed, Ast_Node_Index *root) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index use = specialize_attribute_use_find(specializer, call, member->field);
    Ast_Node_Index name = nodes[nodes[call].first_child].next_sibling;
    Ast_Node_Index attribute = nodes[specializer->bindings[name].target].first_child;
    Ast_Node_Index parameter = nodes[attribute].first_child;
    Ast_Node_Index argument = nodes[use].first_child;
    for (size_t i = 0; i < index; i += 1) {
        parameter = nodes[parameter].next_sibling;
        argument = nodes[argument].next_sibling;
    }
    assert(parameter != AST_NODE_INDEX_NONE && argument != AST_NODE_INDEX_NONE);
    Str type = nodes[nodes[parameter].first_child].payload.type_name.name;
    Constant_Value value = constant_convert_to(nodes, nodes[parameter].first_child, argument,
                                               specializer->constants[argument]);
    assert(value.status == CONSTANT_STATUS_OK);

    if (specializer->target_count + 2 > specializer->target_max) {
        specializer->number = (int64_t)specializer->target_max;
        return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, type);
    }
    Ast_Node made = nodes[call];
    made.first_child = AST_NODE_INDEX_NONE;
    made.last_child = AST_NODE_INDEX_NONE;
    made.next_sibling = AST_NODE_INDEX_NONE;
    made.result_count = 0;
    made.result_index = 0;

    bool needs_type = is_typed && not str_equals(type, STR("Str")) &&
                      not str_equals(type, STR("Bool")) && not str_equals(type, STR("Int")) &&
                      not str_equals(type, STR("Rune")) && not str_equals(type, STR("F64"));
    *root = (Ast_Node_Index)specializer->target_count;
    if (needs_type) {
        Ast_Node_Index type_node = *root;
        specializer->target[type_node] = made;
        specializer->target[type_node].node_type = AST_NODE_TYPE_TYPE_NAME;
        specializer->target[type_node].payload.type_name.name = type;
        specializer->target[type_node].next_sibling = type_node + 1;
        specializer->target_origins[type_node] = AST_NODE_INDEX_NONE;
        specializer->target_count += 1;
    }
    Ast_Node_Index literal = (Ast_Node_Index)specializer->target_count;
    if (value.string != AST_NODE_INDEX_NONE) {
        made.node_type = AST_NODE_TYPE_STRING_LITERAL;
        made.payload.string_literal.text = nodes[value.string].payload.string_literal.text;
    } else if (str_equals(type, STR("Bool"))) {
        made.node_type = AST_NODE_TYPE_BOOL_LITERAL;
        made.payload.bool_literal.value = value.integer != 0;
    } else if (str_equals(type, STR("Rune"))) {
        made.node_type = AST_NODE_TYPE_RUNE_LITERAL;
        made.payload.rune_literal.value = (uint32_t)value.integer;
    } else if (str_equals(type, STR("F32")) || str_equals(type, STR("F64")) ||
               str_equals(type, STR("C_Float")) || str_equals(type, STR("C_Double"))) {
        made.node_type = AST_NODE_TYPE_FLOAT_LITERAL;
        made.payload.float_literal.value = value.floating;
    } else {
        made.node_type = AST_NODE_TYPE_INTEGER_LITERAL;
        made.payload.integer_literal.value = value.integer;
    }
    specializer->target[literal] = made;
    specializer->target_origins[literal] = AST_NODE_INDEX_NONE;
    specializer->target_count += 1;
    return true;
}

/**
 * Returns whether `node` is `type_info_of(S).member_ids`.
 */
static bool specialize_is_member_ids(Specializer const *specializer, Ast_Node_Index node) {
    Ast_Node const *nodes = specializer->nodes;
    return nodes[node].node_type == AST_NODE_TYPE_FIELD_ACCESS &&
           nodes[nodes[node].first_child].node_type == AST_NODE_TYPE_TYPE_INFO_OF &&
           str_equals(nodes[node].payload.field_access.name, STR("member_ids"));
}

/**
 * Looks for the struct that the node of a type, `type`, names, and sets `*struct_type` to its
 * `AST_NODE_TYPE_STRUCT_TYPE`. A copy of a polymorphic struct that is not made yet is pending.
 */
static Specialize_Lookup specialize_struct_find(Specializer const *specializer, Ast_Node_Index type,
                                                Ast_Node_Index *struct_type) {
    Ast_Node const *nodes = specializer->nodes;
    if (nodes[type].node_type != AST_NODE_TYPE_TYPE_NAME) {
        return SPECIALIZE_LOOKUP_NOT_FOUND;
    }
    Specialize_Type_Tokens const tokens =
        specialize_type_tokenize(nodes[type].payload.type_name.name);
    Specialize_Type_Text name = specialize_canonical(&tokens, 0, tokens.count);
    Ast_Node_Index definition =
        specialize_definition_find(specializer, specialize_text_str(&name));
    if (definition == AST_NODE_INDEX_NONE) {
        if (tokens.is_valid && tokens.count > 1) {
            return SPECIALIZE_LOOKUP_PENDING;
        }
        return SPECIALIZE_LOOKUP_NOT_FOUND;
    }
    Ast_Node_Index value = nodes[definition].first_child;
    if (nodes[value].node_type != AST_NODE_TYPE_STRUCT_TYPE ||
        ast_definition_is_polymorphic(nodes, definition)) {
        return SPECIALIZE_LOOKUP_NOT_FOUND;
    }
    *struct_type = value;
    return SPECIALIZE_LOOKUP_FOUND;
}

/**
 * Writes the type of `type_of`, an `AST_NODE_TYPE_TYPE_OF`, to `text`, which is empty for a type
 * that has no name. Its child is a type already when it was a member ID, and otherwise the
 * expression whose type it is.
 */
static Specialize_Lookup specialize_type_of_text(Specializer const *specializer,
                                                 Ast_Node_Index type_of,
                                                 Specialize_Type_Text *text) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index operand = nodes[type_of].first_child;
    Ast_Node_Type node_type = nodes[operand].node_type;
    if (node_type == AST_NODE_TYPE_TYPE_NAME || node_type == AST_NODE_TYPE_POINTER_TYPE ||
        node_type == AST_NODE_TYPE_ARRAY_TYPE) {
        if (not specialize_type_node_text(nodes, operand, text)) {
            text->length = 0;
        }
        return SPECIALIZE_LOOKUP_FOUND;
    }
    if (not specialize_expression_type(specializer, operand, 0, text)) {
        return SPECIALIZE_LOOKUP_PENDING;
    }
    return SPECIALIZE_LOOKUP_FOUND;
}

/**
 * Counts something that the round does not know yet, which is the error `status` at `subject` when
 * no later round learns it.
 */
static void specialize_pend(Specializer *specializer, Specialize_Status status, Str subject) {
    if (specializer->pending_count == 0) {
        specializer->pending_status = status;
        specializer->pending_subject = subject;
    }
    specializer->pending_count += 1;
}

/**
 * Notes that `plan` takes the place of `node` in the next tree. When there is no room for it, the
 * node stays as it is, and the round after the next one looks at it again, so it is counted as a
 * change either way.
 */
static void specialize_plan_add(Specializer *specializer, Ast_Node_Index node,
                                Specialize_Plan plan) {
    specializer->change_count += 1;
    if (specializer->plan_count == SPECIALIZE_PLAN_MAX) {
        specializer->rewrites[node] = (Str){.bytes = NULL, .length = SPECIALIZE_REWRITE_CONSUMED};
        return;
    }
    specializer->plans[specializer->plan_count] = plan;
    specializer->plan_count += 1;
    specializer->rewrites[node] = (Str){.bytes = NULL, .length = specializer->plan_count};
}

/**
 * Returns whether `node` of the tree of the round has a plan.
 */
static bool specialize_is_planned(Specializer const *specializer, Ast_Node_Index node) {
    Str rewrite = specializer->rewrites[node];
    return rewrite.bytes == NULL && rewrite.length != 0 &&
           rewrite.length != SPECIALIZE_REWRITE_CONSUMED;
}

/**
 * Marks the nodes that the plan of `node` takes the place of, other than `node` itself, as left out
 * of the copy of `generation`. Returns false after it recorded an error.
 */
static bool specialize_plan_mark(Specializer *specializer, Ast_Node_Index node,
                                 Specialize_Plan const *plan, uint32_t generation) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index start = node + 1;
    Ast_Node_Index end = node + 1;
    switch (plan->kind) {
    case SPECIALIZE_PLAN_CALL:
        if (not specialize_subtree_end(specializer, node, &end)) {
            return false;
        }
        break;
    case SPECIALIZE_PLAN_LENGTH:
        // The argument is made after what it has, so it is the last node of the call.
        end = nodes[node].first_child + 1;
        break;
    case SPECIALIZE_PLAN_LOOP:
        end = nodes[nodes[node].last_child].payload.block.end;
        break;
    case SPECIALIZE_PLAN_MATCH:
        end = nodes[ast_match_case_block(nodes, nodes[node].last_child)].payload.block.end;
        break;
    case SPECIALIZE_PLAN_NAME:
        // The access is made after its child, so what it has is before it.
        start = nodes[node].first_child;
        end = node;
        break;
    case SPECIALIZE_PLAN_TYPE:
        if (not specialize_subtree_end(specializer, node, &end)) {
            return false;
        }
        break;
    }
    for (Ast_Node_Index dropped = start; dropped < end; dropped += 1) {
        specializer->marks[dropped] = generation;
        specializer->rewrites[dropped] = STR_EMPTY;
    }
    return true;
}

/**
 * Sets `*end` to the index after the last node under `node`, an `AST_NODE_TYPE_TYPE_OF`. Returns
 * false after it recorded an error, which is an expression with more nodes waiting than there is
 * room for.
 */
static bool specialize_subtree_end(Specializer *specializer, Ast_Node_Index node,
                                   Ast_Node_Index *end) {
    Ast_Node_Index first = node;
    return specialize_subtree_bounds(specializer, node, &first, end);
}

/**
 * Sets `*first` to the first node and `*end` to the index after the last node of the subtree of
 * `node`. The nodes of a subtree are in a row, and the node itself is the first of them when it was
 * made before its operands, as a call is, and the last when it was made after them, as an
 * operator is. Returns false after it recorded an error, which is an expression with more nodes
 * waiting than there is room for.
 */
static bool specialize_subtree_bounds(Specializer *specializer, Ast_Node_Index node,
                                      Ast_Node_Index *first, Ast_Node_Index *end) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index stack[SPECIALIZE_SUBTREE_STACK_MAX];
    size_t count = 1;
    stack[0] = node;
    Ast_Node_Index last = node;
    Ast_Node_Index lowest = node;
    // Every node is visited once.
    for (size_t step = 0; step < specializer->node_count && count > 0; step += 1) {
        count -= 1;
        Ast_Node_Index current = stack[count];
        if (current > last) {
            last = current;
        }
        if (current < lowest) {
            lowest = current;
        }
        for (Ast_Node_Index child = nodes[current].first_child; child != AST_NODE_INDEX_NONE;
             child = nodes[child].next_sibling) {
            if (count == SPECIALIZE_SUBTREE_STACK_MAX) {
                specializer->number = SPECIALIZE_SUBTREE_STACK_MAX;
                return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT,
                                       nodes[node].payload.jump.keyword);
            }
            stack[count] = child;
            count += 1;
        }
    }
    *first = lowest;
    *end = last + 1;
    return true;
}

/**
 * Makes what the plan of `node` says at the end of the next tree, and sets `*copy` to its first
 * node. A loop over member IDs becomes as many statements in a row as the struct has fields, which
 * are linked here. Returns false after it recorded an error.
 */
static bool specialize_plan_emit(Specializer *specializer, Ast_Node_Index node,
                                 Specialize_Plan const *plan, Ast_Node_Index *copy) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node const *place = &nodes[node];

    if (plan->kind == SPECIALIZE_PLAN_TYPE) {
        return specialize_type_nodes_emit(specializer, plan->text, place, copy);
    }
    if (plan->kind == SPECIALIZE_PLAN_CALL) {
        return specialize_call_emit(specializer, node, plan, copy);
    }
    if (plan->kind == SPECIALIZE_PLAN_LENGTH || plan->kind == SPECIALIZE_PLAN_NAME) {
        if (specializer->target_count == specializer->target_max) {
            specializer->number = (int64_t)specializer->target_max;
            return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, plan->text);
        }
        Ast_Node_Index made = (Ast_Node_Index)specializer->target_count;
        specializer->target[made] = *place;
        specializer->target[made].first_child = AST_NODE_INDEX_NONE;
        specializer->target[made].last_child = AST_NODE_INDEX_NONE;
        specializer->target[made].next_sibling = AST_NODE_INDEX_NONE;
        if (plan->kind == SPECIALIZE_PLAN_LENGTH) {
            specializer->target[made].node_type = AST_NODE_TYPE_INTEGER_LITERAL;
            specializer->target[made].payload.integer_literal.value = (int64_t)plan->count;
        } else {
            specializer->target[made].node_type = AST_NODE_TYPE_STRING_LITERAL;
            specializer->target[made].payload.string_literal.text = plan->text;
        }
        specializer->target_origins[made] = AST_NODE_INDEX_NONE;
        specializer->target_count += 1;
        *copy = made;
        return true;
    }

    if (plan->kind == SPECIALIZE_PLAN_MATCH) {
        return specialize_wrapper_emit(specializer, place, plan->target, NULL, copy);
    }

    assert(plan->kind == SPECIALIZE_PLAN_LOOP);
    Ast_Node_Index block = nodes[node].last_child;
    Ast_Node_Index previous = AST_NODE_INDEX_NONE;
    *copy = AST_NODE_INDEX_NONE;
    for (Ast_Node_Index field = nodes[plan->target].first_child; field != AST_NODE_INDEX_NONE;
         field = nodes[field].next_sibling) {
        Specialize_Type_Text type = {.length = 0, .is_overflowed = false};
        Str stored = STR_EMPTY;
        // A field that is a struct of its own, or a pointer to a procedure, has no type to name.
        if (specialize_type_node_text(nodes, nodes[field].first_child, &type)) {
            stored = specialize_store(specializer, specialize_text_str(&type),
                                      nodes[field].payload.field.name);
            if (stored.bytes == NULL) {
                return false;
            }
        }
        Specialize_Member member = {
            .name = nodes[field].payload.field.name,
            .type = stored,
            .loop = node,
            .field = field,
        };
        Ast_Node_Index statement = AST_NODE_INDEX_NONE;
        if (not specialize_wrapper_emit(specializer, place, block, &member, &statement)) {
            return false;
        }
        if (previous == AST_NODE_INDEX_NONE) {
            *copy = statement;
        } else {
            specializer->target[previous].next_sibling = statement;
        }
        previous = statement;
    }
    // A struct without fields leaves a statement that does nothing.
    if (*copy == AST_NODE_INDEX_NONE) {
        return specialize_wrapper_emit(specializer, place, AST_NODE_INDEX_NONE, NULL, copy);
    }
    return true;
}

/**
 * Makes `if true ->` at the end of the next tree, with a copy of the statements of `source`, a
 * block of the tree of the round, as its block, or with an empty block for `AST_NODE_INDEX_NONE`,
 * and sets `*statement` to it. An if statement is no target of `break` or `continue`, so the jumps
 * in the statements go where they went, and its block is a scope of its own, so the variables of
 * two copies are two. The if statement has the place of `place`. Returns false after it recorded
 * an error.
 */
static bool specialize_wrapper_emit(Specializer *specializer, Ast_Node const *place,
                                    Ast_Node_Index source, Specialize_Member const *member,
                                    Ast_Node_Index *statement) {
    Ast_Node const *nodes = specializer->nodes;
    // The if statement, its condition and its block.
    if (specializer->target_count + 3 > specializer->target_max) {
        specializer->number = (int64_t)specializer->target_max;
        return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, STR_EMPTY);
    }
    Ast_Node_Index wrapper = (Ast_Node_Index)specializer->target_count;
    Ast_Node_Index condition = wrapper + 1;
    Ast_Node_Index block = wrapper + 2;
    for (Ast_Node_Index made = wrapper; made <= block; made += 1) {
        specializer->target[made] = (Ast_Node){
            .node_type = AST_NODE_TYPE_IF_STATEMENT,
            .first_child = AST_NODE_INDEX_NONE,
            .last_child = AST_NODE_INDEX_NONE,
            .next_sibling = AST_NODE_INDEX_NONE,
            .source_offset = place->source_offset,
            .result_count = 0,
            .result_index = 0,
            .file = place->file,
        };
        specializer->target_origins[made] = AST_NODE_INDEX_NONE;
    }
    specializer->target_count += 3;
    specializer->target[wrapper].payload.if_statement.has_else = false;
    specializer->target[wrapper].first_child = condition;
    specializer->target[wrapper].last_child = block;
    specializer->target[condition].node_type = AST_NODE_TYPE_BOOL_LITERAL;
    specializer->target[condition].payload.bool_literal.value = true;
    specializer->target[condition].next_sibling = block;
    specializer->target[block].node_type = AST_NODE_TYPE_BLOCK;

    if (source != AST_NODE_INDEX_NONE && nodes[source].first_child != AST_NODE_INDEX_NONE) {
        Ast_Node_Index first = AST_NODE_INDEX_NONE;
        if (not specialize_copy_range(specializer, source + 1, nodes[source].payload.block.end,
                                      NULL, member, true, &first)) {
            return false;
        }
        specializer->target[block].first_child = specializer->positions[nodes[source].first_child];
        specializer->target[block].last_child = specialize_chain_end(
            specializer, specializer->positions[nodes[source].last_child]);
    }
    specializer->target[block].payload.block.end = (Ast_Node_Index)specializer->target_count;
    *statement = wrapper;
    return true;
}

/**
 * Returns the last of the nodes of the next tree that are linked after `node`.
 */
static Ast_Node_Index specialize_chain_end(Specializer const *specializer, Ast_Node_Index node) {
    // Every node of the chain is a node of the tree, so there are fewer than it has.
    for (size_t step = 0; step < specializer->target_count &&
                          specializer->target[node].next_sibling != AST_NODE_INDEX_NONE;
         step += 1) {
        node = specializer->target[node].next_sibling;
    }
    return node;
}

/**
 * Links `copy`, a definition of the next tree, after the ones that are linked, whose first and last
 * are `definitions`.
 */
static void specialize_definition_link(Specializer *specializer, Ast_Node_Index definitions[2],
                                       Ast_Node_Index copy) {
    if (definitions[0] == AST_NODE_INDEX_NONE) {
        definitions[0] = copy;
    } else {
        specializer->target[definitions[1]].next_sibling = copy;
    }
    definitions[1] = copy;
}

/**
 * Clears the mark and the text of every node of the tree of the round that has none yet, which are
 * the ones from `*cleared_count` on, and the mark after the last. They are cleared as the trees
 * grow, so that a program is not slowed by the room for the largest one.
 */
static void specialize_nodes_clear(Specializer *specializer, size_t *cleared_count) {
    for (size_t i = *cleared_count; i <= specializer->node_count; i += 1) {
        specializer->marks[i] = 0;
        // There is a mark after the last node, and no text.
        if (i < specializer->node_count) {
            specializer->rewrites[i] = STR_EMPTY;
        }
    }
    // The text of the node at the end is not cleared, so it is the first one the next time.
    if (specializer->node_count > *cleared_count) {
        *cleared_count = specializer->node_count;
    }
}

/**
 * Makes the next tree of the tree of the round: the definitions in the order of the module, each
 * copied with what the round noted, see `specialize_round_scan`, and after each polymorphic
 * definition, the copies of it that were requested and are not in the tree yet. The module is
 * between the definitions of the imported files and those of the program, as it is in every tree,
 * so that the first node of the program is the module. With `is_final` the polymorphic definitions
 * are left out instead, because nothing uses them. Returns false after it recorded an error.
 */
static bool specialize_copy_tree(Specializer *specializer, bool is_final) {
    Ast_Node const *nodes = specializer->nodes;
    specializer->target_count = 0;

    Ast_Node_Index definitions[2] = {AST_NODE_INDEX_NONE, AST_NODE_INDEX_NONE};
    Ast_Node_Index target_root = AST_NODE_INDEX_NONE;
    Ast_Node_Index definition = nodes[specializer->root].first_child;
    // Every definition is a distinct node, so there cannot be more than there are nodes, and the
    // module is copied once, at the first definition of the program or after the last one.
    for (size_t step = 0; step <= specializer->node_count; step += 1) {
        if (target_root == AST_NODE_INDEX_NONE &&
            (definition == AST_NODE_INDEX_NONE || definition >= specializer->imported_end)) {
            if (not specialize_copy_range(specializer, specializer->root, specializer->root + 1,
                                          NULL, NULL, false, &target_root)) {
                return false;
            }
            specializer->target[target_root].first_child = AST_NODE_INDEX_NONE;
            specializer->target[target_root].last_child = AST_NODE_INDEX_NONE;
        }
        if (definition == AST_NODE_INDEX_NONE) {
            break;
        }

        bool is_polymorphic = ast_definition_is_polymorphic(nodes, definition);
        Ast_Node_Index end = specialize_definition_end(specializer, definition);
        // The copies are linked as the children of the module, in the order that they are made.
        Ast_Node_Index copy = AST_NODE_INDEX_NONE;
        if (not (is_final && (is_polymorphic || specialize_is_group(nodes, definition)))) {
            if (not specialize_copy_range(specializer, definition, end, NULL, NULL, false,
                                          &copy)) {
                return false;
            }
            specialize_definition_link(specializer, definitions, copy);
        }
        if (is_polymorphic && not is_final) {
            Ast_Node_Index origin = specialize_origin(specializer, definition);
            for (size_t i = 0; i < specializer->request_count; i += 1) {
                Specialize_Request *request = &specializer->requests[i];
                if (request->generic != origin || request->is_emitted) {
                    continue;
                }
                Specialize_Substitution substitution = {0};
                if (not specialize_parameters_collect(specializer, definition, &substitution)) {
                    return false;
                }
                // The types are the parts of the text of the arguments between the commas that
                // are not in parentheses, which are canonical, so they have one space after each.
                Specialize_Type_Tokens const tokens = specialize_type_tokenize(request->arguments);
                assert(tokens.is_valid);
                size_t argument = 0;
                size_t start = 0;
                // Every type consumes a token and the comma after it, so there are fewer types
                // than tokens.
                for (size_t step = 0; step < tokens.count && start < tokens.count &&
                                      argument < substitution.count;
                     step += 1) {
                    size_t extent = specialize_type_extent(&tokens, start);
                    assert(extent > start);
                    Str first = tokens.tokens[start].text;
                    Str last = tokens.tokens[extent - 1].text;
                    substitution.arguments[argument] = str_make(
                        first.bytes, (size_t)(last.bytes + last.length - first.bytes));
                    argument += 1;
                    start = extent + 1;
                }
                assert(argument == substitution.count);
                substitution.name = request->name;
                if (not specialize_copy_range(specializer, definition, end, &substitution, NULL,
                                              false, &copy)) {
                    return false;
                }
                specialize_definition_link(specializer, definitions, copy);
                request->is_emitted = true;
            }
        }
        definition = nodes[definition].next_sibling;
    }

    assert(target_root != AST_NODE_INDEX_NONE);
    specializer->target[target_root].first_child = definitions[0];
    specializer->target[target_root].last_child = definitions[1];
    specializer->root = target_root;
    specializer->imported_end = target_root;
    return true;
}

/**
 * Copies the nodes from `start` up to `end` of the tree of the round, which are a definition or the
 * module, to the end of the next tree, in the same order, and sets `*copy` to the copy of the
 * first. The nodes that are marked as left out are not copied, see `Specializer.marks`, and a node
 * that has a text of the round has it in its copy instead, see `Specializer.rewrites`. The links of
 * the copies are made again, to the copies of the nodes that they were links to, and past the nodes
 * that are left out, and the end of a block is the end of the copy of its last node. The link of
 * the first node to the node after it is not, because the caller links the definitions.
 *
 * With `substitution` the copy is the copy of a polymorphic definition: it has the name of the copy,
 * no type parameters, and every type parameter in it is the type that the copy gives it: a type
 * name that is one is replaced by the nodes of the type, and a text that has one has the type in
 * its place, see `specialize_substitute`. Its nodes have no origin, since none of the tree that was
 * given is them. Returns false after it recorded an error.
 *
 * Without `substitution` the nodes that have a plan of the round are replaced by what the plan
 * says, see `specialize_plan_emit`. With `is_span` the nodes are the statements of a block and not a
 * definition, so the first keeps its link to the next one. With `member`, the block is the one of a
 * loop over member IDs, and what uses the iterator is the field that the member is. The copy of such
 * a block has no plans, because the scan skipped it, so this function calls itself through
 * `specialize_plan_emit` once at most.
 */
static bool specialize_copy_range(Specializer *specializer, Ast_Node_Index start,
                                  Ast_Node_Index end, Specialize_Substitution const *substitution,
                                  Specialize_Member const *member, bool is_span,
                                  Ast_Node_Index *copy) {
    Ast_Node const *nodes = specializer->nodes;
    assert(start < end);
    assert(end <= specializer->node_count);

    uint32_t generation = specializer->round_generation;
    // The statements of a block that takes the place of something are copied while their nodes are
    // marked as left out of the copy around them, so they are marked on their own.
    if (is_span) {
        specializer->generation += 1;
        generation = specializer->generation;
    }
    // The default values of the parameters are left out of the last tree, because the calls that
    // need them have a copy.
    if (specializer->is_final) {
        for (Ast_Node_Index node = start; node < end; node += 1) {
            if (nodes[node].node_type == AST_NODE_TYPE_PARAMETER &&
                nodes[nodes[node].first_child].next_sibling != AST_NODE_INDEX_NONE) {
                specializer->marks[nodes[nodes[node].first_child].next_sibling] = generation;
            }
        }
    }
    if (member != NULL) {
        // The member ID of `x.{id}` is left out, because the node becomes the access of a field.
        for (Ast_Node_Index node = start; node < end; node += 1) {
            if (nodes[node].node_type != AST_NODE_TYPE_MEMBER_ACCESS) {
                continue;
            }
            Ast_Node_Index id = nodes[node].last_child;
            if (specializer->bindings[id].target == member->loop) {
                specializer->marks[id] = generation;
            }
        }
    }
    // The arguments of a `type_member_get_attr` whose member has the attribute are left out,
    // because the value takes the place of the call.
    if (member != NULL) {
        for (Ast_Node_Index node = start; node < end; node += 1) {
            if (not specialize_is_attribute_call(specializer, node)) {
                continue;
            }
            Ast_Node_Index id = nodes[node].first_child;
            if (specializer->bindings[id].target == member->loop &&
                specialize_attribute_use_find(specializer, node, member->field) !=
                    AST_NODE_INDEX_NONE) {
                specializer->marks[id] = generation;
                specializer->marks[nodes[id].next_sibling] = generation;
            }
        }
    }
    // The names after the first of several values of an attribute, whose values are made after
    // them, and the nodes of those values.
    Ast_Node_Index followers[SPECIALIZE_TYPE_PARAMETER_MAX];
    Ast_Node_Index follower_values[SPECIALIZE_TYPE_PARAMETER_MAX];
    size_t follower_count = 0;
    if (substitution == NULL) {
        for (Ast_Node_Index node = start; node < end; node += 1) {
            if (not specialize_is_planned(specializer, node)) {
                continue;
            }
            Specialize_Plan const *plan =
                &specializer->plans[specializer->rewrites[node].length - 1];
            if (not specialize_plan_mark(specializer, node, plan, generation)) {
                return false;
            }
        }
    }
    if (substitution != NULL) {
        specializer->generation += 1;
        generation = specializer->generation;
        // The type parameters are left out, and so are the type arguments of the type names, whose
        // texts have them. Each is a parameter or a type, whose nodes are after it up to its last
        // descendant.
        for (Ast_Node_Index node = start; node < end; node += 1) {
            bool is_type_parameter = nodes[node].node_type == AST_NODE_TYPE_PARAMETER &&
                                     ast_parameter_is_type(nodes, node);
            bool has_arguments = nodes[node].node_type == AST_NODE_TYPE_TYPE_NAME &&
                                 nodes[node].first_child != AST_NODE_INDEX_NONE;
            if (not is_type_parameter && not has_arguments) {
                continue;
            }
            Ast_Node_Index first = node;
            if (has_arguments) {
                first = nodes[node].first_child;
            }
            Ast_Node_Index last = node;
            for (size_t depth = 0; depth < specializer->node_count &&
                                   nodes[last].last_child != AST_NODE_INDEX_NONE;
                 depth += 1) {
                last = nodes[last].last_child;
            }
            for (Ast_Node_Index dropped = first; dropped <= last; dropped += 1) {
                specializer->marks[dropped] = generation;
            }
        }
    }

    // What a compound assignment of vectors assigns to, whose address is made after it.
    Ast_Node_Index address_after = AST_NODE_INDEX_NONE;
    for (Ast_Node_Index node = start; node < end; node += 1) {
        // A node that is left out has no copy, and its text of the round, if it has one, must not
        // be taken by a node of the next tree that has its index.
        if (specializer->marks[node] == generation) {
            specializer->positions[node] = AST_NODE_INDEX_NONE;
            specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
            specializer->rewrites[node] = STR_EMPTY;
            continue;
        }
        Ast_Node const *source = &nodes[node];

        // What a plan of the round says takes the place of the node and of what is under it.
        if (substitution == NULL && specialize_is_planned(specializer, node)) {
            Specialize_Plan const *plan =
                &specializer->plans[specializer->rewrites[node].length - 1];
            specializer->rewrites[node] = STR_EMPTY;
            Ast_Node_Index replacement = AST_NODE_INDEX_NONE;
            if (not specialize_plan_emit(specializer, node, plan, &replacement)) {
                return false;
            }
            // A loop and a match are copied with blocks of their own, which marked the nodes that
            // they left out, so the nodes that are replaced are marked again.
            if (not specialize_plan_mark(specializer, node, plan, generation)) {
                return false;
            }
            specializer->positions[node] = replacement;
            specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
            specializer->marks[node] = generation | SPECIALIZE_MARK_REPLACED;
            continue;
        }
        if (member != NULL && specialize_is_attribute_call(specializer, node) &&
            specializer->bindings[source->first_child].target == member->loop &&
            specialize_attribute_use_find(specializer, node, member->field) !=
                AST_NODE_INDEX_NONE) {
            Ast_Node_Index root = AST_NODE_INDEX_NONE;
            // A variable that is given the value has the type of the parameter.
            bool is_typed = false;
            for (Ast_Node_Index other = start; other < end; other += 1) {
                is_typed = is_typed || (nodes[other].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
                                        nodes[other].first_child == node);
            }
            if (not specialize_attribute_value_emit(specializer, node, member, 0, is_typed,
                                                    &root)) {
                return false;
            }
            specializer->rewrites[node] = STR_EMPTY;
            specializer->positions[node] = root;
            specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
            specializer->marks[node] = generation | SPECIALIZE_MARK_REPLACED;
            continue;
        }
        // The only identifier of a member ID that is left is the operand of `type_of`, which is
        // the type of the field.
        if (member != NULL && source->node_type == AST_NODE_TYPE_IDENTIFIER &&
            specializer->rewrites[node].bytes == NULL &&
            specializer->bindings[node].kind == SEMANTIC_BINDING_KIND_VARIABLE &&
            specializer->bindings[node].target == member->loop) {
            Ast_Node_Index root = AST_NODE_INDEX_NONE;
            if (not specialize_type_nodes_emit(specializer, member->type, source, &root)) {
                return false;
            }
            specializer->positions[node] = root;
            specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
            specializer->marks[node] = generation | SPECIALIZE_MARK_REPLACED;
            continue;
        }

        // A type name that is a type parameter, `T` or `$T`, is replaced by the nodes of its type.
        if (substitution != NULL && source->node_type == AST_NODE_TYPE_TYPE_NAME) {
            Str name = source->payload.type_name.name;
            if (name.length > 0 && name.bytes[0] == '$') {
                name = str_make(name.bytes + 1, name.length - 1);
            }
            size_t parameter = substitution->count;
            for (size_t i = 0; i < substitution->count; i += 1) {
                if (str_equals(substitution->names[i], name)) {
                    parameter = i;
                }
            }
            if (parameter < substitution->count) {
                Ast_Node_Index root = AST_NODE_INDEX_NONE;
                if (not specialize_type_nodes_emit(specializer, substitution->arguments[parameter],
                                                   source, &root)) {
                    return false;
                }
                specializer->positions[node] = root;
                specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
                specializer->marks[node] = generation | SPECIALIZE_MARK_REPLACED;
                continue;
            }
        }

        if (specializer->target_count == specializer->target_max) {
            specializer->number = (int64_t)specializer->target_max;
            return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT,
                                   ast_definition_name(&nodes[start]));
        }
        Ast_Node_Index target = (Ast_Node_Index)specializer->target_count;
        specializer->target[target] = *source;
        specializer->target_origins[target] = AST_NODE_INDEX_NONE;
        if (substitution == NULL) {
            specializer->target_origins[target] = specialize_origin(specializer, node);
        }
        specializer->target_count += 1;
        specializer->positions[node] = target;
        specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
        Ast_Node *copied = &specializer->target[target];

        // The texts of the round, or of the substitution.
        Str rewrite = specializer->rewrites[node];
        if (substitution == NULL) {
            specializer->rewrites[node] = STR_EMPTY;
        } else {
            rewrite = STR_EMPTY;
        }
        if (member != NULL && source->node_type == AST_NODE_TYPE_MEMBER_ACCESS &&
            specializer->bindings[source->last_child].target == member->loop) {
            // An error about the field points at the member ID.
            Str name = specialize_store(specializer, member->name,
                                        nodes[source->last_child].payload.identifier.name);
            if (name.bytes == NULL) {
                return false;
            }
            copied->node_type = AST_NODE_TYPE_FIELD_ACCESS;
            copied->payload.field_access.name = name;
        }
        // A member without the attribute leaves a call that says so, with texts for its
        // arguments.
        if (member != NULL && source->node_type == AST_NODE_TYPE_CALL &&
            specialize_is_attribute_call(specializer, node) &&
            specializer->bindings[source->first_child].target == member->loop) {
            Ast_Node_Index id = source->first_child;
            Ast_Node_Index attribute = nodes[id].next_sibling;
            // The error points at the attribute that the source names.
            Str name = nodes[attribute].payload.identifier.name;
            Str stored = specialize_store(specializer, name, name);
            if (stored.bytes == NULL) {
                return false;
            }
            // The arguments are copied after this node, from the tree of the round, so they are
            // noted here and changed after the copy, see below.
            specializer->rewrites[id] = member->name;
            specializer->rewrites[attribute] = stored;
        }
        if (member != NULL && source->node_type == AST_NODE_TYPE_IDENTIFIER &&
            rewrite.bytes != NULL) {
            copied->node_type = AST_NODE_TYPE_STRING_LITERAL;
            copied->payload.string_literal.text = rewrite;
            copied->result_count = AST_ATTRIBUTE_MISSING_MARK;
        }
        if (member != NULL && source->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION) {
            Ast_Node_Index leader = node;
            if (source->result_index > 0) {
                leader = ast_variable_leader(nodes, node);
            }
            Ast_Node_Index value = nodes[leader].last_child;
            if (nodes[leader].result_count > 1 &&
                specialize_is_attribute_call(specializer, value) &&
                specializer->bindings[nodes[value].first_child].target == member->loop &&
                specialize_attribute_use_find(specializer, value, member->field) !=
                    AST_NODE_INDEX_NONE) {
                // Each name is a definition of its own, with a value of its own.
                copied->result_count = 0;
                copied->result_index = 0;
                if (source->result_index > 0) {
                    assert(follower_count < SPECIALIZE_TYPE_PARAMETER_MAX);
                    Ast_Node_Index made = AST_NODE_INDEX_NONE;
                    if (not specialize_attribute_value_emit(specializer, value, member,
                                                            source->result_index, true, &made)) {
                        return false;
                    }
                    followers[follower_count] = target;
                    follower_values[follower_count] = made;
                    follower_count += 1;
                    specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
                }
            }
        }
        bool is_failed = false;
        switch (source->node_type) {
        case AST_NODE_TYPE_CALL:
            if (rewrite.bytes != NULL) {
                copied->payload.call.name = rewrite;
            }
            break;
        case AST_NODE_TYPE_SUBSCRIPT:
            // The value of a key of a map is read and set by a call, see `specialize_map_read` and
            // `specialize_map_write`.
            if (rewrite.bytes == NULL) {
                break;
            }
            // A component of a vector at a known index is its field.
            if (rewrite.bytes[0] == '.') {
                copied->node_type = AST_NODE_TYPE_FIELD_ACCESS;
                copied->payload.field_access.name = str_make(rewrite.bytes + 1, rewrite.length - 1);
                break;
            }
            copied->node_type = AST_NODE_TYPE_CALL;
            copied->payload.call.name = rewrite;
            // The call that sets a value through the address of the map gets the node of the
            // address right after it.
            if (specialize_takes_address(rewrite)) {
                if (specializer->target_count == specializer->target_max) {
                    specializer->number = (int64_t)specializer->target_max;
                    return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, rewrite);
                }
                Ast_Node_Index address = (Ast_Node_Index)specializer->target_count;
                specializer->target[address] = *copied;
                specializer->target[address].node_type = AST_NODE_TYPE_ADDRESS_OF;
                specializer->target[address].next_sibling = AST_NODE_INDEX_NONE;
                specializer->target_origins[address] = AST_NODE_INDEX_NONE;
                specializer->target_count += 1;
                specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
            }
            break;
        case AST_NODE_TYPE_SUBTRACTION:
        case AST_NODE_TYPE_MULTIPLICATION:
        case AST_NODE_TYPE_DIVISION:
        case AST_NODE_TYPE_ADDITION:
            // An operator of vectors is the call of the procedure that does it, with the operands
            // as its arguments.
            if (rewrite.bytes != NULL) {
                copied->node_type = AST_NODE_TYPE_CALL;
                copied->payload.call.name = rewrite;
            }
            break;
        case AST_NODE_TYPE_SUBTRACTION_ASSIGNMENT:
        case AST_NODE_TYPE_MULTIPLICATION_ASSIGNMENT:
        case AST_NODE_TYPE_DIVISION_ASSIGNMENT:
        case AST_NODE_TYPE_ADDITION_ASSIGNMENT: {
            if (rewrite.bytes == NULL) {
                break;
            }
            // The statement and after it the call, which `specialize_vector_assignment_link` links.
            // The node of the address of what is assigned to comes after the nodes of that, as
            // every address does, so it is made once they are copied.
            copied->node_type = AST_NODE_TYPE_CALL_STATEMENT;
            address_after = source->first_child;
            if (specializer->target_count == specializer->target_max) {
                specializer->number = (int64_t)specializer->target_max;
                return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, rewrite);
            }
            Ast_Node_Index call = (Ast_Node_Index)specializer->target_count;
            specializer->target[call] = *source;
            specializer->target[call].node_type = AST_NODE_TYPE_CALL;
            specializer->target[call].payload.call.name = rewrite;
            specializer->target_origins[call] = specializer->target_origins[target];
            specializer->target_count += 1;
            specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
            break;
        }
        case AST_NODE_TYPE_ASSIGNMENT: {
            // An assignment whose subscript becomes a call that sets a value is a call statement.
            // The subscript comes after it, so its text of the round is still there.
            Str set = specializer->rewrites[source->first_child];
            if (substitution == NULL && set.bytes != NULL && set.bytes[0] != '.' &&
                nodes[source->first_child].node_type == AST_NODE_TYPE_SUBSCRIPT) {
                copied->node_type = AST_NODE_TYPE_CALL_STATEMENT;
            }
            break;
        }
        case AST_NODE_TYPE_CAST:
        case AST_NODE_TYPE_TRANSMUTE:
            if (substitution != NULL) {
                rewrite = specialize_substitute(specializer, source->payload.cast.type_name,
                                                substitution, &is_failed);
            }
            if (rewrite.bytes != NULL) {
                copied->payload.cast.type_name = rewrite;
            }
            break;
        case AST_NODE_TYPE_CONSTANT_DEFINITION:
            if (substitution != NULL && node == start) {
                copied->payload.constant_definition.name = substitution->name;
            }
            break;
        case AST_NODE_TYPE_PROCEDURE:
        case AST_NODE_TYPE_PROCEDURE_TYPE:
            if (substitution != NULL) {
                rewrite = specialize_substitute(specializer, source->payload.procedure.return_type,
                                                substitution, &is_failed);
            }
            if (rewrite.bytes != NULL) {
                copied->payload.procedure.return_type = rewrite;
            }
            break;
        case AST_NODE_TYPE_STRUCT_LITERAL:
            if (substitution != NULL) {
                rewrite = specialize_substitute(specializer, source->payload.struct_literal.name,
                                                substitution, &is_failed);
            }
            if (rewrite.bytes != NULL) {
                copied->payload.struct_literal.name = rewrite;
            }
            break;
        case AST_NODE_TYPE_TYPE_NAME:
            if (substitution != NULL) {
                rewrite = specialize_substitute(specializer, source->payload.type_name.name,
                                                substitution, &is_failed);
            }
            if (rewrite.bytes != NULL) {
                copied->payload.type_name.name = rewrite;
            }
            break;
        default:
            break;
        }
        if (is_failed) {
            return false;
        }
        if (node == address_after) {
            if (specializer->target_count == specializer->target_max) {
                specializer->number = (int64_t)specializer->target_max;
                return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT,
                                       ast_definition_name(&nodes[start]));
            }
            Ast_Node_Index address = (Ast_Node_Index)specializer->target_count;
            specializer->target[address] = *source;
            specializer->target[address].node_type = AST_NODE_TYPE_ADDRESS_OF;
            specializer->target_origins[address] = AST_NODE_INDEX_NONE;
            specializer->target_count += 1;
            specializer->ends[node] = (Ast_Node_Index)specializer->target_count;
            address_after = AST_NODE_INDEX_NONE;
        }
    }

    // The links, past the nodes that are left out. A node that is replaced by the nodes of a type
    // only needs the link to its next sibling, which is the one of its type.
    for (Ast_Node_Index node = start; node < end; node += 1) {
        uint32_t mark = specializer->marks[node];
        if (mark == generation) {
            continue;
        }
        Ast_Node const *source = &nodes[node];
        Ast_Node_Index next = source->next_sibling;
        while (next != AST_NODE_INDEX_NONE && specializer->marks[next] == generation) {
            next = nodes[next].next_sibling;
        }
        Ast_Node_Index target = specializer->positions[node];
        // The nodes that replace one can be several in a row, and the link is after the last.
        if (mark == (generation | SPECIALIZE_MARK_REPLACED)) {
            target = specialize_chain_end(specializer, target);
        }
        if (next == AST_NODE_INDEX_NONE || (node == start && not is_span)) {
            specializer->target[target].next_sibling = AST_NODE_INDEX_NONE;
        } else {
            specializer->target[target].next_sibling = specializer->positions[next];
        }
        if (mark == (generation | SPECIALIZE_MARK_REPLACED)) {
            continue;
        }
        Ast_Node_Index first = AST_NODE_INDEX_NONE;
        Ast_Node_Index last = AST_NODE_INDEX_NONE;
        for (Ast_Node_Index child = source->first_child; child != AST_NODE_INDEX_NONE;
             child = nodes[child].next_sibling) {
            if (specializer->marks[child] == generation) {
                continue;
            }
            if (first == AST_NODE_INDEX_NONE) {
                first = specializer->positions[child];
            }
            last = specializer->positions[child];
            if (specializer->marks[child] == (generation | SPECIALIZE_MARK_REPLACED)) {
                last = specialize_chain_end(specializer, last);
            }
        }
        specializer->target[target].first_child = first;
        specializer->target[target].last_child = last;
        if (source->node_type == AST_NODE_TYPE_BLOCK) {
            Ast_Node_Index block_end = source->payload.block.end;
            assert(block_end > node);
            assert(block_end <= end);
            specializer->target[target].payload.block.end = specializer->ends[block_end - 1];
        }
    }

    // The assignments that became calls have other links than the nodes that they are copies of,
    // which are all made by now.
    for (Ast_Node_Index node = start; node < end; node += 1) {
        if (nodes[node].node_type == AST_NODE_TYPE_ASSIGNMENT &&
            specializer->marks[node] != generation &&
            specializer->marks[node] != (generation | SPECIALIZE_MARK_REPLACED) &&
            specializer->target[specializer->positions[node]].node_type ==
                AST_NODE_TYPE_CALL_STATEMENT) {
            specialize_map_write_link(specializer, node);
        }
        if (nodes[node].node_type != AST_NODE_TYPE_ASSIGNMENT &&
            specialize_vector_operation(nodes[node].node_type) != NULL &&
            specializer->marks[node] != generation &&
            specializer->marks[node] != (generation | SPECIALIZE_MARK_REPLACED) &&
            specializer->target[specializer->positions[node]].node_type ==
                AST_NODE_TYPE_CALL_STATEMENT) {
            specialize_vector_assignment_link(specializer, node);
        }
        // The address that `delete_key` is given is left out of its copy.
        if (nodes[node].node_type == AST_NODE_TYPE_CALL &&
            specializer->marks[node] != generation &&
            specializer->marks[node] != (generation | SPECIALIZE_MARK_REPLACED) &&
            str_equals(nodes[node].payload.call.name, STR("delete_key")) &&
            str_equals(specializer->target[specializer->positions[node]].payload.call.name,
                       STR("mu.map_delete_key"))) {
            specialize_map_delete_link(specializer, node);
        }
    }

    for (size_t i = 0; i < follower_count; i += 1) {
        specializer->target[followers[i]].first_child = follower_values[i];
        specializer->target[followers[i]].last_child =
            specialize_chain_end(specializer, follower_values[i]);
    }

    *copy = specializer->positions[start];
    return true;
}

/**
 * Makes the nodes of the type `text`, canonical and of the texts of the specialization, at the end
 * of the next tree, as the parser makes the nodes of a type: a pointer type for each caret and an
 * array type for each pair of brackets, each with the rest as its child, and a type name at the
 * end, whose name is the rest of the text, with its type arguments, which it has no nodes for. Each
 * node has the file and the source offset of `place`, the type parameter that the type replaces.
 * Sets `*root` to the first node. Returns false after it recorded an error.
 */
static bool specialize_type_nodes_emit(Specializer *specializer, Str text, Ast_Node const *place,
                                       Ast_Node_Index *root) {
    // A type that has no name is one type name with an empty one.
    Specialize_Type_Tokens tokens = {.count = 0, .is_valid = true};
    if (text.length > 0) {
        tokens = specialize_type_tokenize(text);
        assert(tokens.is_valid);
        assert(tokens.count > 0);
    }

    // The name of the last node is a part of the text, so a map is written as its struct first.
    if (tokens.has_map) {
        Specialize_Type_Text canonical = specialize_canonical(&tokens, 0, tokens.count);
        text = specialize_store(specializer, specialize_text_str(&canonical), text);
        if (text.bytes == NULL) {
            return false;
        }
        tokens = specialize_type_tokenize(text);
    }

    *root = AST_NODE_INDEX_NONE;
    Ast_Node_Index parent = AST_NODE_INDEX_NONE;
    size_t index = 0;
    // Every node consumes at least a token, so there are fewer nodes than tokens.
    for (size_t step = 0; step <= tokens.count && (index < tokens.count || tokens.count == 0);
         step += 1) {
        if (specializer->target_count == specializer->target_max) {
            specializer->number = (int64_t)specializer->target_max;
            return specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, text);
        }
        Ast_Node_Index node = (Ast_Node_Index)specializer->target_count;
        Ast_Node *made = &specializer->target[node];
        *made = (Ast_Node){
            .node_type = AST_NODE_TYPE_TYPE_NAME,
            .first_child = AST_NODE_INDEX_NONE,
            .last_child = AST_NODE_INDEX_NONE,
            .next_sibling = AST_NODE_INDEX_NONE,
            .source_offset = place->source_offset,
            .result_count = 0,
            .result_index = 0,
            .file = place->file,
        };
        specializer->target_origins[node] = AST_NODE_INDEX_NONE;
        specializer->target_count += 1;
        if (tokens.count == 0) {
            made->payload.type_name.name = STR("");
            *root = node;
            break;
        }

        bool is_last = false;
        char kind = tokens.tokens[index].kind;
        if (kind == '^') {
            made->node_type = AST_NODE_TYPE_POINTER_TYPE;
            index += 1;
        } else if (kind == '[') {
            made->node_type = AST_NODE_TYPE_ARRAY_TYPE;
            made->payload.array_type.length = 0;
            made->payload.array_type.length_kind = AST_ARRAY_LENGTH_OMITTED;
            index += 1;
            if (tokens.tokens[index].kind == 'w') {
                Str length = tokens.tokens[index].text;
                if (str_equals(length, STR("dynamic"))) {
                    made->payload.array_type.length_kind = AST_ARRAY_LENGTH_DYNAMIC;
                } else if (str_equals(length, STR("const"))) {
                    made->payload.array_type.length_kind = AST_ARRAY_LENGTH_INFERRED;
                } else {
                    // A length is the digits of a number that the analysis worked out, which
                    // fits in an `Int`.
                    int64_t value = 0;
                    for (size_t i = 0; i < length.length && value < INT64_MAX / 10; i += 1) {
                        value = value * 10 + (length.bytes[i] - '0');
                    }
                    made->payload.array_type.length = value;
                    made->payload.array_type.length_kind = AST_ARRAY_LENGTH_FIXED;
                }
                index += 1;
            }
            index += 1;
        } else {
            // The name and everything after it, which is its type arguments.
            Str name = tokens.tokens[index].text;
            made->payload.type_name.name =
                str_make(name.bytes, (size_t)(text.bytes + text.length - name.bytes));
            is_last = true;
        }
        if (parent == AST_NODE_INDEX_NONE) {
            *root = node;
        } else {
            specializer->target[parent].first_child = node;
            specializer->target[parent].last_child = node;
        }
        parent = node;
        if (is_last) {
            break;
        }
    }
    assert(*root != AST_NODE_INDEX_NONE);
    return true;
}

/**
 * Returns `text`, the text of a type, with each word that is a type parameter of `substitution`,
 * with or without `$`, replaced by its type, as a canonical text of the specialization, or a `Str`
 * whose `bytes` is NULL when it has no type parameter, so that the text stays a view of the source.
 * Sets `*is_failed` after it recorded an error.
 */
static Str specialize_substitute(Specializer *specializer, Str text,
                                 Specialize_Substitution const *substitution, bool *is_failed) {
    *is_failed = false;
    if (text.bytes == NULL) {
        return STR_EMPTY;
    }
    Specialize_Type_Tokens const tokens = specialize_type_tokenize(text);
    if (not tokens.is_valid) {
        return STR_EMPTY;
    }
    bool has_parameter = false;
    Specialize_Type_Text made = {.length = 0, .is_overflowed = false};
    for (size_t i = 0; i < tokens.count; i += 1) {
        Specialize_Type_Token token = tokens.tokens[i];
        Str part = token.text;
        if (token.kind == 'w') {
            Str word = token.text;
            if (word.bytes[0] == '$') {
                word = str_make(word.bytes + 1, word.length - 1);
            }
            for (size_t k = 0; k < substitution->count; k += 1) {
                if (str_equals(substitution->names[k], word)) {
                    part = substitution->arguments[k];
                    has_parameter = true;
                }
            }
        }
        specialize_text_append(&made, part);
        if (token.kind == ',') {
            specialize_text_append(&made, STR(" "));
        }
    }
    if (not has_parameter) {
        return STR_EMPTY;
    }
    if (made.is_overflowed) {
        specializer->number = SPECIALIZE_TYPE_TEXT_SIZE_BYTES;
        *is_failed = true;
        (void)specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, text);
        return STR_EMPTY;
    }
    Str stored = specialize_store(specializer, specialize_text_str(&made), text);
    *is_failed = stored.bytes == NULL;
    return stored;
}

/**
 * Writes the type of the value of `expression` of the tree of the round to `text`, as the text that
 * the type is written with. Returns false when the type is not known, which is the case for an
 * expression whose type depends on what it is given, such as `nil`, and for the call of a
 * polymorphic procedure, until it is specialized. The type follows the names and the expressions
 * that it is made of, `depth` of them so far, which is bounded.
 */
static bool specialize_expression_type(Specializer const *specializer, Ast_Node_Index expression,
                                       size_t depth, Specialize_Type_Text *text) {
    Ast_Node const *nodes = specializer->nodes;
    assert(expression < specializer->node_count);

    if (depth >= SPECIALIZE_TYPE_DEPTH_MAX) {
        return false;
    }
    Ast_Node const *node = &nodes[expression];
    Constant_Value constant = specializer->constants[expression];
    if (constant.status == CONSTANT_STATUS_OK) {
        char const *type = NULL;
        switch (constant_type_default(constant.type)) {
        case CONSTANT_TYPE_BOOL:
            type = "Bool";
            break;
        case CONSTANT_TYPE_BYTE:
            type = "Byte";
            break;
        case CONSTANT_TYPE_C_BOOL:
            type = "C_Bool";
            break;
        case CONSTANT_TYPE_C_DOUBLE:
            type = "C_Double";
            break;
        case CONSTANT_TYPE_C_FLOAT:
            type = "C_Float";
            break;
        case CONSTANT_TYPE_C_INT:
            type = "C_Int";
            break;
        case CONSTANT_TYPE_C_UINT:
            type = "C_UInt";
            break;
        case CONSTANT_TYPE_F32:
            type = "F32";
            break;
        case CONSTANT_TYPE_F64:
            type = "F64";
            break;
        case CONSTANT_TYPE_I8:
            type = "I8";
            break;
        case CONSTANT_TYPE_I16:
            type = "I16";
            break;
        case CONSTANT_TYPE_U8:
            type = "U8";
            break;
        case CONSTANT_TYPE_U16:
            type = "U16";
            break;
        case CONSTANT_TYPE_I32:
            type = "I32";
            break;
        case CONSTANT_TYPE_I64:
            type = "I64";
            break;
        case CONSTANT_TYPE_INT:
            type = "Int";
            break;
        case CONSTANT_TYPE_RUNE:
            type = "Rune";
            break;
        case CONSTANT_TYPE_STR:
            type = "Str";
            break;
        case CONSTANT_TYPE_U32:
            type = "U32";
            break;
        case CONSTANT_TYPE_U64:
            type = "U64";
            break;
        case CONSTANT_TYPE_UNTYPED_BOOL:
        case CONSTANT_TYPE_UNTYPED_FLOAT:
        case CONSTANT_TYPE_UNTYPED_INTEGER:
        case CONSTANT_TYPE_UNTYPED_RUNE:
        case CONSTANT_TYPE_UNTYPED_STRING:
            break;
        }
        if (type == NULL) {
            return false;
        }
        specialize_text_append(text, str_make(type, strlen(type)));
        return not text->is_overflowed;
    }

    switch (node->node_type) {
    case AST_NODE_TYPE_ADDITION:
    case AST_NODE_TYPE_BITWISE_XOR:
    case AST_NODE_TYPE_BITWISE_AND:
    case AST_NODE_TYPE_BITWISE_AND_NOT:
    case AST_NODE_TYPE_BITWISE_OR:
    case AST_NODE_TYPE_DIVISION:
    case AST_NODE_TYPE_MODULO:
    case AST_NODE_TYPE_REMAINDER:
    case AST_NODE_TYPE_MULTIPLICATION:
    case AST_NODE_TYPE_SUBTRACTION: {
        // The operands have one type, which an untyped constant takes from the other, as a member
        // of an enum that is written with a dot only does.
        Ast_Node_Index left = node->first_child;
        Ast_Node_Index right = nodes[left].next_sibling;
        // A vector times a number is a vector, on whichever side the vector is.
        if (node->node_type == AST_NODE_TYPE_MULTIPLICATION) {
            Ast_Node_Index const operands[2] = {left, right};
            for (size_t i = 0; i < 2; i += 1) {
                Specialize_Type_Text operand = {.length = 0, .is_overflowed = false};
                if (specialize_expression_type(specializer, operands[i], depth + 1, &operand) &&
                    ast_vector_dimension(specialize_text_str(&operand)) != 0) {
                    specialize_text_append(text, specialize_text_str(&operand));
                    return not text->is_overflowed;
                }
            }
        }
        Ast_Node_Index typed = left;
        if (specializer->constants[left].status == CONSTANT_STATUS_OK ||
            nodes[left].node_type == AST_NODE_TYPE_ENUM_LITERAL) {
            typed = right;
        }
        return specialize_expression_type(specializer, typed, depth + 1, text);
    }
    case AST_NODE_TYPE_SHIFT_LEFT:
    case AST_NODE_TYPE_SHIFT_RIGHT:
        // The number that is shifted gives the type, whatever the count is.
        return specialize_expression_type(specializer, node->first_child, depth + 1, text);
    case AST_NODE_TYPE_AND:
    case AST_NODE_TYPE_COMPARISON:
    case AST_NODE_TYPE_NOT:
    case AST_NODE_TYPE_OR:
        specialize_text_append(text, STR("Bool"));
        return not text->is_overflowed;
    case AST_NODE_TYPE_CAST:
    case AST_NODE_TYPE_TRANSMUTE:
        specialize_text_append(text, node->payload.cast.type_name);
        return not text->is_overflowed;
    case AST_NODE_TYPE_STRUCT_LITERAL:
        if (node->payload.struct_literal.name.bytes == NULL) {
            return false;
        }
        specialize_text_append(text, node->payload.struct_literal.name);
        return not text->is_overflowed;
    case AST_NODE_TYPE_ARRAY_LITERAL: {
        Ast_Node_Index type = node->first_child;
        if (nodes[type].payload.array_type.length_kind != AST_ARRAY_LENGTH_INFERRED) {
            return specialize_type_node_text(nodes, type, text);
        }
        // `[const]` is as long as the literal has elements.
        size_t count = 0;
        for (Ast_Node_Index element = nodes[type].next_sibling; element != AST_NODE_INDEX_NONE;
             element = nodes[element].next_sibling) {
            count += 1;
        }
        char digits[24] = {0};
        size_t length = 0;
        for (size_t value = count; length == 0 || value > 0; value /= 10) {
            digits[sizeof(digits) - 1 - length] = (char)('0' + value % 10);
            length += 1;
        }
        specialize_text_append(text, STR("["));
        specialize_text_append(text, str_make(digits + sizeof(digits) - length, length));
        specialize_text_append(text, STR("]"));
        return specialize_type_node_text(nodes, nodes[type].first_child, text);
    }
    case AST_NODE_TYPE_ADDRESS_OF: {
        Specialize_Type_Text operand = {.length = 0, .is_overflowed = false};
        if (not specialize_expression_type(specializer, node->first_child, depth + 1, &operand) ||
            operand.bytes[0] == '[') {
            return false;
        }
        specialize_text_append(text, STR("^"));
        specialize_text_append(text, specialize_text_str(&operand));
        return not text->is_overflowed;
    }
    case AST_NODE_TYPE_DEREFERENCE:
    case AST_NODE_TYPE_FIELD_ACCESS:
    case AST_NODE_TYPE_SLICE:
    case AST_NODE_TYPE_SUBSCRIPT: {
        // The member of an enum, such as `Color.RED`, has the enum as its type.
        Ast_Node_Index base = node->first_child;
        if (node->node_type == AST_NODE_TYPE_FIELD_ACCESS &&
            nodes[base].node_type == AST_NODE_TYPE_IDENTIFIER &&
            specializer->bindings[base].kind == SEMANTIC_BINDING_KIND_CONSTANT &&
            nodes[nodes[specializer->bindings[base].target].first_child].node_type ==
                AST_NODE_TYPE_ENUM_TYPE) {
            specialize_text_append(text,
                                   ast_definition_name(&nodes[specializer->bindings[base].target]));
            return not text->is_overflowed;
        }
        Specialize_Type_Text base_type = {.length = 0, .is_overflowed = false};
        if (not specialize_expression_type(specializer, base, depth + 1, &base_type)) {
            return false;
        }
        Str type = specialize_text_str(&base_type);
        if (node->node_type == AST_NODE_TYPE_SUBSCRIPT) {
            // The value of a key of a map has the type of the values of the map.
            Specialize_Type_Tokens const tokens = specialize_type_tokenize(type);
            if (tokens.is_valid && tokens.count > 4 && tokens.tokens[0].kind == 'w' &&
                str_equals(tokens.tokens[0].text, STR("mu.Map"))) {
                Specialize_Type_Text value = specialize_canonical(&tokens, 4, tokens.count - 1);
                specialize_text_append(text, specialize_text_str(&value));
                return not text->is_overflowed;
            }
        }
        if (node->node_type == AST_NODE_TYPE_DEREFERENCE) {
            if (type.length < 2 || type.bytes[0] != '^') {
                return false;
            }
            specialize_text_append(text, str_make(type.bytes + 1, type.length - 1));
            return not text->is_overflowed;
        }
        if (node->node_type != AST_NODE_TYPE_FIELD_ACCESS) {
            // A string is subscripted by the character, and sliced into a string.
            if (str_equals(type, STR("Str"))) {
                if (node->node_type == AST_NODE_TYPE_SUBSCRIPT) {
                    specialize_text_append(text, STR("Rune"));
                } else {
                    specialize_text_append(text, STR("Str"));
                }
                return not text->is_overflowed;
            }
            size_t close = 0;
            while (close < type.length && type.bytes[close] != ']') {
                close += 1;
            }
            if (type.bytes[0] != '[' || close == type.length) {
                return false;
            }
            Str element = str_make(type.bytes + close + 1, type.length - close - 1);
            if (node->node_type == AST_NODE_TYPE_SLICE) {
                specialize_text_append(text, STR("[]"));
            }
            specialize_text_append(text, element);
            return not text->is_overflowed;
        }
        // A field of a struct, which may be behind a pointer, because a field is read through one.
        if (type.length > 0 && type.bytes[0] == '^') {
            type = str_make(type.bytes + 1, type.length - 1);
        }
        Ast_Node_Index definition = specialize_definition_find(specializer, type);
        if (definition == AST_NODE_INDEX_NONE ||
            nodes[nodes[definition].first_child].node_type != AST_NODE_TYPE_STRUCT_TYPE ||
            ast_definition_is_polymorphic(nodes, definition)) {
            return false;
        }
        Str field_name = node->payload.field_access.name;
        for (Ast_Node_Index field = nodes[nodes[definition].first_child].first_child;
             field != AST_NODE_INDEX_NONE; field = nodes[field].next_sibling) {
            if (str_equals(nodes[field].payload.field.name, field_name)) {
                return specialize_type_node_text(nodes, nodes[field].first_child, text);
            }
        }
        return false;
    }
    case AST_NODE_TYPE_IDENTIFIER: {
        Semantic_Binding binding = specializer->bindings[expression];
        if (binding.kind == SEMANTIC_BINDING_KIND_NONE ||
            binding.kind == SEMANTIC_BINDING_KIND_JUMP_TARGET) {
            return false;
        }
        return specialize_definition_type(specializer, binding.target, depth + 1, text);
    }
    case AST_NODE_TYPE_CALL: {
        Semantic_Binding binding = specializer->bindings[expression];
        Str name = node->payload.call.name;
        if (binding.kind == SEMANTIC_BINDING_KIND_NONE) {
            // `last_element_of` gives an element, whose type is what follows the brackets.
            if (str_equals(name, STR("last_element_of"))) {
                Specialize_Type_Text sequence = {.length = 0, .is_overflowed = false};
                if (node->first_child == AST_NODE_INDEX_NONE ||
                    not specialize_expression_type(specializer, node->first_child, depth + 1,
                                                   &sequence)) {
                    return false;
                }
                Str whole = specialize_text_str(&sequence);
                size_t close = 0;
                while (close < whole.length && whole.bytes[close] != ']') {
                    close += 1;
                }
                if (close == whole.length || whole.bytes[0] != '[') {
                    return false;
                }
                specialize_text_append(text,
                                       str_make(whole.bytes + close + 1, whole.length - close - 1));
                return not text->is_overflowed;
            }
            // The call that a map literal starts with gives a map of its two types.
            if (str_equals(name, STR("map"))) {
                Ast_Node_Index key = node->first_child;
                specialize_text_append(text, STR("mu.Map("));
                if (not specialize_type_node_text(nodes, key, text)) {
                    return false;
                }
                specialize_text_append(text, STR(", "));
                if (not specialize_type_node_text(nodes, nodes[key].next_sibling, text)) {
                    return false;
                }
                specialize_text_append(text, STR(")"));
                return not text->is_overflowed;
            }
            // The built-in procedures that give one value.
            char const *type = NULL;
            Constant_Type converted = CONSTANT_TYPE_INT;
            if (str_equals(name, STR("length_of")) || str_equals(name, STR("last_index_of"))) {
                type = "Int";
            } else if (constant_int_conversion_find(name, &converted)) {
                if (converted == CONSTANT_TYPE_I32) {
                    type = "I32";
                } else if (converted == CONSTANT_TYPE_I8 || converted == CONSTANT_TYPE_I16) {
                    type = converted == CONSTANT_TYPE_I8 ? "I8" : "I16";
                } else {
                    type = converted == CONSTANT_TYPE_U8 ? "U8" : "U16";
                }
            } else if (str_equals(name, STR("str_to_c_str"))) {
                type = "C_Str";
            } else if (str_equals(name, STR("bytes_to_str"))) {
                type = "Str";
            } else if (str_equals(name, STR("make")) && node->first_child != AST_NODE_INDEX_NONE) {
                return specialize_type_node_text(nodes, node->first_child, text);
            }
            if (type == NULL) {
                return false;
            }
            specialize_text_append(text, str_make(type, strlen(type)));
            return not text->is_overflowed;
        }
        if (binding.kind != SEMANTIC_BINDING_KIND_CONSTANT) {
            return false;
        }
        Ast_Node_Index procedure = nodes[binding.target].first_child;
        if (nodes[procedure].node_type != AST_NODE_TYPE_PROCEDURE ||
            ast_definition_is_polymorphic(nodes, binding.target) ||
            ast_procedure_return_count(&nodes[procedure]) != 1) {
            return false;
        }
        specialize_text_append(text, ast_procedure_return_type_at(&nodes[procedure], 0));
        return not text->is_overflowed;
    }
    default:
        break;
    }
    return false;
}

void specialize_call_describe(Array_Slice nodes, Semantic_Result semantic, Str name,
                              Specialize_Call *call) {
    assert(call != NULL);

    // Static, because it has the plans of a round, which is too large for the stack. Only what
    // the types of expressions are found with is filled in.
    static Specializer typer;
    typer = (Specializer){
        .nodes = nodes.elements,
        .bindings = semantic.bindings.elements,
        .constants = semantic.constants.elements,
        .definitions = semantic.definitions,
        .node_count = nodes.length,
    };
    *call = (Specialize_Call){.procedure = STR_EMPTY, .note_length = 0};

    // The copies of a polymorphic definition have calls with the same name, of which the wrong
    // one is the one whose number of arguments is not that of its procedure.
    Ast_Node_Index found = AST_NODE_INDEX_NONE;
    Ast_Node_Index found_definition = AST_NODE_INDEX_NONE;
    for (Ast_Node_Index i = 0; i < nodes.length; i += 1) {
        Ast_Node const *node = &typer.nodes[i];
        if (node->node_type != AST_NODE_TYPE_CALL || node->payload.call.name.bytes != name.bytes) {
            continue;
        }
        Semantic_Binding binding = typer.bindings[i];
        Ast_Node_Index definition = AST_NODE_INDEX_NONE;
        if (binding.kind == SEMANTIC_BINDING_KIND_CONSTANT) {
            definition = binding.target;
        }
        found = i;
        found_definition = definition;
        if (definition == AST_NODE_INDEX_NONE) {
            break;
        }
        size_t parameter_count = 0;
        size_t value_count = 0;
        specialize_call_count_parameters(&typer, definition, &parameter_count, &value_count);
        size_t argument_count = 0;
        for (Ast_Node_Index argument = specialize_call_arguments(&typer, i);
             argument != AST_NODE_INDEX_NONE; argument = typer.nodes[argument].next_sibling) {
            argument_count += 1;
        }
        if (parameter_count != argument_count) {
            break;
        }
    }
    if (found != AST_NODE_INDEX_NONE) {
        specialize_call_note(&typer, found, found_definition, call);
    }
}

/**
 * Appends the place that an assignment stores in, as the source writes it: a name, a field of a
 * place, an element or what a pointer points to.
 */
static void specialize_results_note_target(Specializer const *specializer, Ast_Node_Index target,
                                           Specialize_Call *call) {
    Ast_Node const *nodes = specializer->nodes;
    // The places are inside of each other, so the walk goes in to the name, and then back out.
    Ast_Node_Index path[SPECIALIZE_TYPE_DEPTH_MAX] = {0};
    size_t depth = 0;
    Ast_Node_Index current = target;
    while (depth < SPECIALIZE_TYPE_DEPTH_MAX &&
           (nodes[current].node_type == AST_NODE_TYPE_FIELD_ACCESS ||
            nodes[current].node_type == AST_NODE_TYPE_SUBSCRIPT ||
            nodes[current].node_type == AST_NODE_TYPE_DEREFERENCE)) {
        path[depth] = current;
        depth += 1;
        current = nodes[current].first_child;
    }
    specialize_call_note_append(call, nodes[current].node_type == AST_NODE_TYPE_IDENTIFIER
                                          ? nodes[current].payload.identifier.name
                                          : STR("?"));
    for (size_t i = depth; i > 0; i -= 1) {
        Ast_Node const *place = &nodes[path[i - 1]];
        if (place->node_type == AST_NODE_TYPE_FIELD_ACCESS) {
            specialize_call_note_append(call, STR("."));
            specialize_call_note_append(call, place->payload.field_access.name);
        } else if (place->node_type == AST_NODE_TYPE_SUBSCRIPT) {
            specialize_call_note_append(call, STR("[...]"));
        } else {
            specialize_call_note_append(call, STR("^"));
        }
    }
}

/**
 * Fills in `call` for `statement`, a definition of variables or an assignment, whose value is
 * `value`. Returns false, with `call` not filled in, when the statement has as many names as it is
 * given values.
 */
static bool specialize_results_note(Specializer const *specializer, Ast_Node_Index statement,
                                    Ast_Node_Index value, Specialize_Call *call) {
    Ast_Node const *nodes = specializer->nodes;
    bool is_definition = nodes[statement].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION;
    size_t name_count = 1;
    if (is_definition && nodes[statement].result_count > 0) {
        name_count = nodes[statement].result_count;
    }

    // What is known about the values: how many there are, and the type of each.
    bool is_call = nodes[value].node_type == AST_NODE_TYPE_CALL;
    Semantic_Binding binding = specializer->bindings[value];
    Ast_Node_Index definition = AST_NODE_INDEX_NONE;
    Ast_Node_Index procedure = AST_NODE_INDEX_NONE;
    if (is_call && binding.kind == SEMANTIC_BINDING_KIND_CONSTANT &&
        nodes[nodes[binding.target].first_child].node_type == AST_NODE_TYPE_PROCEDURE) {
        definition = binding.target;
        procedure = nodes[definition].first_child;
    }
    Specialize_Type_Text first = {.length = 0, .is_overflowed = false};
    bool is_built_in_pair = is_call && binding.kind == SEMANTIC_BINDING_KIND_NONE &&
                            specialize_built_in_result_text(nodes[value].payload.call.name, 0,
                                                            &first);
    bool is_count_known = not is_call || procedure != AST_NODE_INDEX_NONE || is_built_in_pair;
    size_t value_count = 1;
    if (procedure != AST_NODE_INDEX_NONE) {
        value_count = ast_procedure_return_count(&nodes[procedure]);
    } else if (is_built_in_pair) {
        value_count = 2;
    }
    if (is_count_known && value_count == name_count) {
        return false;
    }

    *call = (Specialize_Call){.procedure = STR_EMPTY, .note_length = 0};
    if (definition != AST_NODE_INDEX_NONE) {
        call->procedure = ast_definition_name(&nodes[definition]);
    }
    specialize_call_note_append(call, is_call ? STR("the call gives ") : STR("the value is "));
    if (not is_count_known) {
        specialize_call_note_append(call, STR("another number of values"));
    } else if (value_count == 0) {
        specialize_call_note_append(call, STR("no value"));
    } else {
        specialize_call_note_append_count(call, value_count);
        specialize_call_note_append(call, value_count == 1 ? STR(" value: (") : STR(" values: ("));
        for (size_t i = 0; i < value_count; i += 1) {
            if (i > 0) {
                specialize_call_note_append(call, STR(", "));
            }
            Specialize_Type_Text type = {.length = 0, .is_overflowed = false};
            if (procedure != AST_NODE_INDEX_NONE) {
                specialize_call_note_append(call,
                                            ast_procedure_return_type_at(&nodes[procedure], i));
            } else if (is_built_in_pair
                           ? specialize_built_in_result_text(nodes[value].payload.call.name, i,
                                                             &type)
                           : specialize_expression_type(specializer, value, 0, &type)) {
                specialize_call_note_append(call, specialize_text_str(&type));
            } else {
                specialize_call_note_append(call, STR("?"));
            }
        }
        specialize_call_note_append(call, STR(")"));
    }

    specialize_call_note_append(call, STR(", and the left-hand side has "));
    specialize_call_note_append_count(call, name_count);
    specialize_call_note_append(call, name_count == 1 ? STR(" name: (") : STR(" names: ("));
    if (not is_definition) {
        specialize_results_note_target(specializer, nodes[statement].first_child, call);
    } else {
        specialize_call_note_append(call, nodes[statement].payload.variable_definition.name);
        size_t position = 1;
        for (Ast_Node_Index node = statement + 1;
             position < name_count && node < specializer->node_count; node += 1) {
            if (nodes[node].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
                nodes[node].result_index == position &&
                ast_variable_leader(nodes, node) == statement) {
                specialize_call_note_append(call, STR(", "));
                specialize_call_note_append(call, nodes[node].payload.variable_definition.name);
                position += 1;
            }
        }
    }
    specialize_call_note_append(call, STR(")"));
    return true;
}

/**
 * Returns the name of the definition in `written` that `name` is the name of, or that it is the
 * name of a copy of, as `add` is for `add(Int)`, and `name` itself when there is none.
 */
static Str specialize_written_name(Array_Slice written, Str name) {
    Ast_Node const *nodes = written.elements;
    size_t length = 0;
    while (length < name.length && name.bytes[length] != '(') {
        length += 1;
    }
    Str generic = str_make(name.bytes, length);
    for (size_t i = 0; length < name.length && i < written.length; i += 1) {
        if (nodes[i].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
            str_equals(ast_definition_name(&nodes[i]), generic)) {
            return ast_definition_name(&nodes[i]);
        }
    }
    return name;
}

/**
 * Appends `part` to the help of `fields`, as much of it as fits.
 */
static void specialize_fields_help_append(Specialize_Fields *fields, Str part) {
    size_t room = sizeof(fields->help) - fields->help_length;
    size_t count = part.length < room ? part.length : room;
    if (count > 0) {
        memcpy(fields->help + fields->help_length, part.bytes, count);
    }
    fields->help_length += count;
}

/**
 * Returns the default value of the type that is called `name`, as a source writes it, or an empty
 * text when the type has none that can be written.
 */
static Str specialize_default_of_name(Ast_Node const *tree, size_t node_count, Str name,
                                      Str *member) {
    char const *const zeros[] = {"Int",  "I8",    "I16",   "I32",    "I64", "U8", "U16", "U32",
                                 "U64",  "Byte",  "C_Int", "C_UInt"};
    for (size_t i = 0; i < sizeof(zeros) / sizeof(zeros[0]); i += 1) {
        if (str_equals(name, str_make(zeros[i], strlen(zeros[i])))) {
            return STR("0");
        }
    }
    if (str_equals(name, STR("F32")) || str_equals(name, STR("F64")) ||
        str_equals(name, STR("C_Float")) || str_equals(name, STR("C_Double"))) {
        return STR("0.0");
    }
    if (str_equals(name, STR("Bool"))) {
        return STR("false");
    }
    if (str_equals(name, STR("Str")) || str_equals(name, STR("C_Str"))) {
        return STR("\"\"");
    }
    if (str_equals(name, STR("Rune"))) {
        return STR("'\\x00'");
    }
    for (size_t i = 0; i < node_count; i += 1) {
        if (tree[i].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION ||
            not str_equals(ast_definition_name(&tree[i]), name)) {
            continue;
        }
        Ast_Node_Index value = tree[i].first_child;
        if (tree[value].node_type == AST_NODE_TYPE_STRUCT_TYPE) {
            return STR("{}");
        }
        if (tree[value].node_type == AST_NODE_TYPE_ENUM_TYPE) {
            // The first member, which is the default value of an enum.
            for (Ast_Node_Index child = tree[value].first_child; child != AST_NODE_INDEX_NONE;
                 child = tree[child].next_sibling) {
                if (tree[child].node_type == AST_NODE_TYPE_ENUM_MEMBER) {
                    *member = tree[child].payload.enum_member.name;
                    return STR(".");
                }
            }
        }
        break;
    }
    return STR_EMPTY;
}

/**
 * Appends the line of the example that gives `field` its default value, or says that the value is
 * for the reader to choose when its type has none that can be written.
 */
static void specialize_fields_help_field(Ast_Node const *tree, size_t node_count,
                                         Ast_Node_Index field, Specialize_Fields *fields) {
    specialize_fields_help_append(fields, STR("\n    "));
    specialize_fields_help_append(fields, tree[field].payload.field.name);
    specialize_fields_help_append(fields, STR(" = "));

    Ast_Node_Index type = tree[field].first_child;
    Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
    bool is_written = specialize_type_node_text(tree, type, &text);
    Str value = STR_EMPTY;
    Str member = STR_EMPTY;
    if (tree[type].node_type == AST_NODE_TYPE_POINTER_TYPE) {
        value = STR("nil");
    } else if (tree[type].node_type == AST_NODE_TYPE_TYPE_NAME) {
        value = specialize_default_of_name(tree, node_count, tree[type].payload.type_name.name,
                                           &member);
    } else if (tree[type].node_type == AST_NODE_TYPE_ARRAY_TYPE && is_written &&
               tree[type].payload.array_type.length_kind == AST_ARRAY_LENGTH_DYNAMIC) {
        // `[dynamic]Int` is the empty one. An array slice has no value that can be written.
        value = specialize_text_str(&text);
    }
    if (value.length == 0) {
        specialize_fields_help_append(fields, STR("<the value you want to use"));
        if (is_written) {
            specialize_fields_help_append(fields, STR(", of the type "));
            specialize_fields_help_append(fields, specialize_text_str(&text));
        }
        specialize_fields_help_append(fields, STR(">,"));
        return;
    }
    specialize_fields_help_append(fields, value);
    specialize_fields_help_append(fields, member);
    specialize_fields_help_append(fields, STR(","));
}

void specialize_fields_describe(Array_Slice nodes, Array_Slice written, Ast_Missing_Fields missing,
                                Specialize_Fields *fields) {
    assert(fields != NULL);
    assert(missing.count > 0);

    Ast_Node const *tree = nodes.elements;
    *fields = (Specialize_Fields){.name = STR_EMPTY, .last_field = STR_EMPTY, .note_length = 0};
    for (size_t i = 0; i < nodes.length; i += 1) {
        if (tree[i].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
            tree[i].first_child == missing.struct_type) {
            fields->name = specialize_written_name(written, ast_definition_name(&tree[i]));
            break;
        }
    }
    for (Ast_Node_Index field = tree[missing.struct_type].first_child;
         field != AST_NODE_INDEX_NONE; field = tree[field].next_sibling) {
        fields->last_field = tree[field].payload.field.name;
    }

    // The note is put together in the one of a call, which has the procedures that append to it.
    Specialize_Call text = {.procedure = STR_EMPTY, .note_length = 0};
    specialize_call_note_append(&text, missing.count == 1 ? STR("the field ") : STR("the fields "));
    for (size_t i = 0; i < missing.count; i += 1) {
        if (i > 0) {
            specialize_call_note_append(&text, i + 1 == missing.count ? STR(" and ") : STR(", "));
        }
        Ast_Node const *field = &tree[missing.fields[i]];
        specialize_call_note_append(&text, STR("'"));
        specialize_call_note_append(&text, field->payload.field.name);
        Specialize_Type_Text type = {.length = 0, .is_overflowed = false};
        if (specialize_type_node_text(tree, field->first_child, &type)) {
            specialize_call_note_append(&text, STR(": "));
            specialize_call_note_append(&text, specialize_text_str(&type));
        }
        specialize_call_note_append(&text, STR("'"));
    }
    specialize_call_note_append(&text, missing.count == 1
                                           ? STR(" is required, but was never given a value")
                                           : STR(" are required, but were never given values"));
    fields->note_length = text.note_length;
    memcpy(fields->note, text.note, text.note_length);

    specialize_fields_help_append(
        fields, STR("give the missing fields values, as here with their default values:\n"));
    specialize_fields_help_append(fields, fields->name);
    specialize_fields_help_append(fields, STR(" {\n    // ...the fields that you give already"));
    for (size_t i = 0; i < missing.count; i += 1) {
        specialize_fields_help_field(tree, nodes.length, missing.fields[i], fields);
    }
    specialize_fields_help_append(fields, STR("\n}\nor give no field at all, as in '"));
    specialize_fields_help_append(fields, fields->name);
    specialize_fields_help_append(fields, STR(" {}', so that every field has its default value"));
}

void specialize_results_describe(Array_Slice nodes, Semantic_Result semantic, Array_Slice written,
                                 Str subject, Specialize_Call *call) {
    assert(call != NULL);

    // Static for the reason that `specialize_call_describe` has.
    static Specializer typer;
    typer = (Specializer){
        .nodes = nodes.elements,
        .bindings = semantic.bindings.elements,
        .constants = semantic.constants.elements,
        .definitions = semantic.definitions,
        .node_count = nodes.length,
    };
    *call = (Specialize_Call){.procedure = STR_EMPTY, .note_length = 0};

    for (Ast_Node_Index i = 0; i < nodes.length; i += 1) {
        Ast_Node const *node = &typer.nodes[i];
        Ast_Node_Index value = AST_NODE_INDEX_NONE;
        if (node->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION && node->result_index == 0) {
            value = node->last_child;
        } else if (ast_node_type_is_assignment(node->node_type)) {
            value = typer.nodes[node->first_child].next_sibling;
        }
        if (value == AST_NODE_INDEX_NONE) {
            continue;
        }
        bool is_subject =
            typer.nodes[value].node_type == AST_NODE_TYPE_CALL
                ? typer.nodes[value].payload.call.name.bytes == subject.bytes
                : node->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION &&
                      node->payload.variable_definition.name.bytes == subject.bytes;
        // The copies of a polymorphic definition have statements with the same texts, of which
        // the wrong one is the one whose numbers are not the same.
        if (is_subject && specialize_results_note(&typer, i, value, call)) {
            if (call->procedure.bytes != NULL) {
                call->procedure = specialize_written_name(written, call->procedure);
            }
            return;
        }
    }
}

/**
 * Returns the first argument of `call` that the source writes, after the hidden context.
 */
static Ast_Node_Index specialize_call_arguments(Specializer const *specializer,
                                                Ast_Node_Index call) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index first = nodes[call].first_child;
    if (first != AST_NODE_INDEX_NONE && ast_argument_is_context(&nodes[first])) {
        return nodes[first].next_sibling;
    }
    return first;
}

/**
 * Counts the parameters of the procedure that `definition` defines which the source writes, in
 * `parameter_count`, and the ones among them that are not types, in `value_count`.
 */
static void specialize_call_count_parameters(Specializer const *specializer,
                                             Ast_Node_Index definition, size_t *parameter_count,
                                             size_t *value_count) {
    Ast_Node const *nodes = specializer->nodes;
    for (Ast_Node_Index parameter = nodes[nodes[definition].first_child].first_child;
         parameter != AST_NODE_INDEX_NONE &&
         nodes[parameter].node_type == AST_NODE_TYPE_PARAMETER;
         parameter = nodes[parameter].next_sibling) {
        if (ast_parameter_is_context(&nodes[parameter])) {
            continue;
        }
        *parameter_count += 1;
        if (not ast_parameter_is_type(nodes, parameter)) {
            *value_count += 1;
        }
    }
}

/**
 * Appends `part` to the note of `call`, as much of it as fits.
 */
static void specialize_call_note_append(Specialize_Call *call, Str part) {
    size_t room = sizeof(call->note) - call->note_length;
    size_t count = part.length < room ? part.length : room;
    if (count > 0) {
        memcpy(call->note + call->note_length, part.bytes, count);
    }
    call->note_length += count;
}

static void specialize_call_note_append_count(Specialize_Call *call, size_t count) {
    char digits[24] = {0};
    size_t length = 0;
    for (size_t value = count; length == 0 || value > 0; value /= 10) {
        digits[sizeof(digits) - 1 - length] = (char)('0' + value % 10);
        length += 1;
    }
    specialize_call_note_append(call, str_make(digits + sizeof(digits) - length, length));
}

/**
 * Fills in `call` for the call `node` of the procedure that `definition` defines, which is
 * `AST_NODE_INDEX_NONE` for a call of anything else, such as a built-in procedure.
 */
static void specialize_call_note(Specializer const *specializer, Ast_Node_Index node,
                                 Ast_Node_Index definition, Specialize_Call *call) {
    Ast_Node const *nodes = specializer->nodes;
    *call = (Specialize_Call){.procedure = STR_EMPTY, .note_length = 0};

    if (definition != AST_NODE_INDEX_NONE) {
        call->procedure = ast_definition_name(&nodes[definition]);
        size_t parameter_count = 0;
        size_t value_count = 0;
        specialize_call_count_parameters(specializer, definition, &parameter_count, &value_count);
        specialize_call_note_append(call, STR("the procedure takes "));
        specialize_call_note_append_count(call, value_count);
        specialize_call_note_append(call, value_count == 1 ? STR(" argument") : STR(" arguments"));
        if (value_count != parameter_count) {
            specialize_call_note_append(call, STR(", or "));
            specialize_call_note_append_count(call, parameter_count);
            specialize_call_note_append(call, STR(" with the types"));
        }
        specialize_call_note_append(call, STR(", and "));
    }

    size_t argument_count = 0;
    for (Ast_Node_Index argument = specialize_call_arguments(specializer, node);
         argument != AST_NODE_INDEX_NONE; argument = nodes[argument].next_sibling) {
        argument_count += 1;
    }
    // A call of a value, such as a variable that holds a procedure, has no definition to show, and
    // the type of the value says what it takes.
    Semantic_Binding binding = specializer->bindings[node];
    Specialize_Type_Text callee = {.length = 0, .is_overflowed = false};
    if (definition == AST_NODE_INDEX_NONE && binding.kind != SEMANTIC_BINDING_KIND_NONE &&
        specialize_definition_type(specializer, binding.target, 0, &callee)) {
        specialize_call_note_append(call, STR("what is called is a "));
        specialize_call_note_append(call, specialize_text_str(&callee));
        specialize_call_note_append(call, STR(", and "));
    }
    specialize_call_note_append(call, STR("the call gives "));
    if (argument_count == 0) {
        specialize_call_note_append(call, STR("none"));
        return;
    }
    specialize_call_note_append_count(call, argument_count);
    specialize_call_note_append(call, STR(": ("));
    for (Ast_Node_Index argument = specialize_call_arguments(specializer, node);
         argument != AST_NODE_INDEX_NONE; argument = nodes[argument].next_sibling) {
        if (argument != specialize_call_arguments(specializer, node)) {
            specialize_call_note_append(call, STR(", "));
        }
        Specialize_Type_Text type = {.length = 0, .is_overflowed = false};
        Constant_Value constant = specializer->constants[argument];
        bool is_constant = constant.status == CONSTANT_STATUS_OK;
        if (is_constant && constant.type == CONSTANT_TYPE_UNTYPED_BOOL) {
            specialize_call_note_append(call, STR("untyped Bool"));
        } else if (is_constant && constant.type == CONSTANT_TYPE_UNTYPED_FLOAT) {
            specialize_call_note_append(call, STR("untyped float"));
        } else if (is_constant && constant.type == CONSTANT_TYPE_UNTYPED_INTEGER) {
            specialize_call_note_append(call, STR("untyped integer"));
        } else if (is_constant && constant.type == CONSTANT_TYPE_UNTYPED_RUNE) {
            specialize_call_note_append(call, STR("untyped rune"));
        } else if (is_constant && constant.type == CONSTANT_TYPE_UNTYPED_STRING) {
            specialize_call_note_append(call, STR("untyped string"));
        } else if (nodes[argument].node_type == AST_NODE_TYPE_NIL_LITERAL) {
            specialize_call_note_append(call, STR("nil"));
        } else if (specialize_expression_type(specializer, argument, 0, &type)) {
            specialize_call_note_append(call, specialize_text_str(&type));
        } else {
            // A type that depends on where the value is, such as that of `.RED`.
            specialize_call_note_append(call, STR("?"));
        }
    }
    specialize_call_note_append(call, STR(")"));
}

/**
 * Writes the type of the value at `result_index` of a call of the built-in procedure `name` that
 * gives two values, which are what it made and a `Bool` that says whether it could, to `text`.
 * Returns false when `name` is not such a procedure, or it has no value at `result_index`, or the
 * text does not fit.
 */
static bool specialize_built_in_result_text(Str name, size_t result_index,
                                            Specialize_Type_Text *text) {
    // The first of the two values, the second of which says whether the first was made.
    Str first = STR_EMPTY;
    Constant_C_Conversion const *conversion = constant_c_conversion_find(name);
    if (conversion != NULL) {
        first = str_make(conversion->result_name, strlen(conversion->result_name));
    } else if (str_equals(name, STR("try_int_to_byte"))) {
        first = STR("Byte");
    } else if (str_equals(name, STR("try_str_to_int"))) {
        first = STR("Int");
    }
    if (first.length == 0 || result_index > 1) {
        return false;
    }
    specialize_text_append(text, result_index == 0 ? first : STR("Bool"));
    return not text->is_overflowed;
}

/**
 * Writes the type of what `target` declares, a definition, a parameter or the iterator of a for
 * statement, to `text`, as `specialize_expression_type` does for an expression, which it and this
 * call each other for, `depth` deep.
 */
static bool specialize_definition_type(Specializer const *specializer, Ast_Node_Index target,
                                       size_t depth, Specialize_Type_Text *text) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node const *node = &nodes[target];
    if (depth >= SPECIALIZE_TYPE_DEPTH_MAX) {
        return false;
    }

    switch (node->node_type) {
    case AST_NODE_TYPE_PARAMETER:
        return specialize_type_node_text(nodes, node->first_child, text);
    case AST_NODE_TYPE_FOR_STATEMENT: {
        // The iterator of a range is an `Int`, and the one of a sequence is an element of it.
        Ast_Node_Index sequence = node->first_child;
        if (nodes[sequence].node_type == AST_NODE_TYPE_RANGE) {
            specialize_text_append(text, STR("Int"));
            return not text->is_overflowed;
        }
        Specialize_Type_Text sequence_type = {.length = 0, .is_overflowed = false};
        if (not specialize_expression_type(specializer, sequence, depth + 1, &sequence_type)) {
            return false;
        }
        Str type = specialize_text_str(&sequence_type);
        if (str_equals(type, STR("Str"))) {
            specialize_text_append(text, STR("Rune"));
            return not text->is_overflowed;
        }
        size_t close = 0;
        while (close < type.length && type.bytes[close] != ']') {
            close += 1;
        }
        if (type.bytes[0] != '[' || close == type.length) {
            return false;
        }
        specialize_text_append(text, str_make(type.bytes + close + 1, type.length - close - 1));
        return not text->is_overflowed;
    }
    case AST_NODE_TYPE_CONSTANT_DEFINITION: {
        Ast_Node_Index value = node->first_child;
        Ast_Node_Type value_type = nodes[value].node_type;
        if (value_type == AST_NODE_TYPE_PROCEDURE || ast_node_type_is_declaration(value_type)) {
            return false;
        }
        // A typed constant has its type after its value.
        if (nodes[value].next_sibling != AST_NODE_INDEX_NONE) {
            return specialize_type_node_text(nodes, nodes[value].next_sibling, text);
        }
        return specialize_expression_type(specializer, value, depth + 1, text);
    }
    case AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION:
    case AST_NODE_TYPE_VARIABLE_DEFINITION: {
        Ast_Node_Index value = node->first_child;
        // The attributes of a global variable come before its type.
        while (value != AST_NODE_INDEX_NONE &&
               nodes[value].node_type == AST_NODE_TYPE_ATTRIBUTE) {
            value = nodes[value].next_sibling;
        }
        if (value == AST_NODE_INDEX_NONE) {
            // A name of the values of a call after the first, whose type is the one that the
            // procedure returns at its place.
            if (node->node_type != AST_NODE_TYPE_VARIABLE_DEFINITION || node->result_index == 0) {
                return false;
            }
            Ast_Node_Index call = nodes[ast_variable_leader(nodes, target)].first_child;
            Semantic_Binding binding = specializer->bindings[call];
            // The second value of a key of a map says whether the map has the key.
            if (nodes[call].node_type == AST_NODE_TYPE_SUBSCRIPT && node->result_index == 1 &&
                specialize_is_map(specializer, nodes[call].first_child)) {
                specialize_text_append(text, STR("Bool"));
                return not text->is_overflowed;
            }
            if (nodes[call].node_type == AST_NODE_TYPE_CALL &&
                binding.kind == SEMANTIC_BINDING_KIND_NONE) {
                return specialize_built_in_result_text(nodes[call].payload.call.name,
                                                       node->result_index, text);
            }
            if (nodes[call].node_type != AST_NODE_TYPE_CALL ||
                binding.kind != SEMANTIC_BINDING_KIND_CONSTANT ||
                ast_definition_is_polymorphic(nodes, binding.target)) {
                return false;
            }
            Ast_Node const *procedure = &nodes[nodes[binding.target].first_child];
            if (procedure->node_type != AST_NODE_TYPE_PROCEDURE ||
                ast_procedure_return_count(procedure) <= node->result_index) {
                return false;
            }
            specialize_text_append(text, ast_procedure_return_type_at(procedure,
                                                                      node->result_index));
            return not text->is_overflowed;
        }
        Ast_Node_Type value_type = nodes[value].node_type;
        bool is_type = value_type == AST_NODE_TYPE_TYPE_NAME ||
                       value_type == AST_NODE_TYPE_POINTER_TYPE ||
                       value_type == AST_NODE_TYPE_ARRAY_TYPE ||
                       value_type == AST_NODE_TYPE_PROCEDURE_TYPE;
        if (is_type) {
            // `[const]` is the length of the literal that the variable is given.
            Ast_Node_Index literal = nodes[value].next_sibling;
            if (value_type == AST_NODE_TYPE_ARRAY_TYPE &&
                nodes[value].payload.array_type.length_kind == AST_ARRAY_LENGTH_INFERRED &&
                literal != AST_NODE_INDEX_NONE) {
                return specialize_expression_type(specializer, literal, depth + 1, text);
            }
            return specialize_type_node_text(nodes, value, text);
        }
        // The first of several names of the values of a call has the first type.
        if (node->node_type == AST_NODE_TYPE_VARIABLE_DEFINITION && node->result_count > 1) {
            Semantic_Binding binding = specializer->bindings[value];
            if (nodes[value].node_type == AST_NODE_TYPE_SUBSCRIPT) {
                return specialize_expression_type(specializer, value, depth + 1, text);
            }
            if (nodes[value].node_type == AST_NODE_TYPE_CALL &&
                binding.kind == SEMANTIC_BINDING_KIND_NONE) {
                return specialize_built_in_result_text(nodes[value].payload.call.name, 0, text);
            }
            if (nodes[value].node_type != AST_NODE_TYPE_CALL ||
                binding.kind != SEMANTIC_BINDING_KIND_CONSTANT ||
                ast_definition_is_polymorphic(nodes, binding.target)) {
                return false;
            }
            Ast_Node const *procedure = &nodes[nodes[binding.target].first_child];
            if (procedure->node_type != AST_NODE_TYPE_PROCEDURE ||
                ast_procedure_return_count(procedure) < 1) {
                return false;
            }
            specialize_text_append(text, ast_procedure_return_type_at(procedure, 0));
            return not text->is_overflowed;
        }
        return specialize_expression_type(specializer, value, depth + 1, text);
    }
    default:
        break;
    }
    return false;
}

/**
 * Writes the text of the type node `type` to `text`, as it is written: the carets and the brackets
 * of its pointer and array types, and the name at the end, with its type arguments. Returns false
 * for a node that is not a type, or a type that does not fit.
 */
static bool specialize_type_node_text(Ast_Node const *nodes, Ast_Node_Index type,
                                      Specialize_Type_Text *text) {
    // Each step goes down one level, and a type is no deeper than the blocks are.
    for (size_t depth = 0; depth < AST_BLOCK_DEPTH_MAX && type != AST_NODE_INDEX_NONE;
         depth += 1) {
        Ast_Node const *node = &nodes[type];
        if (node->node_type == AST_NODE_TYPE_TYPE_NAME) {
            specialize_text_append(text, node->payload.type_name.name);
            return not text->is_overflowed;
        }
        if (node->node_type == AST_NODE_TYPE_POINTER_TYPE) {
            specialize_text_append(text, STR("^"));
        } else if (node->node_type == AST_NODE_TYPE_ARRAY_TYPE) {
            switch (node->payload.array_type.length_kind) {
            case AST_ARRAY_LENGTH_DYNAMIC:
                specialize_text_append(text, STR("[dynamic]"));
                break;
            case AST_ARRAY_LENGTH_INFERRED:
                specialize_text_append(text, STR("[const]"));
                break;
            case AST_ARRAY_LENGTH_OMITTED:
                specialize_text_append(text, STR("[]"));
                break;
            case AST_ARRAY_LENGTH_CONSTANT:
            case AST_ARRAY_LENGTH_FIXED: {
                // The analysis made a constant length a number, see `AST_ARRAY_LENGTH_CONSTANT`.
                char digits[24] = {0};
                size_t length = 0;
                uint64_t value = (uint64_t)node->payload.array_type.length;
                for (; length == 0 || value > 0; value /= 10) {
                    digits[sizeof(digits) - 1 - length] = (char)('0' + value % 10);
                    length += 1;
                }
                specialize_text_append(text, STR("["));
                specialize_text_append(text, str_make(digits + sizeof(digits) - length, length));
                specialize_text_append(text, STR("]"));
                break;
            }
            }
        } else {
            return false;
        }
        type = node->first_child;
    }
    return false;
}

/**
 * Gives the tokens of `map[K]V` in `tokens` the ones of `mu.Map(K, V)`, which is what a map is. The
 * type of the keys is one word, and the type of the values ends at its name, or at the `)` of the
 * type arguments of its name, where the `)` of every map whose values it is the type of follows.
 */
static void specialize_type_tokens_expand_maps(Specialize_Type_Tokens *tokens) {
    Specialize_Type_Tokens expanded = {.count = 0, .is_valid = true, .has_map = false};
    // The depth in parentheses of each map whose values are not all read yet.
    size_t open[SPECIALIZE_TYPE_TOKEN_MAX];
    size_t open_count = 0;
    size_t depth = 0;
    for (size_t i = 0; i < tokens->count; i += 1) {
        Specialize_Type_Token token = tokens->tokens[i];
        // A map is written with as many tokens as its struct and the `)` that closes it.
        if (expanded.count + 5 + open_count > SPECIALIZE_TYPE_TOKEN_MAX) {
            tokens->is_valid = false;
            return;
        }
        if (token.kind == 'w' && str_equals(token.text, STR("map")) && i + 3 < tokens->count &&
            tokens->tokens[i + 1].kind == '[' && tokens->tokens[i + 3].kind == ']') {
            expanded.tokens[expanded.count] =
                (Specialize_Type_Token){.text = STR("mu.Map"), .kind = 'w'};
            expanded.tokens[expanded.count + 1] =
                (Specialize_Type_Token){.text = STR("("), .kind = '('};
            expanded.tokens[expanded.count + 2] = tokens->tokens[i + 2];
            expanded.tokens[expanded.count + 3] =
                (Specialize_Type_Token){.text = STR(","), .kind = ','};
            expanded.count += 4;
            expanded.has_map = true;
            open[open_count] = depth;
            open_count += 1;
            i += 3;
            continue;
        }
        expanded.tokens[expanded.count] = token;
        expanded.count += 1;
        if (token.kind == '(') {
            depth += 1;
        } else if (token.kind == ')' && depth > 0) {
            depth -= 1;
        }
        bool is_end = token.kind == ')' ||
                      (token.kind == 'w' &&
                       (i + 1 == tokens->count || tokens->tokens[i + 1].kind != '('));
        while (is_end && open_count > 0 && open[open_count - 1] == depth) {
            expanded.tokens[expanded.count] =
                (Specialize_Type_Token){.text = STR(")"), .kind = ')'};
            expanded.count += 1;
            open_count -= 1;
        }
    }
    if (expanded.has_map) {
        *tokens = expanded;
    }
}

/**
 * Splits `text`, the text of a type, into its tokens, see `Specialize_Type_Token`. Spaces and tabs
 * between them are left out, and `map[K]V` is read as `mu.Map(K, V)`.
 */
static Specialize_Type_Tokens specialize_type_tokenize(Str text) {
    Specialize_Type_Tokens tokens = {.count = 0, .is_valid = text.length > 0, .has_map = false};
    size_t i = 0;
    // Every step consumes a character, so there are fewer steps than characters.
    while (i < text.length && tokens.is_valid) {
        char character = text.bytes[i];
        if (character == ' ' || character == '\t') {
            i += 1;
            continue;
        }
        if (tokens.count == SPECIALIZE_TYPE_TOKEN_MAX) {
            tokens.is_valid = false;
            break;
        }
        bool is_word_byte = (character >= 'a' && character <= 'z') ||
                            (character >= 'A' && character <= 'Z') ||
                            (character >= '0' && character <= '9') || character == '_' ||
                            character == '.' || character == '$';
        if (is_word_byte) {
            size_t start = i;
            while (i < text.length &&
                   ((text.bytes[i] >= 'a' && text.bytes[i] <= 'z') ||
                    (text.bytes[i] >= 'A' && text.bytes[i] <= 'Z') ||
                    (text.bytes[i] >= '0' && text.bytes[i] <= '9') || text.bytes[i] == '_' ||
                    text.bytes[i] == '.' || text.bytes[i] == '$')) {
                i += 1;
            }
            tokens.tokens[tokens.count] = (Specialize_Type_Token){
                .text = str_make(text.bytes + start, i - start),
                .kind = 'w',
            };
            tokens.count += 1;
            continue;
        }
        if (character != '^' && character != '[' && character != ']' && character != '(' &&
            character != ')' && character != ',') {
            tokens.is_valid = false;
            break;
        }
        tokens.tokens[tokens.count] = (Specialize_Type_Token){
            .text = str_make(text.bytes + i, 1),
            .kind = character,
        };
        tokens.count += 1;
        i += 1;
    }
    if (tokens.is_valid) {
        specialize_type_tokens_expand_maps(&tokens);
    }
    return tokens;
}

/**
 * Returns the canonical text of the tokens from `start` up to `end`, see
 * `specialize_type_text_process`.
 */
static Specialize_Type_Text specialize_canonical(Specialize_Type_Tokens const *tokens,
                                                 size_t start, size_t end) {
    Specialize_Type_Text text = {.length = 0, .is_overflowed = false};
    for (size_t i = start; i < end && i < tokens->count; i += 1) {
        specialize_text_append(&text, tokens->tokens[i].text);
        if (tokens->tokens[i].kind == ',') {
            specialize_text_append(&text, STR(" "));
        }
    }
    return text;
}

/**
 * Returns the definition of the tree of the round that is called `name`, or `AST_NODE_INDEX_NONE`.
 */
static Ast_Node_Index specialize_definition_find(Specializer const *specializer, Str name) {
    Name_Table_Entry const *entry = name_table_find(specializer->definitions, name);
    if (entry == NULL ||
        specializer->nodes[entry->value].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION) {
        return AST_NODE_INDEX_NONE;
    }
    return entry->value;
}

/**
 * Returns the index after the last node of `definition`, a child of the module of the tree of the
 * round, which is the next node that is a child of a module, or a module, or the end of the tree.
 * The nodes of a definition are made after it and before the next one.
 */
static Ast_Node_Index specialize_definition_end(Specializer const *specializer,
                                                Ast_Node_Index definition) {
    Ast_Node const *nodes = specializer->nodes;
    Ast_Node_Index end = definition + 1;
    while (end < specializer->node_count) {
        Ast_Node_Type node_type = nodes[end].node_type;
        if (node_type == AST_NODE_TYPE_CONSTANT_DEFINITION ||
            node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION ||
            node_type == AST_NODE_TYPE_FOREIGN_IMPORT || node_type == AST_NODE_TYPE_IMPORT ||
            node_type == AST_NODE_TYPE_MODULE) {
            break;
        }
        end += 1;
    }
    return end;
}

/**
 * Returns the origin of `node` of the tree of the round, see `Specialize_Result`.
 */
static Ast_Node_Index specialize_origin(Specializer const *specializer, Ast_Node_Index node) {
    if (specializer->origins == NULL) {
        return node;
    }
    return specializer->origins[node];
}

/**
 * Writes `text` to the texts of the specialization, with `source`, the text of a source that it is
 * made of, or an empty `Str`, and returns it as a view of them. Returns a `Str` whose `bytes` is
 * NULL after it recorded the error that they are full.
 */
static Str specialize_store(Specializer *specializer, Str text, Str source) {
    Specialize_Texts *texts = specializer->texts;
    if (text.length > texts->size_bytes - texts->length ||
        texts->entry_count == texts->entry_count_max) {
        specializer->number = (int64_t)texts->size_bytes;
        (void)specialize_fail(specializer, SPECIALIZE_STATUS_LIMIT, source);
        return STR_EMPTY;
    }
    char *place = texts->bytes + texts->length;
    memcpy(place, text.bytes, text.length);
    texts->length += text.length;
    Str stored = str_make(place, text.length);
    texts->entries[texts->entry_count] = (Specialize_Text){
        .text = stored,
        .source = source,
    };
    texts->entry_count += 1;
    return stored;
}

/**
 * Appends `part` to `text`, which is not valid any more when it does not fit.
 */
static void specialize_text_append(Specialize_Type_Text *text, Str part) {
    if (text->is_overflowed || part.length > sizeof(text->bytes) - text->length) {
        text->is_overflowed = true;
        return;
    }
    memcpy(text->bytes + text->length, part.bytes, part.length);
    text->length += part.length;
}

/**
 * Returns `text` as a view of its bytes, which is good as long as it is.
 */
static Str specialize_text_str(Specialize_Type_Text const *text) {
    return str_make(text->bytes, text->length);
}

/**
 * Records the first error and returns false, so that a caller can report failure in one line.
 */
static bool specialize_fail(Specializer *specializer, Specialize_Status status, Str subject) {
    assert(status != SPECIALIZE_STATUS_OK);

    if (specializer->status == SPECIALIZE_STATUS_OK) {
        specializer->status = status;
        specializer->subject = subject;
    }
    return false;
}
