#ifndef MIALU_H_TOKENIZER
#define MIALU_H_TOKENIZER

#include <stdint.h>

#include <mialu/array_slice.h>
#include <mialu/static_assert.h>
#include <mialu/str.h>

typedef enum {
    /**
     * Tokens consisting of a single character are represented by their ASCII value:
     */
    TOKEN_KIND_ASTERISK = '*',
    /**
     * The bitwise and, as in `a & b`.
     */
    TOKEN_KIND_AMPERSAND = '&',
    /**
     * The braces around the elements of an array literal, and the brackets around the length of an
     * array type and around the index of a subscript.
     */
    TOKEN_KIND_BRACE_LEFT = '{',
    TOKEN_KIND_BRACE_RIGHT = '}',
    TOKEN_KIND_BRACKET_LEFT = '[',
    TOKEN_KIND_BRACKET_RIGHT = ']',
    /**
     * Written after a type to make it a pointer type, as in `^Int`, and after an expression to
     * follow the pointer that it is, as in `p^`.
     */
    TOKEN_KIND_CARET = '^',
    TOKEN_KIND_COMMA = ',',
    /**
     * The dot of a field access, as in `p.age`.
     * `..<` and `..<=` are the tokens of a range.
     */
    TOKEN_KIND_DOT = '.',
    TOKEN_KIND_EQUALS = '=',
    TOKEN_KIND_GREATER = '>',
    /**
     * Starts the attribute list of a definition, such as `#(static)`.
     */
    TOKEN_KIND_HASH = '#',
    TOKEN_KIND_LESS = '<',
    TOKEN_KIND_MINUS = '-',
    TOKEN_KIND_PARENTHESIS_LEFT = '(',
    TOKEN_KIND_PARENTHESIS_RIGHT = ')',
    /**
     * The modulo of a division that truncates, as in `a % b`.
     */
    TOKEN_KIND_PERCENT = '%',
    /**
     * Written before an expression to take its address, as in `@x`.
     */
    TOKEN_KIND_AT = '@',
    /**
     * The bitwise or, as in `a | b`.
     */
    TOKEN_KIND_PIPE = '|',
    TOKEN_KIND_PLUS = '+',
    TOKEN_KIND_SLASH = '/',
    /**
     * The bitwise xor, as in `a ~ b`.
     */
    TOKEN_KIND_TILDE = '~',
    TOKEN_KIND_TYPE_SEPARATOR = ':',

    /**
     * Tokens consisting of multiple characters are represented by a unique value, which starts
     * above the ASCII range so that it cannot be the value of a single-character token:
     */
    TOKEN_KIND_ARROW = 256,
    /**
     * `&~`, the bitwise and-not, as in `a &~ b`.
     */
    TOKEN_KIND_AMPERSAND_TILDE,
    /**
     * `%%`, the remainder of a division that rounds down, as in `a %% b`.
     */
    TOKEN_KIND_PERCENT_PERCENT,
    TOKEN_KIND_ASTERISK_EQUALS,
    /**
     * `//` and the rest of the line, which can follow code on the same line or stand alone.
     * The parser never sees it, see `tokens_without_comments`.
     */
    TOKEN_KIND_COMMENT,
    /**
     * One or more lines in a row that each start with `///`, as a single token.
     * A line without it, a blank line and a comment of the other kind all end it, and it is always
     * alone on its lines.
     * The parser never sees it either.
     */
    TOKEN_KIND_DOCUMENTATION_COMMENT,
    /**
     * `...`, which stands where the body of a procedure would be, for a procedure that is defined
     * elsewhere.
     */
    TOKEN_KIND_ELLIPSIS,
    TOKEN_KIND_EQUALS_EQUALS,
    /**
     * A decimal number with a fractional part, such as `1.5`.
     * See `AST_NODE_TYPE_FLOAT_LITERAL`.
     */
    TOKEN_KIND_FLOAT_LITERAL,
    TOKEN_KIND_GREATER_EQUALS,
    TOKEN_KIND_IDENTIFIER,
    TOKEN_KIND_INDENTATION,
    TOKEN_KIND_INTEGER_LITERAL,
    TOKEN_KIND_KEYWORD_AND,
    TOKEN_KIND_KEYWORD_ATTR,
    TOKEN_KIND_KEYWORD_BREAK,
    /**
     * Starts a case of a match statement, see `AST_NODE_TYPE_MATCH_CASE`, or of a union match.
     */
    TOKEN_KIND_KEYWORD_CASE,
    /**
     * Starts a cast, `cast(Int)x`, see `AST_NODE_TYPE_CAST`.
     */
    TOKEN_KIND_KEYWORD_CAST,
    TOKEN_KIND_KEYWORD_CONST,
    /**
     * The hidden context of a procedure, see `AST_NODE_TYPE_IDENTIFIER`: it is parsed as a use of
     * the name `context`.
     */
    TOKEN_KIND_KEYWORD_CONTEXT,
    TOKEN_KIND_KEYWORD_CONTINUE,
    /**
     * Runs the statement after it when the block that it is in is left, see
     * `AST_NODE_TYPE_DEFER_STATEMENT`.
     */
    TOKEN_KIND_KEYWORD_DEFER,
    /**
     * The length of a dynamic array type, `[dynamic]Int`, see `AST_ARRAY_LENGTH_DYNAMIC`.
     */
    TOKEN_KIND_KEYWORD_DYNAMIC,
    TOKEN_KIND_KEYWORD_ELSE,
    TOKEN_KIND_KEYWORD_ENUM,
    TOKEN_KIND_KEYWORD_FALSE,
    TOKEN_KIND_KEYWORD_FOR,
    TOKEN_KIND_KEYWORD_FOREIGN,
    TOKEN_KIND_KEYWORD_IF,
    TOKEN_KIND_KEYWORD_IMPORT,
    TOKEN_KIND_KEYWORD_IN,
    /**
     * Starts a match statement, see `AST_NODE_TYPE_MATCH_STATEMENT`, and follows `union` in a union
     * match.
     */
    /**
     * Starts the type of a map, `map[Str]Int`, and a map literal, see `parse_map_literal`.
     */
    TOKEN_KIND_KEYWORD_MAP,
    TOKEN_KIND_KEYWORD_MATCH,
    TOKEN_KIND_KEYWORD_NIL,
    TOKEN_KIND_KEYWORD_NOT,
    TOKEN_KIND_KEYWORD_OR,
    /**
     * Starts the package definition that every source file begins with, `package name`.
     */
    TOKEN_KIND_KEYWORD_PACKAGE,
    TOKEN_KIND_KEYWORD_PROC,
    TOKEN_KIND_KEYWORD_RETURN,
    TOKEN_KIND_KEYWORD_STRUCT,
    /**
     * Starts a transmute, `transmute([]Byte)text`, see `AST_NODE_TYPE_CAST`.
     */
    TOKEN_KIND_KEYWORD_TRANSMUTE,
    TOKEN_KIND_KEYWORD_TRUE,
    /**
     * The type of a type parameter, as in `$T: type_id`:
     * the parameter is a type, which a call gives, and not a value.
     */
    TOKEN_KIND_KEYWORD_TYPE_ID,
    TOKEN_KIND_KEYWORD_TYPE_INFO_OF,
    TOKEN_KIND_KEYWORD_TYPE_OF,
    TOKEN_KIND_KEYWORD_UNION,
    /**
     * `:` and a name with nothing in between, such as `:outer`.
     * The name without the `:` is in the `identifier` payload.
     */
    TOKEN_KIND_LABEL,
    TOKEN_KIND_LESS_EQUALS,
    TOKEN_KIND_MINUS_EQUALS,
    TOKEN_KIND_NOT_EQUALS,
    TOKEN_KIND_PLUS_EQUALS,
    /**
     * `++`, which joins the text of two constants, see `AST_NODE_TYPE_CONCATENATION`.
     */
    TOKEN_KIND_PLUS_PLUS,
    /**
     * `..`, which stands for every element of an array literal, `[3]Int { .. = 0 }`.
     */
    TOKEN_KIND_DOT_DOT,
    /**
     * `..<` and `..<=`, which are the ends of an exclusive and of an inclusive range.
     */
    TOKEN_KIND_RANGE_EXCLUSIVE,
    TOKEN_KIND_RANGE_INCLUSIVE,
    /**
     * One character between single quotes, such as `'A'`, `'芋'` or `'🚀'`.
     * See `AST_NODE_TYPE_RUNE_LITERAL`.
     */
    TOKEN_KIND_RUNE_LITERAL,
    /**
     * `<<`, which shifts the bits of a number toward its highest bit, as in `a << n`.
     */
    TOKEN_KIND_SHIFT_LEFT,
    /**
     * `>>`, which shifts the bits of a number toward its lowest bit, as in `a >> n`.
     */
    TOKEN_KIND_SHIFT_RIGHT,
    TOKEN_KIND_SLASH_EQUALS,
    TOKEN_KIND_STRING_LITERAL,
    /**
     * `$` and a name with nothing in between, such as `$T`, which declares the name as a type
     * parameter of a procedure, see `AST_NODE_TYPE_TYPE_NAME`.
     * The `identifier` payload is the whole text, with the `$`, so that the type that it is part of
     * is one view of the source.
     */
    TOKEN_KIND_TYPE_PARAMETER,

    TOKEN_KIND_END,
} Token_Kind;

typedef struct {
    Token_Kind kind;
    // The byte offset of the token in the source, so that later stages can say where an error
    // is. It fits in the 4 bytes of padding after the enum, and sources are far below 4 GiB.
    uint32_t source_offset;
    // This union is named, because unnamed unions are C11 and the project uses C99.
    // Only the member that matches `kind` is meaningful.
    union {
        struct {
            // The number of indentation levels, where one level is four spaces. Zero for a line
            // that is not indented.
            uint32_t level;
        } indentation;
        struct {
            // The bytes of the comment as they are in the source, as a view of it, from the first
            // slash to the end of the last line, without the final line break. So a documentation
            // comment of several lines has the line breaks, the indentation and the `///` of the
            // lines after the first in it. They are valid UTF-8, which the tokenizer checks.
            Str text;
        } comment;
        struct {
            // The value that the digits are nearest to, as a `double`. A literal that is above the
            // largest `double` is rejected by the tokenizer.
            double value;
        } float_literal;
        struct {
            Str text;
        } identifier;
        struct {
            // Signed so that it can later hold the result of negating a literal.
            // Literals that do not fit are rejected by the tokenizer.
            int64_t value;
        } integer_literal;
        struct {
            // The Unicode code point of the character between the quotes, which is at most
            // U+10FFFF and not a surrogate, U+D800 to U+DFFF.
            uint32_t value;
        } rune_literal;
        struct {
            // The bytes between the quotes, as a view of the source text. They are valid UTF-8,
            // which the tokenizer checks. It is never NULL, also for the empty string, so that
            // its position in the source can be worked out.
            Str text;
        } string_literal;
    } payload;
} Token;

// The enum is 4 bytes in GCC and `source_offset` fills the 4 bytes after it. The largest payload
// is 16 bytes.
STATIC_ASSERT(sizeof(Token) == 24, token_size_is_24_bytes);

typedef enum {
    TOKENIZE_STATUS_OK,
    /**
     * A comment has bytes that are not valid UTF-8.
     * `error_offset` is where the first bad character starts.
     */
    TOKENIZE_STATUS_COMMENT_ENCODING_INVALID,
    /**
     * A `///` that has code before it on its line.
     * It documents the code after it, so it has to be on lines of its own, and a note about the
     * code on the same line is a `//` comment.
     * `error_offset` is where the `///` starts.
     */
    TOKENIZE_STATUS_DOCUMENTATION_COMMENT_TRAILING,
    /**
     * A character of a float literal after its dot that is not a digit, such as the `f` of `1.5f`
     * or the `e` of `1.5e3`, which the language does not have.
     * `error_offset` is where the character is.
     */
    TOKENIZE_STATUS_FLOAT_LITERAL_DIGIT_INVALID,
    /**
     * A float literal that has more characters than `TOKENIZER_FLOAT_LITERAL_LENGTH_MAX`.
     * `error_offset` is where the literal starts.
     */
    TOKENIZE_STATUS_FLOAT_LITERAL_TOO_LONG,
    /**
     * The value of a float literal is above the largest `double`, which is about 1.8e308.
     * `error_offset` is where the literal starts.
     */
    TOKENIZE_STATUS_FLOAT_LITERAL_TOO_LARGE,
    /**
     * A digit separator `_` that is not between two digits in a float literal, such as `1.5_`.
     * `error_offset` is where the separator is.
     */
    TOKENIZE_STATUS_FLOAT_LITERAL_SEPARATOR_INVALID,
    TOKENIZE_STATUS_INDENTATION_TAB,
    TOKENIZE_STATUS_INDENTATION_WIDTH_INVALID,
    /**
     * A character of an integer literal that is not a digit of its base, such as the `2` of
     * `0b102`, the `g` of `0xfg` or the `a` of `12a`.
     * `error_offset` is where the character is.
     */
    TOKENIZE_STATUS_INTEGER_LITERAL_DIGIT_INVALID,
    /**
     * A `0b` or `0x` that has no digits after it.
     * `error_offset` is where the literal starts.
     */
    TOKENIZE_STATUS_INTEGER_LITERAL_DIGITS_MISSING,
    /**
     * A digit separator `_` that is not between two digits, such as in `1__000`, `1_` or `0x_FF`.
     * `error_offset` is where the separator is.
     */
    TOKENIZE_STATUS_INTEGER_LITERAL_SEPARATOR_INVALID,
    /**
     * The value of an integer literal is above the largest `Int`.
     * `error_offset` is where the literal starts.
     */
    TOKENIZE_STATUS_INTEGER_LITERAL_TOO_LARGE,
    /**
     * A label, a `:` and a name at the start of a statement, whose name is a reserved word.
     */
    TOKENIZE_STATUS_LABEL_INVALID,
    /**
     * An escape sequence of a string that is not one of the language, which are those of a rune
     * literal, see `TOKENIZE_STATUS_RUNE_LITERAL_ESCAPE_INVALID`.
     * `error_offset` is where the backslash is.
     */
    TOKENIZE_STATUS_STRING_LITERAL_ESCAPE_INVALID,
    /**
     * The string has bytes that are not valid UTF-8.
     * `error_offset` is where the first bad character starts.
     */
    TOKENIZE_STATUS_STRING_LITERAL_ENCODING_INVALID,
    /**
     * The string has no closing quote before the end of its line.
     */
    TOKENIZE_STATUS_STRING_LITERAL_UNTERMINATED,
    /**
     * `''`, a rune literal without a character.
     * `error_offset` is where the literal starts.
     */
    TOKENIZE_STATUS_RUNE_LITERAL_EMPTY,
    /**
     * The character of a rune literal is not valid UTF-8.
     * `error_offset` is where the first bad byte is.
     */
    TOKENIZE_STATUS_RUNE_LITERAL_ENCODING_INVALID,
    /**
     * An escape sequence of a rune literal that is not one of the language:
     * a backslash followed by a character that does not make one, such as `\q`, too few digits, as
     * in `\x4`, or a number that is not a Unicode character, such as the surrogate of `\ud800`, a
     * number above 0x10FFFF or an octal one above 255.
     * `error_offset` is where the backslash is.
     */
    TOKENIZE_STATUS_RUNE_LITERAL_ESCAPE_INVALID,
    /**
     * A rune literal that has more than one character, such as `'ab'`.
     * `error_offset` is where the literal starts.
     */
    TOKENIZE_STATUS_RUNE_LITERAL_TOO_LONG,
    /**
     * A rune literal that has no closing quote before the end of its line.
     * `error_offset` is where the literal starts.
     */
    TOKENIZE_STATUS_RUNE_LITERAL_UNTERMINATED,
    TOKENIZE_STATUS_TOKEN_LIMIT,
    /**
     * A type parameter, a `$` and a name, whose name is a reserved word.
     * `error_offset` is where the `$` is.
     */
    TOKENIZE_STATUS_TYPE_PARAMETER_INVALID,
    TOKENIZE_STATUS_UNEXPECTED_CHARACTER,
} Tokenize_Status;

/**
 * On `TOKENIZE_STATUS_OK` only `tokens` is meaningful: it is the filled start of the token buffer,
 * as `Token` elements. The last token is always `TOKEN_KIND_END`, and it appears only there, so
 * `tokens` is never empty. Otherwise `error_offset` is the byte offset in the source where
 * tokenizing stopped.
 */
typedef struct {
    Array_Slice tokens;
    size_t error_offset;
    Tokenize_Status status;
} Tokenize_Result;

/**
 * Splits `source` into tokens written to `token_buffer`, which holds `Token` elements. Skips
 * whitespace. Comments are tokens too. A line with only a comment has no indentation token, and
 * so no rule about the indentation applies to it, because it is not part of the structure of the
 * code. Stops at the first character that cannot start a token, since the language has no
 * error recovery yet. One element of `token_buffer` is reserved for the `TOKEN_KIND_END` token,
 * so
 * at most `token_buffer.length - 1` other tokens fit, and the buffer must hold at least one
 * element.
 *
 * The text of a string literal is a view of the source, unless the string has an escape sequence,
 * which stands for a character that is not the text as it is written. Then the text is written to
 * `text_buffer`, which holds `char` elements and has at least as many as the source has bytes,
 * because the text of an escape sequence is never longer than it is, and the text of the token is
 * a view of it. So the buffer must live as long as the tokens are used.
 */
Tokenize_Result tokenize(Str source, Array_Slice token_buffer, Array_Slice text_buffer);

/**
 * Copies the tokens of `tokens`, which holds `Token` elements, to `code_buffer` in the same order
 * but without the comments, and returns the filled start of it. This is what the parser takes: a
 * comment can stand between any two tokens, so lookahead in the parser would have to skip them
 * everywhere. The tokens of `tokens` are kept, for tools that want the comments. `code_buffer`
 * holds `Token` elements and must have room for `tokens.length` of them.
 */
Array_Slice tokens_without_comments(Array_Slice tokens, Array_Slice code_buffer);

#endif // MIALU_H_TOKENIZER
