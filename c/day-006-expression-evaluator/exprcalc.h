/*
 * Day 6 — exact arithmetic expression evaluator (C11).
 *
 * A tokenizer, a precedence-climbing parser, an evaluator over scaled 64-bit
 * integers and text/JSON renderers, matched byte for byte with the Python and
 * Java versions of the same day.
 *
 * This header is the public surface: dynamic buffers, strict UTF-8 decoding
 * into code points, the scaled arithmetic, the tokenizer, the parser, the
 * evaluator and the renderers. Everything works without external libraries.
 */
#ifndef EXPRCALC_H
#define EXPRCALC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* -- dynamic byte buffer -------------------------------------------------- */

/* A growable string that is always NUL-terminated once initialized. */
typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} ec_buffer;

void ec_buffer_init(ec_buffer *buffer);
void ec_buffer_free(ec_buffer *buffer);
bool ec_buffer_append(ec_buffer *buffer, const char *text);
bool ec_buffer_append_n(ec_buffer *buffer, const char *text, size_t length);
bool ec_buffer_append_char(ec_buffer *buffer, char c);

/* -- errors --------------------------------------------------------------- */

/* A tokenizer, parser or evaluator error at a position in the source. */
typedef struct {
    int line;
    int column;
    char message[512];
} ec_error;

void ec_error_set(ec_error *error, int line, int column, const char *format, ...);

/* -- text: strict UTF-8 decoding into Unicode code points ----------------- */

/* Text decoded to code points (one uint32_t per Unicode scalar value). */
typedef struct {
    uint32_t *data;
    size_t length;
} ec_text;

/*
 * Decodes bytes as strict UTF-8. On failure returns false and writes the
 * message "'name' is not valid UTF-8 (byte offset N)." into message. One
 * leading U+FEFF is dropped.
 */
bool ec_decode_utf8(const unsigned char *bytes, size_t length, const char *name,
                    ec_text *text, char *message, size_t message_len);
void ec_text_free(ec_text *text);

/* -- scaled fixed-point numbers ------------------------------------------- */

#define EC_SCALE 1000000LL
#define EC_FRACTION_DIGITS 6
#define EC_MAX_MAGNITUDE 1000000000000LL
#define EC_MAX_UNITS 1000000000000000000LL
#define EC_MAX_EXPONENT 1000LL

/*
 * Every arithmetic function stores its result through out and returns true,
 * or returns false and points *fault at a static message. Rounding is half
 * away from zero; results are limited to +/- EC_MAX_UNITS.
 */
bool ec_scaled_add(int64_t left, int64_t right, int64_t *out, const char **fault);
bool ec_scaled_subtract(int64_t left, int64_t right, int64_t *out, const char **fault);
bool ec_scaled_negate(int64_t value, int64_t *out, const char **fault);
bool ec_scaled_multiply(int64_t left, int64_t right, int64_t *out, const char **fault);
bool ec_scaled_divide(int64_t left, int64_t right, int64_t *out, const char **fault);
bool ec_scaled_modulo(int64_t left, int64_t right, int64_t *out, const char **fault);
bool ec_scaled_power(int64_t base, int64_t exponent_units, int64_t *out,
                     const char **fault);

/* Formats units with no trailing fraction zeros into out (e.g. "3", "-0.25"). */
void ec_format_units(int64_t units, char *out, size_t out_len);

/* -- tokenizer ------------------------------------------------------------ */

typedef enum {
    EC_TOKEN_NUMBER,
    EC_TOKEN_IDENT,
    EC_TOKEN_PLUS,
    EC_TOKEN_MINUS,
    EC_TOKEN_STAR,
    EC_TOKEN_SLASH,
    EC_TOKEN_PERCENT,
    EC_TOKEN_CARET,
    EC_TOKEN_LPAREN,
    EC_TOKEN_RPAREN,
    EC_TOKEN_EQUALS,
    EC_TOKEN_SEP,
    EC_TOKEN_EOF
} ec_token_kind;

typedef struct {
    ec_token_kind kind;
    int line;
    int column;
    int64_t units;      /* EC_TOKEN_NUMBER */
    size_t text_start;  /* index into the ec_text source (code points) */
    size_t text_length; /* length in code points */
} ec_token;

typedef struct {
    ec_token *data;
    size_t length;
    size_t capacity;
} ec_token_list;

void ec_token_list_init(ec_token_list *tokens);
void ec_token_list_free(ec_token_list *tokens);
bool ec_tokenize(const ec_text *text, ec_token_list *tokens, ec_error *error);

/* Appends the token's text (UTF-8) to out. */
bool ec_token_text(const ec_text *text, const ec_token *token, ec_buffer *out);

/* Appends how the token is named in an error message ("number '12'", "'+'"). */
bool ec_describe_token(const ec_text *text, const ec_token *token, ec_buffer *out);

/* Appends one code point encoded as UTF-8. */
bool ec_append_codepoint(ec_buffer *buffer, uint32_t code_point);

/* -- parser --------------------------------------------------------------- */

typedef enum {
    EC_NODE_NUMBER,
    EC_NODE_VARIABLE,
    EC_NODE_UNARY,
    EC_NODE_BINARY
} ec_node_kind;

typedef struct ec_node ec_node;

struct ec_node {
    ec_node_kind kind;
    int line;
    int column;
    int64_t units;   /* EC_NODE_NUMBER */
    char *name;      /* EC_NODE_VARIABLE (owned) */
    char op;         /* EC_NODE_UNARY / EC_NODE_BINARY */
    ec_node *left;   /* operand or left side (owned) */
    ec_node *right;  /* right side (owned, EC_NODE_BINARY only) */
};

typedef enum {
    EC_STMT_ASSIGNMENT,
    EC_STMT_EXPRESSION
} ec_statement_kind;

typedef struct {
    ec_statement_kind kind;
    char *name; /* EC_STMT_ASSIGNMENT (owned) */
    int line;
    int column;
    ec_node *expression; /* owned */
} ec_statement;

typedef struct {
    ec_statement *data;
    size_t length;
    size_t capacity;
} ec_program;

void ec_program_init(ec_program *program);
void ec_program_free(ec_program *program);
bool ec_parse_program(const ec_text *text, const ec_token_list *tokens,
                      ec_program *program, ec_error *error);

/* -- evaluator ------------------------------------------------------------ */

typedef struct {
    char *name; /* owned */
    int64_t value;
} ec_variable;

typedef struct {
    ec_variable *data;
    size_t length;
    size_t capacity;
} ec_environment;

void ec_environment_init(ec_environment *environment);
void ec_environment_free(ec_environment *environment);

/* Evaluates statements in order; results is malloc'ed and owned by the caller. */
bool ec_evaluate_program(const ec_program *program, int64_t **results,
                         size_t *result_count, ec_environment *environment,
                         ec_error *error);

/* -- rendering ------------------------------------------------------------ */

bool ec_render_text(ec_buffer *out, const int64_t *results, size_t result_count);
bool ec_render_json(ec_buffer *out, const int64_t *results, size_t result_count,
                    const ec_environment *environment);
bool ec_json_quote(ec_buffer *out, const char *text);

/* -- whole program -------------------------------------------------------- */

/*
 * Tokenizes, parses, evaluates and renders program as text or JSON into out.
 * On failure returns false with error filled in and out left untouched.
 */
bool ec_run(const ec_text *program, bool as_json, ec_buffer *out, ec_error *error);

#endif /* EXPRCALC_H */
