#include <assert.h>
#include <iso646.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mialu/array_slice.h>
#include <mialu/ast.h>
#include <mialu/common_types.h>
#include <mialu/name_table.h>
#include <mialu/package.h>
#include <mialu/parser.h>
#include <mialu/process.h>
#include <mialu/str.h>
#include <mialu/tokenizer.h>

// The indentation of a line that is not indented, which is where an import starts.
static uint32_t const PACKAGE_INDENTATION_LEVEL_TOP = 0;

enum {
    /**
     * The longest path of a file or a folder, with the zero after it.
     */
    PACKAGE_PATH_SIZE_BYTES_MAX = 4096,
    /**
     * How many `import foreign js` of the files are remembered, to leave out the ones that are the
     * same as one of an earlier file.
     */
    PACKAGE_FOREIGN_IMPORT_COUNT_MAX = 32,
};

/**
 * The names of the packages that one file imports, which it writes with a dot before the names of
 * their definitions. There is one for each package, and there are no more packages than files.
 */
typedef struct {
    Str names[PACKAGE_FILE_COUNT_MAX + 1];
    size_t count;
} Package_Names;

/**
 * What giving the definitions of a package their new names needs: where the new names go, the
 * package name, and the table of the names of the definitions of the package, which are the names
 * that a reference is looked for among.
 */
typedef struct {
    Packages *packages;
    Str prefix;
    Name_Table definitions;
    size_t origin_count_max;
    bool is_full;
} Package_Mangling;

static void           package_definitions_add     (Name_Table *definitions, Ast_Node const *nodes,
                                                   Ast_Node_Index module);
static size_t         package_definitions_count   (Ast_Node const *nodes, Ast_Node_Index module);
static Package_Result package_file_check          (Ast_Node const *nodes, size_t start, size_t end,
                                                   Package_Names const *imported,
                                                   Name_Table definitions,
                                                   bool is_shadow_checked);
static Package_Result package_file_parse          (Packages *packages, Package_Load const *load,
                                                   size_t index, size_t node_start,
                                                   size_t *node_end);
static char          *package_file_path_make      (Str prefix, Str name, Str suffix);
static bool           package_file_read           (char const *path, size_t size_bytes_max,
                                                   Str *source);
static Package_Result package_file_tokenize       (Package_File *file, size_t token_count_max);
static Package_Result package_folder_load         (Packages *packages, Package_Load const *load,
                                                   Str folder, Str excluded, Str name_wanted,
                                                   Str import_text);
static Package_Result package_import              (Packages *packages, Package_Load const *load,
                                                   Str import_text, bool is_from_library,
                                                   size_t depth);
static void           package_imported_names      (Packages const *packages, Token const *tokens,
                                                   size_t count, Package_Names *names);
static bool           package_imports_has         (Package_File const *file, Str import_text);
static Package_Result package_imports_load        (Packages *packages, Package_Load const *load,
                                                   Token const *tokens, size_t count,
                                                   bool is_from_library, size_t depth);
static bool           package_is_name_byte        (char byte_value);
static Package_Result package_library_file_load   (Packages *packages, Package_Load const *load,
                                                   Str path, Str import_text);
static bool           package_is_sibling_import   (Packages const *packages,
                                                   Package_Unit const *unit,
                                                   Package_Unit const *other);
static Package_Status package_mangle              (Package_Mangling *mangling, Ast_Node *nodes,
                                                   size_t start, size_t end);
static Str            package_mangle_name         (Package_Mangling *mangling, Str name);
static Str            package_mangle_text         (Package_Mangling *mangling, Str text);
static bool           package_names_has           (Package_Mangling const *mangling, Str name);
static bool           package_path_valid          (Str path);
static Str            package_source_name         (Str source);
static void           package_tokens_qualify      (Token *tokens, size_t *count,
                                                   Package_Names const *names);
static Str            package_tokens_package_name (Token const *tokens, size_t count);
static bool           package_tokens_use_map      (Token const *tokens, size_t count);
static bool           package_tokens_use_vector   (Token const *tokens, size_t count);
static Package_Result package_unit_finish         (Packages *packages, Package_Load const *load,
                                                   Package_Unit const *unit);
static Package_Result package_unit_name_check     (Packages *packages, size_t unit_index);

Packages packages_make(char const *library_directory) {
    Packages packages = {
        .file_count = 0,
        .unit_count = 0,
        .order_count = 0,
        .program_file_count = 0,
        .program_name = STR_EMPTY,
        .program_source = STR_EMPTY,
        .names = NULL,
        .names_length = 0,
        .origins = NULL,
        .origin_count = 0,
        .folder_names = NULL,
        .folder_entries = NULL,
        .library_directories = {NULL, library_directory},
        .executable_library = NULL,
        .imported_end = 0,
    };

    // The directory `lib` next to the compiler is the library of a release. It is looked in first,
    // so that a release is not changed by the sources of the project that it was built from.
    char directory[PACKAGE_PATH_SIZE_BYTES_MAX] = {0};
    Str executable = process_executable_directory(
        array_slice_make(directory, sizeof(directory) - sizeof("/lib")));
    if (executable.bytes != NULL) {
        memcpy(directory + executable.length, "/lib", sizeof("/lib"));
        size_t length = executable.length + sizeof("/lib") - 1;
        packages.executable_library = malloc(length + 1);
        if (packages.executable_library != NULL) {
            memcpy(packages.executable_library, directory, length + 1);
            packages.library_directories[0] = packages.executable_library;
        }
    }
    return packages;
}

void packages_free(Packages *packages) {
    assert(packages != NULL);

    for (size_t i = 0; i < packages->file_count; i += 1) {
        free(packages->files[i].path);
        free((void *)packages->files[i].source.bytes);
        free(packages->files[i].text);
        free(packages->files[i].tokens);
        free(packages->files[i].code_tokens);
    }
    free(packages->names);
    free(packages->origins);
    free(packages->folder_names);
    free(packages->folder_entries);
    free(packages->executable_library);
    packages->file_count = 0;
    packages->unit_count = 0;
    packages->names = NULL;
    packages->origins = NULL;
    packages->origin_count = 0;
    packages->folder_names = NULL;
    packages->folder_entries = NULL;
    packages->executable_library = NULL;
}

void packages_outline_tokens_qualify(Array_Slice *code_tokens) {
    assert(code_tokens != NULL);

    package_tokens_qualify(code_tokens->elements, &code_tokens->length, NULL);
}

Package_Result packages_load(Packages *packages, Package_Load const *load) {
    assert(packages != NULL);
    assert(load != NULL);
    assert(packages->file_count == 0);

    Array_Slice *code_tokens = load->code_tokens;
    packages->program_source = load->source;
    packages->program_name = package_tokens_package_name(code_tokens->elements,
                                                         code_tokens->length);
    Package_Result result = {.status = PACKAGE_STATUS_OK};

    // The other files of the package are the ones next to the file that is compiled that have its
    // package name. A file without a package line has none, and the parser reports it.
    if (packages->program_name.bytes != NULL) {
        // The folder is what is before the name of the file, with the separator at its end.
        size_t folder_length = strlen(load->path);
        while (folder_length > 0 && load->path[folder_length - 1] != '/' &&
               load->path[folder_length - 1] != '\\' && load->path[folder_length - 1] != ':') {
            folder_length -= 1;
        }
        Str folder = str_make(load->path, folder_length);
        Str name = str_make(load->path + folder_length, strlen(load->path) - folder_length);
        result = package_folder_load(packages, load, folder, name, packages->program_name,
                                     STR_EMPTY);
        if (result.status != PACKAGE_STATUS_OK) {
            return result;
        }
    }
    packages->program_file_count = packages->file_count;

    // Every file of the package imports what it uses, and all of it is loaded before any of the
    // package is parsed.
    result = package_imports_load(packages, load, code_tokens->elements, code_tokens->length,
                                  false, 0);
    for (size_t i = 0; i < packages->program_file_count && result.status == PACKAGE_STATUS_OK;
         i += 1) {
        result = package_imports_load(packages, load, packages->files[i].code_tokens,
                                      packages->files[i].code_token_count, false, 0);
    }
    // The context of every program starts with an allocator, whose procedures are in
    // `mu:allocator`, so it is in every program. A file of the library has it as a file of its own
    // package already.
    if (result.status == PACKAGE_STATUS_OK && packages->program_name.bytes != NULL &&
        not str_equals(packages->program_name, STR("mu"))) {
        result = package_import(packages, load, STR("mu:allocator"), false, 0);
    }
    // A map is a table of `mu:map`, which is added to a program of which a file uses maps.
    if (result.status == PACKAGE_STATUS_OK && packages->program_name.bytes != NULL &&
        not str_equals(packages->program_name, STR("mu"))) {
        bool is_map_used = package_tokens_use_map(code_tokens->elements, code_tokens->length);
        for (size_t i = 0; i < packages->file_count && not is_map_used; i += 1) {
            is_map_used = package_tokens_use_map(packages->files[i].code_tokens,
                                                 packages->files[i].code_token_count);
        }
        if (is_map_used) {
            result = package_import(packages, load, STR("mu:map"), false, 0);
        }
    }
    // What a program does with vectors besides making them and reading their components is in
    // `mu:vector`, which is added to a program of which a file names a vector type.
    if (result.status == PACKAGE_STATUS_OK && packages->program_name.bytes != NULL &&
        not str_equals(packages->program_name, STR("mu"))) {
        bool is_vector_used = package_tokens_use_vector(code_tokens->elements,
                                                        code_tokens->length);
        for (size_t i = 0; i < packages->file_count && not is_vector_used; i += 1) {
            is_vector_used = package_tokens_use_vector(packages->files[i].code_tokens,
                                                       packages->files[i].code_token_count);
        }
        if (is_vector_used) {
            result = package_import(packages, load, STR("mu:vector"), false, 0);
        }
    }
    if (result.status != PACKAGE_STATUS_OK) {
        return result;
    }

    // A file writes the name of a package that it imports and of a definition of it with a dot
    // between, which the stages after this take as one name.
    Package_Names names = {.count = 0};
    package_imported_names(packages, code_tokens->elements, code_tokens->length, &names);
    package_tokens_qualify(code_tokens->elements, &code_tokens->length, &names);
    for (size_t i = 0; i < packages->program_file_count; i += 1) {
        Package_File *file = &packages->files[i];
        names.count = 0;
        package_imported_names(packages, file->code_tokens, file->code_token_count, &names);
        package_tokens_qualify(file->code_tokens, &file->code_token_count, &names);
    }
    return result;
}

Package_Result packages_parse_program(Packages *packages, Package_Load const *load,
                                      Parse_Result *parsed) {
    assert(packages != NULL);
    assert(load != NULL);
    assert(parsed != NULL);
    assert(parsed->status == PARSE_STATUS_OK);

    // The nodes of the file that was compiled end where those of the others start.
    size_t compiled_end = parsed->nodes.length;
    size_t end = compiled_end;
    for (size_t i = 0; i < packages->program_file_count; i += 1) {
        Package_Result result = package_file_parse(packages, load, i, end, &end);
        if (result.status != PACKAGE_STATUS_OK) {
            return result;
        }
    }
    parsed->nodes.length = end;

    Ast_Node const *nodes = parsed->nodes.elements;
    size_t definition_count = package_definitions_count(nodes, parsed->root);
    for (size_t i = 0; i < packages->program_file_count; i += 1) {
        definition_count += package_definitions_count(
            nodes, (Ast_Node_Index)packages->files[i].node_start);
    }
    Name_Table definitions = name_table_make(load->table, definition_count);
    package_definitions_add(&definitions, nodes, parsed->root);
    for (size_t i = 0; i < packages->program_file_count; i += 1) {
        package_definitions_add(&definitions, nodes,
                                (Ast_Node_Index)packages->files[i].node_start);
    }

    // The names that the package declares are checked by the analysis, which sees all of it as one,
    // so only what is about one file is checked here.
    Package_Names names = {.count = 0};
    package_imported_names(packages, load->code_tokens->elements, load->code_tokens->length,
                           &names);
    Package_Result result = package_file_check(nodes, parsed->root, compiled_end, &names,
                                               definitions, false);
    for (size_t i = 0; i < packages->program_file_count && result.status == PACKAGE_STATUS_OK;
         i += 1) {
        Package_File const *file = &packages->files[i];
        names.count = 0;
        package_imported_names(packages, file->code_tokens, file->code_token_count, &names);
        result = package_file_check(nodes, file->node_start, file->node_end, &names, definitions,
                                    false);
    }
    return result;
}

void packages_merge(Packages const *packages, Ast_Node *nodes, Ast_Node_Index root) {
    assert(packages != NULL);
    assert(nodes[root].node_type == AST_NODE_TYPE_MODULE);

    Ast_Node_Index head = AST_NODE_INDEX_NONE;
    Ast_Node_Index tail = AST_NODE_INDEX_NONE;
    // What the earlier files have imported from the platform, and whether one of them has the types
    // of `type_info_of`. The same one is kept once, because the analysis allows one for each
    // target, and one definition of a name. A file that has two itself keeps both, which is an
    // error of the analysis.
    bool has_libc = false;
    bool has_reflection_types = false;
    bool has_context_types = false;
    Str foreign_texts[PACKAGE_FOREIGN_IMPORT_COUNT_MAX] = {{0}};
    size_t foreign_text_count = 0;

    size_t module_count = packages->order_count + 1 + packages->program_file_count;
    for (size_t part = 0; part < module_count; part += 1) {
        Ast_Node_Index module = root;
        if (part < packages->order_count) {
            module = (Ast_Node_Index)packages->files[packages->order[part]].node_start;
        } else if (part > packages->order_count) {
            module = (Ast_Node_Index)packages->files[part - packages->order_count - 1].node_start;
        }
        bool is_libc_here = false;
        bool is_reflection_here = false;
        bool is_context_here = false;
        size_t earlier_text_count = foreign_text_count;
        Ast_Node_Index child = nodes[module].first_child;
        // The children of the root of the program are the ones that the loop below links, so the
        // list is read before it is changed.
        while (child != AST_NODE_INDEX_NONE) {
            Ast_Node_Index next = nodes[child].next_sibling;
            bool is_kept = nodes[child].node_type != AST_NODE_TYPE_IMPORT;
            if (nodes[child].node_type == AST_NODE_TYPE_FOREIGN_IMPORT) {
                Ast_Foreign_Target target = nodes[child].payload.foreign_import.target;
                if (target == AST_FOREIGN_TARGET_LIBC) {
                    is_kept = not has_libc;
                    is_libc_here = true;
                } else if (target == AST_FOREIGN_TARGET_JS) {
                    Str text = ast_foreign_import_name(&nodes[child]);
                    for (size_t i = 0; i < earlier_text_count; i += 1) {
                        if (str_equals(foreign_texts[i], text)) {
                            is_kept = false;
                        }
                    }
                    if (is_kept && foreign_text_count < PACKAGE_FOREIGN_IMPORT_COUNT_MAX) {
                        foreign_texts[foreign_text_count] = text;
                        foreign_text_count += 1;
                    }
                }
            } else if (nodes[child].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
                       ast_definition_is_reflection_type(&nodes[child])) {
                is_kept = not has_reflection_types;
                is_reflection_here = true;
            } else if (nodes[child].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
                       ast_definition_is_context_type(&nodes[child])) {
                // The types of the hidden context are in every file, and the program has one.
                is_kept = not has_context_types;
                is_context_here = true;
            }
            if (is_kept) {
                nodes[child].next_sibling = AST_NODE_INDEX_NONE;
                if (tail == AST_NODE_INDEX_NONE) {
                    head = child;
                } else {
                    nodes[tail].next_sibling = child;
                }
                tail = child;
            }
            child = next;
        }
        has_libc = has_libc || is_libc_here;
        has_reflection_types = has_reflection_types || is_reflection_here;
        has_context_types = has_context_types || is_context_here;
    }

    nodes[root].first_child = head;
    nodes[root].last_child = tail;
}

Package_File const *packages_file(Packages const *packages, size_t file) {
    assert(packages != NULL);
    assert(file >= 1 && file <= packages->file_count);

    return &packages->files[file - 1];
}

bool packages_locate(Packages const *packages, Str subject, char const **path, Str *source) {
    assert(packages != NULL);

    for (size_t i = 0; i < packages->file_count; i += 1) {
        Str file_source = packages->files[i].source;
        if (file_source.bytes != NULL && subject.bytes >= file_source.bytes &&
            subject.bytes <= file_source.bytes + file_source.length) {
            *path = packages->files[i].path;
            *source = file_source;
            return true;
        }
    }
    return false;
}

Str packages_source_of(Packages const *packages, Str subject) {
    if (packages == NULL || packages->origin_count == 0 || subject.bytes < packages->names ||
        subject.bytes >= packages->names + packages->names_length) {
        return subject;
    }
    // The new names are written one after the other, so the origins are in the order of their
    // texts, and the one of the subject is the last that starts at or before it.
    size_t first = 0;
    size_t end = packages->origin_count;
    // The range is halved each time, so there are fewer steps than bits in a size.
    for (size_t i = 0; i < 8 * sizeof(size_t) && end - first > 1; i += 1) {
        size_t middle = first + (end - first) / 2;
        if (packages->origins[middle].text.bytes <= subject.bytes) {
            first = middle;
        } else {
            end = middle;
        }
    }
    return packages->origins[first].source;
}

/**
 * Loads the packages that the tokens of a file import, which are the ones at the start of a line:
 * `import` and a string. Returns the first problem.
 */
static Package_Result package_imports_load(Packages *packages, Package_Load const *load,
                                           Token const *tokens, size_t count,
                                           bool is_from_library, size_t depth) {
    Package_Result result = {.status = PACKAGE_STATUS_OK};
    for (size_t i = 0; i + 2 < count; i += 1) {
        if (tokens[i].kind != TOKEN_KIND_INDENTATION ||
            tokens[i].payload.indentation.level != PACKAGE_INDENTATION_LEVEL_TOP ||
            tokens[i + 1].kind != TOKEN_KIND_KEYWORD_IMPORT ||
            tokens[i + 2].kind != TOKEN_KIND_STRING_LITERAL) {
            continue;
        }
        result = package_import(packages, load, tokens[i + 2].payload.string_literal.text,
                                is_from_library, depth);
        if (result.status != PACKAGE_STATUS_OK) {
            return result;
        }
    }
    return result;
}

/**
 * Returns whether `other` is a file of a library that the library file of `unit` imports itself,
 * and that has the same package name. A package of the program is all of its files in one unit, so
 * it has no such imports.
 */
static bool package_is_sibling_import(Packages const *packages, Package_Unit const *unit,
                                      Package_Unit const *other) {
    if (not unit->is_library || not other->is_library || other == unit || other->is_loading ||
        unit->name.bytes == NULL || other->name.bytes == NULL ||
        not str_equals(unit->name, other->name)) {
        return false;
    }
    return package_imports_has(&packages->files[unit->file_start], other->import_text);
}

/**
 * Returns whether the tokens of a file use maps, which they do with the keyword `map`.
 */
static bool package_tokens_use_map(Token const *tokens, size_t count) {
    for (size_t i = 0; i < count; i += 1) {
        if (tokens[i].kind == TOKEN_KIND_KEYWORD_MAP) {
            return true;
        }
    }
    return false;
}

static bool package_tokens_use_vector(Token const *tokens, size_t count) {
    for (size_t i = 0; i < count; i += 1) {
        if (tokens[i].kind == TOKEN_KIND_IDENTIFIER &&
            ast_vector_dimension(tokens[i].payload.identifier.text) != 0) {
            return true;
        }
    }
    return false;
}

/**
 * Returns whether the tokens of `file`, which are held, import `import_text`.
 */
static bool package_imports_has(Package_File const *file, Str import_text) {
    Token const *tokens = file->code_tokens;
    for (size_t i = 0; i + 2 < file->code_token_count; i += 1) {
        if (tokens[i].kind == TOKEN_KIND_INDENTATION &&
            tokens[i].payload.indentation.level == PACKAGE_INDENTATION_LEVEL_TOP &&
            tokens[i + 1].kind == TOKEN_KIND_KEYWORD_IMPORT &&
            tokens[i + 2].kind == TOKEN_KIND_STRING_LITERAL &&
            str_equals(tokens[i + 2].payload.string_literal.text, import_text)) {
            return true;
        }
    }
    return false;
}

/**
 * Writes to `names` the names of the packages that the tokens of a file import, which are loaded,
 * each name once.
 */
static void package_imported_names(Packages const *packages, Token const *tokens, size_t count,
                                   Package_Names *names) {
    for (size_t i = 0; i + 2 < count; i += 1) {
        if (tokens[i].kind != TOKEN_KIND_INDENTATION ||
            tokens[i].payload.indentation.level != PACKAGE_INDENTATION_LEVEL_TOP ||
            tokens[i + 1].kind != TOKEN_KIND_KEYWORD_IMPORT ||
            tokens[i + 2].kind != TOKEN_KIND_STRING_LITERAL) {
            continue;
        }
        Str import_text = tokens[i + 2].payload.string_literal.text;
        for (size_t j = 0; j < packages->unit_count; j += 1) {
            Str name = packages->units[j].name;
            if (name.bytes == NULL ||
                not str_equals(packages->units[j].import_text, import_text)) {
                continue;
            }
            bool is_known = false;
            for (size_t k = 0; k < names->count; k += 1) {
                is_known = is_known || str_equals(names->names[k], name);
            }
            if (not is_known && names->count <= PACKAGE_FILE_COUNT_MAX) {
                names->names[names->count] = name;
                names->count += 1;
            }
        }
    }
}

/**
 * Loads the package that `import_text` names, and the packages that it imports, unless it was
 * loaded already. The nodes of its files are made from `packages->imported_end`, and the names of
 * its definitions are given the name of the package.
 */
static Package_Result package_import(Packages *packages, Package_Load const *load,
                                     Str import_text, bool is_from_library, size_t depth) {
    Package_Result result = {.status = PACKAGE_STATUS_OK, .subject = import_text};

    // The vendor is what is before the colon, and a package that is not of a library has none.
    size_t colon = 0;
    while (colon < import_text.length && import_text.bytes[colon] != ':') {
        colon += 1;
    }
    bool is_library = colon < import_text.length;
    Str path = import_text;
    if (is_library) {
        path = str_make(import_text.bytes + colon + 1, import_text.length - colon - 1);
    }
    if ((is_library && colon == 0) || not package_path_valid(path)) {
        result.status = PACKAGE_STATUS_IMPORT_PATH_INVALID;
        return result;
    }
    if (is_library && not str_equals(str_make(import_text.bytes, colon), STR("mu"))) {
        result.status = PACKAGE_STATUS_VENDOR_UNKNOWN;
        return result;
    }
    if (is_from_library && not is_library) {
        result.status = PACKAGE_STATUS_LIBRARY_IMPORTS_LOCAL;
        return result;
    }
    if (depth >= PACKAGE_DEPTH_MAX) {
        result.status = PACKAGE_STATUS_LIMIT;
        return result;
    }
    for (size_t i = 0; i < packages->unit_count; i += 1) {
        if (str_equals(packages->units[i].import_text, import_text)) {
            if (packages->units[i].is_loading) {
                result.status = PACKAGE_STATUS_CYCLE;
            }
            return result;
        }
    }
    // A package has at least one file, so there are no more packages than files.
    if (packages->unit_count == PACKAGE_FILE_COUNT_MAX) {
        result.status = PACKAGE_STATUS_LIMIT;
        return result;
    }
    size_t unit_index = packages->unit_count;
    Package_Unit *unit = &packages->units[unit_index];
    *unit = (Package_Unit){
        .import_text = import_text,
        .name = STR_EMPTY,
        .file_start = packages->file_count,
        .file_count = 0,
        .is_library = is_library,
        .is_loading = true,
    };
    packages->unit_count += 1;

    if (is_library) {
        result = package_library_file_load(packages, load, path, import_text);
    } else {
        // The folder of the package is below the root, which is the folder of the file that is
        // compiled unless another is given.
        char const *root = load->path;
        size_t root_length = 0;
        if (load->root != NULL) {
            root = load->root;
            root_length = strlen(root);
        } else {
            root_length = strlen(root);
            while (root_length > 0 && root[root_length - 1] != '/' &&
                   root[root_length - 1] != '\\' && root[root_length - 1] != ':') {
                root_length -= 1;
            }
        }
        bool is_separated = root_length == 0 || root[root_length - 1] == '/' ||
                            root[root_length - 1] == '\\' || root[root_length - 1] == ':';
        char folder[PACKAGE_PATH_SIZE_BYTES_MAX];
        int length = snprintf(folder, sizeof(folder), "%.*s%s%.*s/", (int)root_length, root,
                              is_separated ? "" : "/", (int)path.length, path.bytes);
        if (length < 0 || (size_t)length >= sizeof(folder)) {
            result.status = PACKAGE_STATUS_LIMIT;
            return result;
        }
        result = package_folder_load(packages, load, str_make(folder, (size_t)length), STR_EMPTY,
                                     STR_EMPTY, import_text);
    }
    if (result.status != PACKAGE_STATUS_OK) {
        return result;
    }
    unit->file_count = packages->file_count - unit->file_start;
    result = package_unit_name_check(packages, unit_index);
    if (result.status != PACKAGE_STATUS_OK) {
        return result;
    }

    // The packages that this one imports come first.
    for (size_t i = 0; i < unit->file_count; i += 1) {
        Package_File const *file = &packages->files[unit->file_start + i];
        result = package_imports_load(packages, load, file->code_tokens, file->code_token_count,
                                      is_library, depth + 1);
        if (result.status != PACKAGE_STATUS_OK) {
            return result;
        }
    }
    for (size_t i = 0; i < unit->file_count; i += 1) {
        size_t index = unit->file_start + i;
        Package_File *file = &packages->files[index];
        Package_Names names = {.count = 0};
        package_imported_names(packages, file->code_tokens, file->code_token_count, &names);
        // A file of the library may also write its own package name, as the other files of the
        // library, which it does not import by writing it, have the same one.
        if (is_library && unit->name.bytes != NULL && names.count <= PACKAGE_FILE_COUNT_MAX) {
            names.names[names.count] = unit->name;
            names.count += 1;
        }
        package_tokens_qualify(file->code_tokens, &file->code_token_count, &names);
        result = package_file_parse(packages, load, index, packages->imported_end,
                                    &packages->imported_end);
        if (result.status != PACKAGE_STATUS_OK) {
            return result;
        }
        // Each file is parsed once, and there is room for every one in the order.
        assert(packages->order_count < PACKAGE_FILE_COUNT_MAX);
        packages->order[packages->order_count] = index;
        packages->order_count += 1;
    }
    result = package_unit_finish(packages, load, unit);
    if (result.status != PACKAGE_STATUS_OK) {
        return result;
    }

    unit->is_loading = false;
    return result;
}

/**
 * Reads and tokenizes the file `path` of the library, which `import_text` imports, from the first
 * directory of the library that has it, as the next file.
 */
static Package_Result package_library_file_load(Packages *packages, Package_Load const *load,
                                                Str path, Str import_text) {
    Package_Result result = {.status = PACKAGE_STATUS_OK, .subject = import_text};
    if (packages->file_count == PACKAGE_FILE_COUNT_MAX) {
        result.status = PACKAGE_STATUS_LIMIT;
        return result;
    }
    Package_File *file = &packages->files[packages->file_count];
    *file = (Package_File){.path = NULL, .source = STR_EMPTY};
    packages->file_count += 1;

    // The first directory that has the file is the one. The path of the last one that was tried is
    // what the error is about when none has.
    for (size_t i = 0; i < 2 and file->source.bytes == NULL; i += 1) {
        char const *directory = packages->library_directories[i];
        if (directory == NULL) {
            continue;
        }
        free(file->path);
        char folder[PACKAGE_PATH_SIZE_BYTES_MAX];
        int length = snprintf(folder, sizeof(folder), "%s/", directory);
        if (length < 0 || (size_t)length >= sizeof(folder)) {
            file->path = NULL;
            result.status = PACKAGE_STATUS_LIMIT;
            return result;
        }
        file->path = package_file_path_make(str_make(folder, (size_t)length), path, STR(".mu"));
        if (file->path == NULL) {
            result.status = PACKAGE_STATUS_OUT_OF_MEMORY;
            return result;
        }
        (void)package_file_read(file->path, load->source_size_bytes_max, &file->source);
    }
    if (file->source.bytes == NULL) {
        result.status = PACKAGE_STATUS_FILE_UNREADABLE;
        result.path = file->path;
        return result;
    }
    return package_file_tokenize(file, load->token_count_max);
}

/**
 * Reads and tokenizes the `.mu` files of `folder`, which ends with a separator or is empty for the
 * current one, as the next files, in the order of their names. For a package that `import_text`
 * imports, these are all of them. For the package of the program, `excluded` is the name of the
 * file that is compiled, which is left out, and so are the files whose package name is not
 * `name_wanted`.
 */
static Package_Result package_folder_load(Packages *packages, Package_Load const *load,
                                          Str folder, Str excluded, Str name_wanted,
                                          Str import_text) {
    Package_Result result = {.status = PACKAGE_STATUS_OK, .subject = import_text};
    if (packages->folder_names == NULL) {
        packages->folder_names = malloc(PACKAGE_FOLDER_NAMES_SIZE_BYTES_MAX);
        packages->folder_entries = malloc(PACKAGE_FOLDER_FILE_COUNT_MAX * sizeof(Str));
        if (packages->folder_names == NULL || packages->folder_entries == NULL) {
            result.status = PACKAGE_STATUS_OUT_OF_MEMORY;
            return result;
        }
    }
    char *folder_path = package_file_path_make(folder, STR_EMPTY, STR_EMPTY);
    if (folder_path == NULL) {
        result.status = PACKAGE_STATUS_OUT_OF_MEMORY;
        return result;
    }
    Process_Directory_Result listed = process_directory_files(
        folder_path, STR(".mu"),
        array_slice_make(packages->folder_names, PACKAGE_FOLDER_NAMES_SIZE_BYTES_MAX),
        array_slice_make(packages->folder_entries, PACKAGE_FOLDER_FILE_COUNT_MAX));
    bool is_imported = excluded.bytes == NULL;
    // A file that is compiled from a folder that cannot be listed has no other files.
    if (listed.status == PROCESS_DIRECTORY_STATUS_UNREADABLE && not is_imported) {
        free(folder_path);
        return result;
    }
    if (listed.status == PROCESS_DIRECTORY_STATUS_TOO_MANY) {
        free(folder_path);
        result.status = PACKAGE_STATUS_LIMIT;
        return result;
    }
    if (is_imported &&
        (listed.status == PROCESS_DIRECTORY_STATUS_UNREADABLE || listed.count == 0)) {
        // The path of the folder is kept with a file that has nothing else, so that it is freed
        // with the others.
        if (packages->file_count == PACKAGE_FILE_COUNT_MAX) {
            free(folder_path);
            result.status = PACKAGE_STATUS_LIMIT;
            return result;
        }
        packages->files[packages->file_count] =
            (Package_File){.path = folder_path, .source = STR_EMPTY};
        packages->file_count += 1;
        result.status = PACKAGE_STATUS_FOLDER_EMPTY;
        result.path = folder_path;
        return result;
    }
    free(folder_path);

    // The names are in the memory of the folder, which only this loop reads before the next folder
    // is listed.
    for (size_t i = 0; i < listed.count; i += 1) {
        Str name = packages->folder_entries[i];
        if (not is_imported && process_file_names_equal(name, excluded)) {
            continue;
        }
        char *path = package_file_path_make(folder, name, STR_EMPTY);
        if (path == NULL) {
            result.status = PACKAGE_STATUS_OUT_OF_MEMORY;
            return result;
        }
        Str source = STR_EMPTY;
        bool is_read = package_file_read(path, load->source_size_bytes_max, &source);
        if (is_read && not is_imported &&
            not str_equals(package_source_name(source), name_wanted)) {
            free(path);
            free((void *)source.bytes);
            continue;
        }
        if (packages->file_count == PACKAGE_FILE_COUNT_MAX) {
            free(path);
            free((void *)source.bytes);
            result.status = PACKAGE_STATUS_LIMIT;
            return result;
        }
        Package_File *file = &packages->files[packages->file_count];
        *file = (Package_File){.path = path, .source = source};
        packages->file_count += 1;
        if (not is_read) {
            result.status = PACKAGE_STATUS_FILE_UNREADABLE;
            result.path = path;
            return result;
        }
        result = package_file_tokenize(file, load->token_count_max);
        if (result.status != PACKAGE_STATUS_OK) {
            return result;
        }
    }
    return result;
}

/**
 * Tokenizes `file`, whose source is read, into tokens of its own and the tokens without the
 * comments.
 */
static Package_Result package_file_tokenize(Package_File *file, size_t token_count_max) {
    Package_Result result = {.status = PACKAGE_STATUS_OK};

    // The tokens of a file are held while the files that it imports are loaded, so there is room
    // for as many as the file can have, and not for as many as any file can: a token is at least
    // one byte, except for the indentation of a line, which has a token after it, and the end of
    // the file.
    size_t file_token_count_max = 2 * file->source.length + 2;
    if (file_token_count_max > token_count_max) {
        file_token_count_max = token_count_max;
    }
    file->tokens = malloc(file_token_count_max * sizeof(Token));
    file->code_tokens = malloc(file_token_count_max * sizeof(Token));
    // The text of the strings that have escape sequences, which the tokens view, so it stays with
    // the file. It is as long as the source, which is as long as the text can be.
    file->text = malloc(file->source.length + 1);
    if (file->tokens == NULL || file->code_tokens == NULL || file->text == NULL) {
        result.status = PACKAGE_STATUS_OUT_OF_MEMORY;
        return result;
    }
    Tokenize_Result tokenized = tokenize(file->source,
                                         array_slice_make(file->tokens, file_token_count_max),
                                         array_slice_make(file->text, file->source.length + 1));
    if (tokenized.status != TOKENIZE_STATUS_OK) {
        result.status = PACKAGE_STATUS_TOKENIZE_ERROR;
        result.path = file->path;
        result.source = file->source;
        result.tokenize_result = tokenized;
        return result;
    }
    Array_Slice code = tokens_without_comments(
        tokenized.tokens, array_slice_make(file->code_tokens, file_token_count_max));
    file->code_token_count = code.length;
    return result;
}

/**
 * Parses the file at `index` into the nodes from `node_start`, marks them as its nodes, and sets
 * `*node_end` to the node after the last.
 */
static Package_Result package_file_parse(Packages *packages, Package_Load const *load,
                                         size_t index, size_t node_start, size_t *node_end) {
    Package_Result result = {.status = PACKAGE_STATUS_OK};
    Package_File *file = &packages->files[index];

    Array_Slice code = array_slice_make(file->code_tokens, file->code_token_count);
    Parse_Result parsed = parse_at(code, load->nodes, node_start);
    if (parsed.status != PARSE_STATUS_OK) {
        result.status = PACKAGE_STATUS_PARSE_ERROR;
        result.path = file->path;
        result.source = file->source;
        result.code_tokens = code;
        result.parse_result = parsed;
        return result;
    }
    file->node_start = parsed.root;
    file->node_end = parsed.nodes.length;
    Ast_Node *nodes = load->nodes.elements;
    // There are no more files than the number of a file has room for.
    for (size_t i = file->node_start; i < file->node_end; i += 1) {
        nodes[i].file = (uint16_t)(index + 1);
    }
    *node_end = file->node_end;
    return result;
}

/**
 * Checks that the files of the unit at `unit_index` have one package name, which becomes the name
 * of the unit, and that no other package of the program has it. The files of the library all have
 * the name of the library.
 */
static Package_Result package_unit_name_check(Packages *packages, size_t unit_index) {
    Package_Result result = {.status = PACKAGE_STATUS_OK};
    Package_Unit *unit = &packages->units[unit_index];

    for (size_t i = 0; i < unit->file_count; i += 1) {
        Package_File const *file = &packages->files[unit->file_start + i];
        Str name = package_tokens_package_name(file->code_tokens, file->code_token_count);
        // A file without a package line is a syntax error, which parsing it reports.
        if (name.bytes == NULL) {
            continue;
        }
        if (unit->name.bytes == NULL) {
            unit->name = name;
        } else if (not str_equals(unit->name, name)) {
            result.status = PACKAGE_STATUS_NAMES_DIFFER;
            result.subject = name;
            return result;
        }
    }
    if (unit->name.bytes == NULL) {
        return result;
    }
    bool is_taken = str_equals(unit->name, packages->program_name);
    for (size_t i = 0; i < unit_index; i += 1) {
        Package_Unit const *other = &packages->units[i];
        // The files of a library are one package, which is imported file by file.
        is_taken = is_taken || (str_equals(other->name, unit->name) &&
                                not (other->is_library && unit->is_library));
    }
    if (is_taken) {
        result.status = PACKAGE_STATUS_NAME_TAKEN;
        result.subject = unit->name;
    }
    return result;
}

/**
 * Checks the files of the unit `unit`, which are parsed, and gives its definitions the name of the
 * package.
 */
static Package_Result package_unit_finish(Packages *packages, Package_Load const *load,
                                          Package_Unit const *unit) {
    Package_Result result = {.status = PACKAGE_STATUS_OK, .subject = unit->import_text};
    Ast_Node *nodes = load->nodes.elements;

    size_t definition_count = 0;
    for (size_t i = 0; i < unit->file_count; i += 1) {
        Package_File const *file = &packages->files[unit->file_start + i];
        definition_count += package_definitions_count(nodes, (Ast_Node_Index)file->node_start);
    }
    // A file of a library that imports another of the same package writes the names of that one
    // as its own, without the package before them.
    for (size_t i = 0; i < packages->unit_count; i += 1) {
        Package_Unit const *other = &packages->units[i];
        if (package_is_sibling_import(packages, unit, other)) {
            definition_count += package_definitions_count(
                nodes, (Ast_Node_Index)packages->files[other->file_start].node_start);
        }
    }
    Name_Table definitions = name_table_make(load->table, definition_count);
    for (size_t i = 0; i < unit->file_count; i += 1) {
        Package_File const *file = &packages->files[unit->file_start + i];
        package_definitions_add(&definitions, nodes, (Ast_Node_Index)file->node_start);
    }
    for (size_t i = 0; i < packages->unit_count; i += 1) {
        Package_Unit const *other = &packages->units[i];
        if (not package_is_sibling_import(packages, unit, other)) {
            continue;
        }
        // The definitions of that file have their new names already, so the package name and the
        // dot are left out of each.
        Ast_Node_Index module = (Ast_Node_Index)packages->files[other->file_start].node_start;
        for (Ast_Node_Index child = nodes[module].first_child; child != AST_NODE_INDEX_NONE;
             child = nodes[child].next_sibling) {
            if (nodes[child].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION ||
                (nodes[child].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
                 not ast_definition_is_reflection_type(&nodes[child]) &&
                 not ast_definition_is_context_type(&nodes[child]))) {
                Str name = ast_definition_name(&nodes[child]);
                size_t prefix_length = unit->name.length + 1;
                assert(name.length > prefix_length);
                name_table_add(&definitions,
                               str_make(name.bytes + prefix_length, name.length - prefix_length),
                               child, 0);
            }
        }
    }

    // Every file is checked before any is given new names, so that the names are compared as they
    // are written.
    for (size_t i = 0; i < unit->file_count; i += 1) {
        Package_File const *file = &packages->files[unit->file_start + i];
        Package_Names names = {.count = 0};
        package_imported_names(packages, file->code_tokens, file->code_token_count, &names);
        result = package_file_check(nodes, file->node_start, file->node_end, &names, definitions,
                                    true);
        if (result.status != PACKAGE_STATUS_OK) {
            return result;
        }
    }

    if (packages->names == NULL) {
        packages->names = malloc(PACKAGE_NAMES_SIZE_BYTES_MAX);
        // A node has at most one name that is given a package name.
        packages->origins = malloc(load->nodes.length * sizeof(Package_Origin));
        if (packages->names == NULL || packages->origins == NULL) {
            result.status = PACKAGE_STATUS_OUT_OF_MEMORY;
            return result;
        }
    }
    Package_Mangling mangling = {
        .packages = packages,
        .prefix = unit->name,
        .definitions = definitions,
        .origin_count_max = load->nodes.length,
        .is_full = false,
    };
    for (size_t i = 0; i < unit->file_count; i += 1) {
        Package_File *file = &packages->files[unit->file_start + i];
        // A unit with no package name has a parse error, which was reported before this.
        if (unit->name.bytes != NULL) {
            Package_Status status = package_mangle(&mangling, nodes, file->node_start,
                                                   file->node_end);
            if (status != PACKAGE_STATUS_OK) {
                result.status = status;
                return result;
            }
        }
        // The tokens are not needed any more.
        free(file->tokens);
        free(file->code_tokens);
        file->tokens = NULL;
        file->code_tokens = NULL;
        file->code_token_count = 0;
    }
    return result;
}

/**
 * Returns the number of definitions of the module `module` that have names of the program's, which
 * the types of `type_info_of` do not.
 */
static size_t package_definitions_count(Ast_Node const *nodes, Ast_Node_Index module) {
    size_t count = 0;
    // Every definition is a distinct node, and the list ends.
    for (Ast_Node_Index child = nodes[module].first_child; child != AST_NODE_INDEX_NONE;
         child = nodes[child].next_sibling) {
        if (nodes[child].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION ||
            (nodes[child].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
             not ast_definition_is_reflection_type(&nodes[child]) &&
             not ast_definition_is_context_type(&nodes[child]))) {
            count += 1;
        }
    }
    return count;
}

/**
 * Adds the names of the definitions of the module `module` that `package_definitions_count` counts
 * to `definitions`.
 */
static void package_definitions_add(Name_Table *definitions, Ast_Node const *nodes,
                                    Ast_Node_Index module) {
    for (Ast_Node_Index child = nodes[module].first_child; child != AST_NODE_INDEX_NONE;
         child = nodes[child].next_sibling) {
        if (nodes[child].node_type == AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION ||
            (nodes[child].node_type == AST_NODE_TYPE_CONSTANT_DEFINITION &&
             not ast_definition_is_reflection_type(&nodes[child]) &&
             not ast_definition_is_context_type(&nodes[child]))) {
            name_table_add(definitions, ast_definition_name(&nodes[child]), child, 0);
        }
    }
}

/**
 * Checks the file whose nodes are from `start`, its module, to `end`, of a package whose
 * definitions are `definitions` and which imports the packages `imported`: a block of foreign
 * procedures of the C library or of JavaScript has the import of it before it in the same file, no
 * parameter, variable or iterator of the file, and no definition of the package, has the name of a
 * package that the file imports, and with `is_shadow_checked`, which is for an imported package,
 * none of the file has the name of a definition of the package, which the analysis checks for the
 * package of the program.
 */
static Package_Result package_file_check(Ast_Node const *nodes, size_t start, size_t end,
                                         Package_Names const *imported, Name_Table definitions,
                                         bool is_shadow_checked) {
    assert(nodes[start].node_type == AST_NODE_TYPE_MODULE);

    Package_Result result = {.status = PACKAGE_STATUS_OK};

    // The targets are numbered from zero, see `Ast_Foreign_Target`.
    bool has_foreign_import[2] = {false, false};
    for (Ast_Node_Index child = nodes[start].first_child; child != AST_NODE_INDEX_NONE;
         child = nodes[child].next_sibling) {
        if (nodes[child].node_type == AST_NODE_TYPE_FOREIGN_IMPORT) {
            Ast_Foreign_Target target = nodes[child].payload.foreign_import.target;
            if (target != AST_FOREIGN_TARGET_SYSTEM) {
                has_foreign_import[target] = true;
            }
            continue;
        }
        if (nodes[child].node_type != AST_NODE_TYPE_CONSTANT_DEFINITION) {
            continue;
        }
        Ast_Node_Index value = nodes[child].first_child;
        if (nodes[value].node_type == AST_NODE_TYPE_PROCEDURE &&
            ast_procedure_is_foreign(nodes, value) &&
            ast_procedure_foreign_target(nodes, value) != AST_FOREIGN_TARGET_SYSTEM &&
            not has_foreign_import[ast_procedure_foreign_target(nodes, value)]) {
            result.status = PACKAGE_STATUS_FOREIGN_IMPORT_MISSING;
            result.subject = ast_definition_name(&nodes[child]);
            return result;
        }
    }

    // The definitions of the package that has the name of an imported one may be of another file.
    for (size_t i = 0; i < imported->count; i += 1) {
        Name_Table_Entry const *entry = name_table_find(definitions, imported->names[i]);
        if (entry != NULL) {
            result.status = PACKAGE_STATUS_SHADOWS_IMPORT;
            result.subject = entry->name;
            return result;
        }
    }

    for (size_t i = start; i < end; i += 1) {
        Str name = STR_EMPTY;
        if (nodes[i].node_type == AST_NODE_TYPE_PARAMETER) {
            name = nodes[i].payload.parameter.name;
        } else if (nodes[i].node_type == AST_NODE_TYPE_VARIABLE_DEFINITION) {
            name = nodes[i].payload.variable_definition.name;
        } else if (nodes[i].node_type == AST_NODE_TYPE_FOR_STATEMENT) {
            name = nodes[i].payload.for_statement.name;
        }
        if (name.bytes == NULL) {
            continue;
        }
        for (size_t j = 0; j < imported->count; j += 1) {
            if (str_equals(imported->names[j], name)) {
                result.status = PACKAGE_STATUS_SHADOWS_IMPORT;
                result.subject = name;
                return result;
            }
        }
        if (is_shadow_checked && name_table_find(definitions, name) != NULL) {
            result.status = PACKAGE_STATUS_SHADOWS;
            result.subject = name;
            return result;
        }
    }
    return result;
}

/**
 * Returns whether `path`, the part of an import after the vendor and the colon, is names and
 * slashes between them.
 */
static bool package_path_valid(Str path) {
    if (path.length == 0 || path.bytes[0] == '/' || path.bytes[path.length - 1] == '/') {
        return false;
    }
    for (size_t i = 0; i < path.length; i += 1) {
        bool is_slash = path.bytes[i] == '/';
        if (not package_is_name_byte(path.bytes[i]) and not is_slash and path.bytes[i] != '-') {
            return false;
        }
        if (is_slash and i + 1 < path.length and path.bytes[i + 1] == '/') {
            return false;
        }
    }
    return true;
}

static bool package_is_name_byte(char byte_value) {
    return (byte_value >= 'a' && byte_value <= 'z') || (byte_value >= 'A' && byte_value <= 'Z') ||
           (byte_value >= '0' && byte_value <= '9') || byte_value == '_';
}

/**
 * Makes the path of `name` with `suffix` after it under `folder`, which ends with a separator or is
 * empty, as a string that the caller frees. Returns NULL when there is no memory or it is too long.
 */
static char *package_file_path_make(Str folder, Str name, Str suffix) {
    size_t length = folder.length + name.length + suffix.length;
    if (length >= PACKAGE_PATH_SIZE_BYTES_MAX) {
        return NULL;
    }
    char *result = malloc(length + 1);
    if (result == NULL) {
        return NULL;
    }
    if (folder.length > 0) {
        memcpy(result, folder.bytes, folder.length);
    }
    if (name.length > 0) {
        memcpy(result + folder.length, name.bytes, name.length);
    }
    if (suffix.length > 0) {
        memcpy(result + folder.length + name.length, suffix.bytes, suffix.length);
    }
    result[length] = '\0';
    return result;
}

/**
 * Reads the file at `path`, whole, into memory that the caller frees. Returns false when it cannot
 * be read, or is larger than `size_bytes_max`.
 */
static bool package_file_read(char const *path, size_t size_bytes_max, Str *source) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    // The memory is as large as the file, which is found at its end.
    long size = -1;
    if (fseek(file, 0, SEEK_END) == 0) {
        size = ftell(file);
    }
    if (size < 0 || (unsigned long)size > size_bytes_max || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    // One byte more is asked for, so that a file that has grown since is found.
    char *bytes = malloc((size_t)size + 1);
    if (bytes == NULL) {
        fclose(file);
        return false;
    }
    size_t length = fread(bytes, 1, (size_t)size + 1, file);
    bool is_failed = ferror(file) != 0 || length > (size_t)size;
    fclose(file);
    if (is_failed) {
        free(bytes);
        return false;
    }
    *source = str_make(bytes, length);
    return true;
}

/**
 * Returns the name in the `package name` line that `source` starts with, after blank lines and
 * comments, or an empty `Str` when it starts with something else. It tells the package of a file
 * without tokenizing it, so that a file of another package in the folder does not matter, whatever
 * it has.
 */
static Str package_source_name(Str source) {
    size_t offset = 0;
    // Every iteration takes a line or the space before it, so there are no more than bytes.
    for (size_t i = 0; i <= source.length && offset < source.length; i += 1) {
        char character = source.bytes[offset];
        if (character == ' ' || character == '\t' || character == '\r' || character == '\n') {
            offset += 1;
            continue;
        }
        if (character != '/' || offset + 1 >= source.length || source.bytes[offset + 1] != '/') {
            break;
        }
        while (offset < source.length && source.bytes[offset] != '\n') {
            offset += 1;
        }
    }
    Str keyword = STR("package");
    if (offset + keyword.length >= source.length ||
        not str_equals(str_make(source.bytes + offset, keyword.length), keyword) ||
        source.bytes[offset + keyword.length] != ' ') {
        return STR_EMPTY;
    }
    offset += keyword.length;
    while (offset < source.length && source.bytes[offset] == ' ') {
        offset += 1;
    }
    size_t start = offset;
    while (offset < source.length && package_is_name_byte(source.bytes[offset])) {
        offset += 1;
    }
    if (offset == start) {
        return STR_EMPTY;
    }
    return str_make(source.bytes + start, offset - start);
}

/**
 * Returns the name of the package that the tokens of a file start with, `package name`, or an empty
 * `Str` when they do not, which the parser reports.
 */
static Str package_tokens_package_name(Token const *tokens, size_t count) {
    if (count >= 3 && tokens[0].kind == TOKEN_KIND_INDENTATION &&
        tokens[1].kind == TOKEN_KIND_KEYWORD_PACKAGE && tokens[2].kind == TOKEN_KIND_IDENTIFIER) {
        return tokens[2].payload.identifier.text;
    }
    return STR_EMPTY;
}

/**
 * Makes one token of a package name, a dot and a name that are written one after the other, which
 * are three tokens, where the package name is one of `names` and no dot is before it, which would
 * make it a field. The text of the token is the three, which are together in the source. A `names`
 * of NULL takes every name for one of a package, see `packages_outline_tokens_qualify`.
 */
static void package_tokens_qualify(Token *tokens, size_t *count, Package_Names const *names) {
    // The tokens that stay are moved down as they are passed, so that each is moved once.
    size_t length = *count;
    size_t kept = 0;
    for (size_t i = 0; i < length; i += 1) {
        tokens[kept] = tokens[i];
        kept += 1;
        if (i + 2 >= length || tokens[i].kind != TOKEN_KIND_IDENTIFIER ||
            tokens[i + 1].kind != TOKEN_KIND_DOT || tokens[i + 2].kind != TOKEN_KIND_IDENTIFIER ||
            (kept >= 2 && tokens[kept - 2].kind == TOKEN_KIND_DOT)) {
            continue;
        }
        Str package = tokens[i].payload.identifier.text;
        Str name = tokens[i + 2].payload.identifier.text;
        bool is_package = names == NULL;
        for (size_t j = 0; names != NULL && j < names->count; j += 1) {
            is_package = is_package || str_equals(names->names[j], package);
        }
        // No space is in between, so the three are one text in the source.
        if (not is_package ||
            tokens[i + 1].source_offset != tokens[i].source_offset + package.length ||
            tokens[i + 2].source_offset != tokens[i + 1].source_offset + 1) {
            continue;
        }
        tokens[kept - 1].payload.identifier.text =
            str_make(package.bytes, package.length + 1 + name.length);
        // The dot and the name of the definition are part of this token now.
        i += 2;
    }
    *count = kept;
}

/**
 * Returns room for a new name of `length` bytes that is made of `source`, and notes where it came
 * from, or returns NULL when there is no room.
 */
static char *package_name_reserve(Package_Mangling *mangling, size_t length, Str source) {
    Packages *packages = mangling->packages;
    if (length > PACKAGE_NAMES_SIZE_BYTES_MAX - packages->names_length ||
        packages->origin_count == mangling->origin_count_max) {
        mangling->is_full = true;
        return NULL;
    }
    char *place = packages->names + packages->names_length;
    packages->origins[packages->origin_count] =
        (Package_Origin){.text = str_make(place, length), .source = source};
    packages->origin_count += 1;
    packages->names_length += length;
    return place;
}

static bool package_names_has(Package_Mangling const *mangling, Str name) {
    // Some nodes have no name, such as a procedure that returns nothing.
    return name.bytes != NULL && name_table_find(mangling->definitions, name) != NULL;
}

/**
 * Gives `name` with the package name before it when it is the name of a definition of the package,
 * and `name` itself when it is not.
 */
static Str package_mangle_name(Package_Mangling *mangling, Str name) {
    if (not package_names_has(mangling, name)) {
        return name;
    }
    size_t length = mangling->prefix.length + 1 + name.length;
    char *place = package_name_reserve(mangling, length, name);
    if (place == NULL) {
        return name;
    }
    memcpy(place, mangling->prefix.bytes, mangling->prefix.length);
    place[mangling->prefix.length] = '.';
    memcpy(place + mangling->prefix.length + 1, name.bytes, name.length);
    return str_make(place, length);
}

/**
 * Gives `text`, which is a type as it is written, such as `^File` or `[4]File`, with the package
 * name before each name in it that is the name of a definition of the package. Where a name is
 * after a dot it is of another package, and is left as it is.
 */
static Str package_mangle_text(Package_Mangling *mangling, Str text) {
    // The text is made in two passes: the first counts what is added, and the second writes it.
    size_t added = 0;
    size_t i = 0;
    while (i < text.length) {
        if (not package_is_name_byte(text.bytes[i])) {
            i += 1;
            continue;
        }
        size_t start = i;
        while (i < text.length && package_is_name_byte(text.bytes[i])) {
            i += 1;
        }
        bool is_after_dot = start > 0 && text.bytes[start - 1] == '.';
        bool is_before_dot = i < text.length && text.bytes[i] == '.';
        Str word = str_make(text.bytes + start, i - start);
        bool is_number = text.bytes[start] >= '0' && text.bytes[start] <= '9';
        if (not is_number && not is_after_dot && not is_before_dot &&
            package_names_has(mangling, word)) {
            added += mangling->prefix.length + 1;
        }
    }
    if (added == 0) {
        return text;
    }

    char *place = package_name_reserve(mangling, text.length + added, text);
    if (place == NULL) {
        return text;
    }
    size_t length = 0;
    i = 0;
    while (i < text.length) {
        if (not package_is_name_byte(text.bytes[i])) {
            place[length] = text.bytes[i];
            length += 1;
            i += 1;
            continue;
        }
        size_t start = i;
        while (i < text.length && package_is_name_byte(text.bytes[i])) {
            i += 1;
        }
        bool is_after_dot = start > 0 && text.bytes[start - 1] == '.';
        bool is_before_dot = i < text.length && text.bytes[i] == '.';
        Str word = str_make(text.bytes + start, i - start);
        bool is_number = text.bytes[start] >= '0' && text.bytes[start] <= '9';
        if (not is_number && not is_after_dot && not is_before_dot &&
            package_names_has(mangling, word)) {
            memcpy(place + length, mangling->prefix.bytes, mangling->prefix.length);
            length += mangling->prefix.length;
            place[length] = '.';
            length += 1;
        }
        memcpy(place + length, word.bytes, word.length);
        length += word.length;
    }
    assert(length == text.length + added);
    return str_make(place, length);
}

/**
 * Gives the names of the definitions of the package in the file whose nodes are from `start` to
 * `end` the name of the package before them, and the same in each reference to one in the file: a
 * name, a call, a type, and a struct literal. So the package keeps calling `file_open` that, while
 * every other package calls it `mu.file_open`.
 */
static Package_Status package_mangle(Package_Mangling *mangling, Ast_Node *nodes, size_t start,
                                     size_t end) {
    assert(nodes[start].node_type == AST_NODE_TYPE_MODULE);

    for (size_t i = start; i < end; i += 1) {
        Ast_Node *node = &nodes[i];
        switch (node->node_type) {
        case AST_NODE_TYPE_CONSTANT_DEFINITION:
            // The types of `type_info_of` have the same names in every package.
            if (not ast_definition_is_reflection_type(node) &&
                not ast_definition_is_context_type(node)) {
                node->payload.constant_definition.name =
                    package_mangle_name(mangling, node->payload.constant_definition.name);
            }
            break;
        case AST_NODE_TYPE_GLOBAL_VARIABLE_DEFINITION:
            node->payload.global_variable_definition.name =
                package_mangle_name(mangling, node->payload.global_variable_definition.name);
            break;
        case AST_NODE_TYPE_IDENTIFIER:
            node->payload.identifier.name =
                package_mangle_name(mangling, node->payload.identifier.name);
            break;
        case AST_NODE_TYPE_CALL:
            node->payload.call.name = package_mangle_name(mangling, node->payload.call.name);
            break;
        case AST_NODE_TYPE_ATTRIBUTE_USE:
            node->payload.attribute.name =
                package_mangle_name(mangling, node->payload.attribute.name);
            break;
        case AST_NODE_TYPE_TYPE_NAME:
            node->payload.type_name.name =
                package_mangle_text(mangling, node->payload.type_name.name);
            break;
        case AST_NODE_TYPE_CAST:
        case AST_NODE_TYPE_TRANSMUTE:
            node->payload.cast.type_name =
                package_mangle_text(mangling, node->payload.cast.type_name);
            break;
        case AST_NODE_TYPE_STRUCT_LITERAL:
            node->payload.struct_literal.name =
                package_mangle_text(mangling, node->payload.struct_literal.name);
            break;
        case AST_NODE_TYPE_PROCEDURE:
        case AST_NODE_TYPE_PROCEDURE_TYPE:
            node->payload.procedure.return_type =
                package_mangle_text(mangling, node->payload.procedure.return_type);
            break;
        default:
            break;
        }
        if (mangling->is_full) {
            return PACKAGE_STATUS_LIMIT;
        }
    }
    return PACKAGE_STATUS_OK;
}
