/**
 * Creates a program of possibly many source files out of the one that the user gives. They find the
 * other files of its package, load the packages that the files import, directly or through each
 * other, and put the definitions of all of them together, so that the stages after the parser see
 * one module.
 *
 * A package is a folder: the files of a package are in one folder, and each starts with the same
 * `package name`. The files of a package see the definitions of each other without importing
 * anything. Each file imports the packages that it uses itself, and the libraries of its foreign
 * procedures.
 *
 * `import "world/terrain"` names the package in the folder `world/terrain` below the root: all its
 * `.mu` files, which have to have one package name. The root is the folder of the file that is
 * compiled, unless another one is given.
 *
 * `import "mu:filesystem"` names a source file of the library of a vendor: the text before the
 * colon is the vendor, and `mu` is the standard library of Mialu, and the text after it is the path
 * under the vendor, without `.mu`. The file is found in the directory `lib` that is next to the
 * compiler, as it is in a release, or else in the directory `src/mialu-std` of this project, which
 * is where a build from the sources finds it. A file of the library is imported by itself, and not
 * with the other files of its folder.
 *
 * The package of the file that is compiled is the file and the other `.mu` files of its folder that
 * have its package name. A file of another package in the folder is not part of it.
 *
 * The packages that a package imports are parsed before it, into the same buffer of nodes, and
 * their definitions are part of the program, but their names are the name of the package, a dot and
 * the name that the definition has, so that `height_at` of the package `terrain` is
 * `terrain.height_at` to the program. Inside the package that defines it, the name is written as it
 * is, and so is a name of a file of a library in another file of the same package that imports it.
 * The definitions of the package of the program keep their names. So a name of one package can
 * never be taken for a name of another, and two packages cannot have the same name. The package
 * name is in the source as three tokens, the name, a dot and the name of the definition, which are
 * made one token in the files that import the package, so the parser and the stages after it see
 * the name that it is.
 *
 * The order of use is `packages_make`, `packages_load` before the file that is compiled is parsed,
 * `packages_parse_program` after it, `packages_merge`, and `packages_free` at the end. Every node
 * says which file it is of, see `Ast_Node.file`: 0 is the file that is compiled, and
 * `packages_file` gives the others. `packages_locate` and `packages_source_of` tell which file a
 * diagnostic is about.
 */
#ifndef MIALU_H_PACKAGE
#define MIALU_H_PACKAGE

#include <stdbool.h>
#include <stddef.h>

#include <mialu/array_slice.h>
#include <mialu/ast.h>
#include <mialu/name_table.h>
#include <mialu/parser.h>
#include <mialu/str.h>
#include <mialu/tokenizer.h>

// Alphabetical, because nothing depends on the order.
typedef enum {
    /**
     * The packages that import each other, which is a loop:
     * the subject is the text of the import that closes it.
     */
    PACKAGE_STATUS_CYCLE,
    /**
     * A file cannot be read: it is not in any directory of the library, or it is larger than the
     * sources can be. The subject is the text of the import, or empty for a file of the package of
     * the program, and `path` is the file that was looked for.
     */
    PACKAGE_STATUS_FILE_UNREADABLE,
    /**
     * The folder of a package that is imported is not there, or has no `.mu` file.
     * The subject is the text of the import, and `path` the folder.
     */
    PACKAGE_STATUS_FOLDER_EMPTY,
    /**
     * A file has a block of foreign procedures and does not import the library of the block before
     * it, which each file that declares them does itself. The subject is the name of a procedure.
     */
    PACKAGE_STATUS_FOREIGN_IMPORT_MISSING,
    /**
     * The text of an import is not a path of names and slashes, with a vendor and a colon before it
     * for a file of a library. The subject is the text.
     */
    PACKAGE_STATUS_IMPORT_PATH_INVALID,
    /**
     * A file of the library imports a package that is not of a library, which it cannot know.
     * The subject is the text of the import.
     */
    PACKAGE_STATUS_LIBRARY_IMPORTS_LOCAL,
    /**
     * More files than the program can put together, or more imports below each other, or more text
     * for the names of the definitions than there is room for, or a folder with too many files.
     */
    PACKAGE_STATUS_LIMIT,
    /**
     * Two packages of the program have one name.
     * The subject is the name in the package line of the one that is imported later.
     */
    PACKAGE_STATUS_NAME_TAKEN,
    /**
     * The files of the folder of a package that is imported do not have one package name.
     * The subject is the name in the package line of the file that differs from the first.
     */
    PACKAGE_STATUS_NAMES_DIFFER,
    PACKAGE_STATUS_OK,
    /**
     * The memory for a file could not be provided.
     */
    PACKAGE_STATUS_OUT_OF_MEMORY,
    /**
     * A file does not parse:
     * `parse_result` and `code_tokens` say how, and `path` and `source` are the file.
     */
    PACKAGE_STATUS_PARSE_ERROR,
    /**
     * A parameter, a variable or an iterator of an imported package has the name of a definition of
     * the same package, which it would hide.
     * The subject is the name.
     */
    PACKAGE_STATUS_SHADOWS,
    /**
     * A name that a file declares, or a definition of its package, is the name of a package that
     * the file imports, so that the name with a dot after it could mean either. The subject is the
     * name.
     */
    PACKAGE_STATUS_SHADOWS_IMPORT,
    /**
     * A file does not tokenize:
     * `tokenize_result` says how, and `path` and `source` are the file.
     */
    PACKAGE_STATUS_TOKENIZE_ERROR,
    /**
     * The vendor of an import is not `mu`.
     * The subject is the text of the import.
     */
    PACKAGE_STATUS_VENDOR_UNKNOWN,
} Package_Status;

enum {
    /**
     * The most files that are put together with the file that is compiled: the other files of its
     * package, and the files of the packages that are imported.
     */
    PACKAGE_FILE_COUNT_MAX = 256,
    /**
     * The most packages that import each other in a chain, which is far more than a program needs
     * and bounds the recursion.
     */
    PACKAGE_DEPTH_MAX = 32,
    /**
     * The most bytes of text that the names of the definitions of the imported packages take, with
     * the package name that goes before each.
     */
    PACKAGE_NAMES_SIZE_BYTES_MAX = 16 * 1024 * 1024,
    /**
     * The most `.mu` files that a folder of a package has, and the most bytes that their names
     * take.
     */
    PACKAGE_FOLDER_FILE_COUNT_MAX = 4096,
    PACKAGE_FOLDER_NAMES_SIZE_BYTES_MAX = 256 * 1024,
};

/**
 * One file besides the one that is compiled. `source` is the bytes of the file, which the nodes
 * view, so it lives as long as `Packages`. The nodes of the file are from `node_start`, which is
 * its `AST_NODE_TYPE_MODULE`, up to but not including `node_end`. The tokens are held until the
 * file is parsed.
 */
typedef struct {
    char *path;
    Str source;
    // The text of the strings of the file that have escape sequences, which its tokens view.
    char *text;
    Token *tokens;
    Token *code_tokens;
    size_t code_token_count;
    size_t node_start;
    size_t node_end;
} Package_File;

/**
 * A package that is imported: the files from `file_start`, `file_count` of them, which
 * `import_text` imports. A file of a library is a package of its own here, with the name that it
 * has.
 */
typedef struct {
    Str import_text;
    Str name;
    size_t file_start;
    size_t file_count;
    bool is_library;
    bool is_loading;
} Package_Unit;

/**
 * Where a name that was given a package name came from: `text` is the new name, and `source` the
 * name in a file that it was made of, which an error about the new name points at.
 */
typedef struct {
    Str text;
    Str source;
} Package_Origin;

/**
 * The files besides the one that is compiled, and the memory that the names of their definitions
 * are in. It is made with `packages_make` and freed with `packages_free`.
 */
typedef struct {
    Package_File files[PACKAGE_FILE_COUNT_MAX];
    size_t file_count;
    Package_Unit units[PACKAGE_FILE_COUNT_MAX];
    size_t unit_count;
    // The files of the imported packages in the order that they were parsed, which has the files of
    // a package after those of the packages that it imports.
    size_t order[PACKAGE_FILE_COUNT_MAX];
    size_t order_count;
    // The other files of the package of the file that is compiled are the first ones, up to this
    // many. `program_name` is the name of that package, and `program_source` the source of the
    // file that is compiled.
    size_t program_file_count;
    Str program_name;
    Str program_source;
    // The texts of the names that are given a package name, and where each came from.
    char *names;
    size_t names_length;
    Package_Origin *origins;
    size_t origin_count;
    // The memory that the `.mu` files of a folder are listed in.
    char *folder_names;
    Str *folder_entries;
    // The directory of the library that is next to the compiler, and the one of this project, in
    // the order that they are looked in. The first is empty when the compiler cannot tell where it
    // is.
    char const *library_directories[2];
    char *executable_library;
    // The nodes below this one are of imported packages, and the others are of the package of the
    // program, those of the file that is compiled first.
    size_t imported_end;
} Packages;

/**
 * What came of putting the files together. When the status is not `PACKAGE_STATUS_OK`, `subject`
 * says what it is about, and views the source of a file, which `packages_locate` finds, and `path`
 * is a file or a folder that the status says. A tokenize or parse error is the one of the file at
 * `path`.
 */
typedef struct {
    Str subject;
    char const *path;
    Str source;
    Tokenize_Result tokenize_result;
    Array_Slice code_tokens;
    Parse_Result parse_result;
    Package_Status status;
} Package_Result;

/**
 * What `packages_load` and `packages_parse_program` work with: the path of the file that is
 * compiled, which the other files of its package are next to, the folder that the imports of
 * packages are relative to, or NULL for the folder of the file, the source and the code tokens of
 * the file, and the bounds of a file. `nodes` is the buffer that the files are parsed into, and
 * `table` holds `Name_Table_Entry` elements, as many as the nodes, for the tables of the names of
 * the definitions.
 */
typedef struct {
    char const *path;
    char const *root;
    Str source;
    Array_Slice *code_tokens;
    Array_Slice nodes;
    Array_Slice table;
    size_t source_size_bytes_max;
    size_t token_count_max;
} Package_Load;

/**
 * Makes `Packages` with no files, which looks for the library in `library_directory`, a directory
 * of this project that the build gives, and in the directory `lib` next to the compiler.
 */
Packages packages_make(char const *library_directory);

/**
 * Frees the memory of `packages`.
 */
void packages_free(Packages *packages);

/**
 * Prepares the tokens of a file to be parsed on their own, with no package loaded, which is enough
 * to say what it defines. The parser takes `package.name` as one name, and which names are of
 * packages is only known when they are loaded, so every `a.b` is made one name. A field that is
 * read is then taken for such a name, so the tree is only good for the names of the definitions
 * and of what is in them.
 */
void packages_outline_tokens_qualify(Array_Slice *code_tokens);

/**
 * Reads and tokenizes the other files of the package of the file that is compiled, and reads,
 * tokenizes and parses the files of every package that they import, and the ones that those import,
 * into the nodes from the first one. The names with a package name in front of them become one
 * token in the code tokens of the file that is compiled, whose length is the one afterwards. The
 * file is parsed next, with `parse_at` from `packages->imported_end`.
 */
Package_Result packages_load(Packages *packages, Package_Load const *load);

/**
 * Parses the other files of the package of the program after the file that was compiled, whose
 * successful parse is `parsed`, and sets the length of its nodes to the end of the last one. Then
 * checks what only a file can tell: that it imports the libraries of its foreign procedures, and
 * that no name that it declares, or of the package, is that of a package that it imports.
 */
Package_Result packages_parse_program(Packages *packages, Package_Load const *load,
                                      Parse_Result *parsed);

/**
 * Puts the definitions of the imported packages and of the package of the program, whose file that
 * is compiled has the module `root`, into the children of `root`: the imported ones first, in the
 * order that they were parsed, which has a package after the ones that it imports, then those of
 * the file that is compiled, and those of the other files of its package. An import statement is
 * taken out, and so is an `import foreign` that an earlier file has the same of already, and a type
 * of `type_info_of` that an earlier file has. `nodes` has the nodes of all of them.
 */
void packages_merge(Packages const *packages, Ast_Node *nodes, Ast_Node_Index root);

/**
 * Returns the file of the number `file` of a node, which is not 0, see `Ast_Node.file`.
 */
Package_File const *packages_file(Packages const *packages, size_t file);

/**
 * Finds which file besides the one that is compiled `subject`, a view of a source, is part of, and
 * gives its path and source. Returns false when it is not part of any, as when it is part of the
 * file that is compiled.
 */
bool packages_locate(Packages const *packages, Str subject, char const **path, Str *source);

/**
 * Returns the text of a source that `subject` stands for: `subject` itself when it is not one of
 * the names that were given a package name, and otherwise the name in a source that the new name
 * was made of. `packages` can be NULL.
 */
Str packages_source_of(Packages const *packages, Str subject);

#endif // MIALU_H_PACKAGE
