/*
 * Day 6 — exact arithmetic expression evaluator.
 *
 * Sections, in the order the data flows:
 *   1. dynamic byte buffers and error messages
 *   2. strict UTF-8 decoding into code points
 *   3. scaled 64-bit fixed-point arithmetic
 *   4. tokenizer
 *   5. precedence-climbing parser building a syntax tree
 *   6. evaluator over the tree with a shared variable environment
 *   7. text and JSON renderers
 *   8. ec_run, which ties the pipeline together
 */
#include "exprcalc.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ISO C does not define a 128-bit integer type; GCC and Clang both provide
 * one, and __extension__ keeps -Wpedantic quiet. Every intermediate product of
 * two values bounded by EC_MAX_UNITS (1e18) is at most 1e36, which fits. */
__extension__ typedef __int128 ec_wide;

/* ====================================================================== */
/* 1. Buffers and errors                                                   */
/* ====================================================================== */

void ec_buffer_init(ec_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void ec_buffer_free(ec_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(ec_buffer *buffer, size_t extra)
{
    size_t needed = buffer->length + extra + 1;
    if (needed <= buffer->capacity) {
        return true;
    }
    size_t capacity = buffer->capacity == 0 ? 64 : buffer->capacity;
    while (capacity < needed) {
        if (capacity > (size_t)-1 / 2) {
            return false;
        }
        capacity *= 2;
    }
    char *grown = realloc(buffer->data, capacity);
    if (grown == NULL) {
        return false;
    }
    buffer->data = grown;
    buffer->capacity = capacity;
    return true;
}

bool ec_buffer_append_n(ec_buffer *buffer, const char *text, size_t length)
{
    if (!buffer_reserve(buffer, length)) {
        return false;
    }
    if (length > 0) {
        memcpy(buffer->data + buffer->length, text, length);
    }
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return true;
}

bool ec_buffer_append(ec_buffer *buffer, const char *text)
{
    return ec_buffer_append_n(buffer, text, strlen(text));
}

bool ec_buffer_append_char(ec_buffer *buffer, char c)
{
    return ec_buffer_append_n(buffer, &c, 1);
}

void ec_error_set(ec_error *error, int line, int column, const char *format, ...)
{
    error->line = line;
    error->column = column;
    va_list args;
    va_start(args, format);
    vsnprintf(error->message, sizeof error->message, format, args);
    va_end(args);
}

/* ====================================================================== */
/* 2. Strict UTF-8 decoding into code points                               */
/* ====================================================================== */

bool ec_append_codepoint(ec_buffer *buffer, uint32_t code_point)
{
    char bytes[4];
    size_t length;
    if (code_point < 0x80) {
        bytes[0] = (char)code_point;
        length = 1;
    } else if (code_point < 0x800) {
        bytes[0] = (char)(0xC0 | (code_point >> 6));
        bytes[1] = (char)(0x80 | (code_point & 0x3F));
        length = 2;
    } else if (code_point < 0x10000) {
        bytes[0] = (char)(0xE0 | (code_point >> 12));
        bytes[1] = (char)(0x80 | ((code_point >> 6) & 0x3F));
        bytes[2] = (char)(0x80 | (code_point & 0x3F));
        length = 3;
    } else {
        bytes[0] = (char)(0xF0 | (code_point >> 18));
        bytes[1] = (char)(0x80 | ((code_point >> 12) & 0x3F));
        bytes[2] = (char)(0x80 | ((code_point >> 6) & 0x3F));
        bytes[3] = (char)(0x80 | (code_point & 0x3F));
        length = 4;
    }
    return ec_buffer_append_n(buffer, bytes, length);
}

/* Decodes one code point at bytes[index]. Returns false on any malformed,
 * overlong, surrogate or truncated sequence. */
static bool decode_one(const unsigned char *bytes, size_t length, size_t index,
                       uint32_t *out, size_t *width)
{
    if (index >= length) {
        return false;
    }
    unsigned char first = bytes[index];

    if (first < 0x80) {
        *out = first;
        *width = 1;
        return true;
    }

    if (first >= 0xC2 && first <= 0xDF) {
        if (index + 1 >= length) {
            return false;
        }
        unsigned char second = bytes[index + 1];
        if ((second & 0xC0) != 0x80) {
            return false;
        }
        *out = ((uint32_t)(first & 0x1F) << 6) | (uint32_t)(second & 0x3F);
        *width = 2;
        return true;
    }

    if (first >= 0xE0 && first <= 0xEF) {
        if (index + 2 >= length) {
            return false;
        }
        unsigned char second = bytes[index + 1];
        unsigned char third = bytes[index + 2];
        if ((third & 0xC0) != 0x80) {
            return false;
        }
        if (first == 0xE0 && (second < 0xA0 || second > 0xBF)) {
            return false;
        } else if (first == 0xED && (second < 0x80 || second > 0x9F)) {
            return false;
        } else if (first != 0xE0 && first != 0xED && (second & 0xC0) != 0x80) {
            return false;
        }
        *out = ((uint32_t)(first & 0x0F) << 12) | ((uint32_t)(second & 0x3F) << 6)
             | (uint32_t)(third & 0x3F);
        *width = 3;
        return true;
    }

    if (first >= 0xF0 && first <= 0xF4) {
        if (index + 3 >= length) {
            return false;
        }
        unsigned char second = bytes[index + 1];
        unsigned char third = bytes[index + 2];
        unsigned char fourth = bytes[index + 3];
        if ((third & 0xC0) != 0x80 || (fourth & 0xC0) != 0x80) {
            return false;
        }
        if (first == 0xF0 && (second < 0x90 || second > 0xBF)) {
            return false;
        } else if (first == 0xF4 && (second < 0x80 || second > 0x8F)) {
            return false;
        } else if (first != 0xF0 && first != 0xF4 && (second & 0xC0) != 0x80) {
            return false;
        }
        *out = ((uint32_t)(first & 0x07) << 18) | ((uint32_t)(second & 0x3F) << 12)
             | ((uint32_t)(third & 0x3F) << 6) | (uint32_t)(fourth & 0x3F);
        *width = 4;
        return true;
    }

    return false;
}

bool ec_decode_utf8(const unsigned char *bytes, size_t length, const char *name,
                    ec_text *text, char *message, size_t message_len)
{
    text->data = NULL;
    text->length = 0;
    if (length > (size_t)-1 / sizeof(uint32_t)) {
        snprintf(message, message_len, "input is too large.");
        return false;
    }
    uint32_t *code_points = malloc((length == 0 ? 1 : length) * sizeof *code_points);
    if (code_points == NULL) {
        snprintf(message, message_len, "out of memory while reading the input.");
        return false;
    }

    size_t index = 0;
    size_t count = 0;
    while (index < length) {
        uint32_t code_point = 0;
        size_t width = 0;
        if (!decode_one(bytes, length, index, &code_point, &width)) {
            free(code_points);
            snprintf(message, message_len,
                     "'%s' is not valid UTF-8 (byte offset %zu).", name, index);
            return false;
        }
        code_points[count++] = code_point;
        index += width;
    }

    if (count > 0 && code_points[0] == 0xFEFF) {
        memmove(code_points, code_points + 1, (count - 1) * sizeof *code_points);
        count--;
    }
    text->data = code_points;
    text->length = count;
    return true;
}

void ec_text_free(ec_text *text)
{
    free(text->data);
    text->data = NULL;
    text->length = 0;
}

/* ====================================================================== */
/* 3. Scaled 64-bit fixed-point arithmetic                                 */
/* ====================================================================== */

static ec_wide round_half_away(ec_wide numerator, ec_wide denominator)
{
    bool negative = numerator < 0;
    ec_wide magnitude = negative ? -numerator : numerator;
    ec_wide quotient = magnitude / denominator;
    ec_wide remainder = magnitude % denominator;
    if (remainder * 2 >= denominator) {
        quotient += 1;
    }
    return negative ? -quotient : quotient;
}

static bool check_wide(ec_wide value, int64_t *out, const char **fault)
{
    if (value > (ec_wide)EC_MAX_UNITS || value < -(ec_wide)EC_MAX_UNITS) {
        *fault = "arithmetic overflow.";
        return false;
    }
    *out = (int64_t)value;
    return true;
}

bool ec_scaled_add(int64_t left, int64_t right, int64_t *out, const char **fault)
{
    return check_wide((ec_wide)left + (ec_wide)right, out, fault);
}

bool ec_scaled_subtract(int64_t left, int64_t right, int64_t *out, const char **fault)
{
    return check_wide((ec_wide)left - (ec_wide)right, out, fault);
}

bool ec_scaled_negate(int64_t value, int64_t *out, const char **fault)
{
    return check_wide(-(ec_wide)value, out, fault);
}

bool ec_scaled_multiply(int64_t left, int64_t right, int64_t *out, const char **fault)
{
    ec_wide product = (ec_wide)left * (ec_wide)right;
    return check_wide(round_half_away(product, (ec_wide)EC_SCALE), out, fault);
}

bool ec_scaled_divide(int64_t left, int64_t right, int64_t *out, const char **fault)
{
    if (right == 0) {
        *fault = "division by zero.";
        return false;
    }
    ec_wide numerator = (ec_wide)left * (ec_wide)EC_SCALE;
    ec_wide denominator = (ec_wide)right;
    if (denominator < 0) {
        numerator = -numerator;
        denominator = -denominator;
    }
    return check_wide(round_half_away(numerator, denominator), out, fault);
}

bool ec_scaled_modulo(int64_t left, int64_t right, int64_t *out, const char **fault)
{
    if (right == 0) {
        *fault = "division by zero.";
        return false;
    }
    /* C99 '/' truncates toward zero, which is the remainder rule we want:
     * the sign of the result follows the dividend. */
    int64_t quotient = left / right;
    *out = (int64_t)((ec_wide)left - (ec_wide)quotient * (ec_wide)right);
    return true;
}

static bool power_positive(int64_t base, uint64_t exponent, int64_t *out,
                           const char **fault)
{
    int64_t result = EC_SCALE; /* 1.0 */
    int64_t factor = base;
    uint64_t remaining = exponent;
    while (remaining > 0) {
        if ((remaining & 1U) != 0) {
            if (!ec_scaled_multiply(result, factor, &result, fault)) {
                return false;
            }
        }
        remaining >>= 1;
        if (remaining > 0) {
            if (!ec_scaled_multiply(factor, factor, &factor, fault)) {
                return false;
            }
        }
    }
    *out = result;
    return true;
}

bool ec_scaled_power(int64_t base, int64_t exponent_units, int64_t *out,
                     const char **fault)
{
    if (exponent_units % EC_SCALE != 0) {
        *fault = "exponent must be an integer.";
        return false;
    }
    int64_t exponent = exponent_units / EC_SCALE;
    if (exponent > EC_MAX_EXPONENT || exponent < -EC_MAX_EXPONENT) {
        *fault = "exponent is too large (limit 1000).";
        return false;
    }
    if (exponent < 0 && base == 0) {
        *fault = "zero cannot be raised to a negative exponent.";
        return false;
    }
    if (exponent >= 0) {
        return power_positive(base, (uint64_t)exponent, out, fault);
    }
    int64_t positive = 0;
    if (!power_positive(base, (uint64_t)(-exponent), &positive, fault)) {
        return false;
    }
    return ec_scaled_divide(EC_SCALE, positive, out, fault);
}

void ec_format_units(int64_t units, char *out, size_t out_len)
{
    const char *sign = units < 0 ? "-" : "";
    uint64_t magnitude = units < 0 ? (uint64_t)(-(units + 1)) + 1U : (uint64_t)units;
    uint64_t whole = magnitude / (uint64_t)EC_SCALE;
    uint64_t fraction = magnitude % (uint64_t)EC_SCALE;
    if (fraction == 0) {
        snprintf(out, out_len, "%s%llu", sign, (unsigned long long)whole);
        return;
    }
    char digits[8];
    snprintf(digits, sizeof digits, "%06llu", (unsigned long long)fraction);
    size_t end = 6;
    while (end > 0 && digits[end - 1] == '0') {
        end--;
    }
    digits[end] = '\0';
    snprintf(out, out_len, "%s%llu.%s", sign, (unsigned long long)whole, digits);
}

/* ====================================================================== */
/* 4. Tokenizer                                                            */
/* ====================================================================== */

typedef struct {
    const ec_text *source;
    size_t pos;
    int line;
    int column;
    ec_token_list *tokens;
    ec_error *error;
} tokenizer_state;

void ec_token_list_init(ec_token_list *tokens)
{
    tokens->data = NULL;
    tokens->length = 0;
    tokens->capacity = 0;
}

void ec_token_list_free(ec_token_list *tokens)
{
    free(tokens->data);
    tokens->data = NULL;
    tokens->length = 0;
    tokens->capacity = 0;
}

static bool push_token(ec_token_list *tokens, ec_token token)
{
    if (tokens->length == tokens->capacity) {
        size_t capacity = tokens->capacity == 0 ? 16 : tokens->capacity * 2;
        ec_token *grown = realloc(tokens->data, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        tokens->data = grown;
        tokens->capacity = capacity;
    }
    tokens->data[tokens->length++] = token;
    return true;
}

static bool is_ascii_digit(uint32_t code_point)
{
    return code_point >= '0' && code_point <= '9';
}

static bool is_ident_start(uint32_t code_point)
{
    return (code_point >= 'a' && code_point <= 'z')
        || (code_point >= 'A' && code_point <= 'Z')
        || code_point == '_';
}

static bool is_ident_part(uint32_t code_point)
{
    return is_ident_start(code_point) || is_ascii_digit(code_point);
}

static uint32_t peek_cp(const tokenizer_state *state, size_t offset)
{
    size_t index = state->pos + offset;
    return index < state->source->length ? state->source->data[index] : 0;
}

static bool has_cp(const tokenizer_state *state, size_t offset)
{
    return state->pos + offset < state->source->length;
}

static void advance_char(tokenizer_state *state)
{
    state->pos++;
    state->column++;
}

static void consume_newline(tokenizer_state *state)
{
    if (peek_cp(state, 0) == '\r' && has_cp(state, 1) && peek_cp(state, 1) == '\n') {
        state->pos += 2;
    } else {
        state->pos += 1;
    }
    state->line++;
    state->column = 1;
}

static bool tokenizer_fail(tokenizer_state *state, int line, int column,
                           const char *format, const char *detail)
{
    ec_error_set(state->error, line, column, format, detail);
    return false;
}

static bool scan_number(tokenizer_state *state)
{
    int start_line = state->line;
    int start_column = state->column;
    size_t start = state->pos;
    uint64_t whole = 0;

    while (has_cp(state, 0) && is_ascii_digit(peek_cp(state, 0))) {
        uint64_t digit = (uint64_t)(peek_cp(state, 0) - '0');
        if (whole > ((uint64_t)EC_MAX_MAGNITUDE - digit) / 10U) {
            ec_error_set(state->error, start_line, start_column, "number is too large.");
            return false;
        }
        whole = whole * 10U + digit;
        advance_char(state);
    }

    uint64_t fraction = 0;
    int fraction_digits = 0;
    if (has_cp(state, 0) && peek_cp(state, 0) == '.') {
        int dot_line = state->line;
        int dot_column = state->column;
        advance_char(state);
        if (!has_cp(state, 0) || !is_ascii_digit(peek_cp(state, 0))) {
            ec_error_set(state->error, dot_line, dot_column,
                         "expected a digit after the decimal point.");
            return false;
        }
        while (has_cp(state, 0) && is_ascii_digit(peek_cp(state, 0))) {
            if (fraction_digits == EC_FRACTION_DIGITS) {
                ec_error_set(state->error, state->line, state->column,
                             "too many fraction digits (limit 6).");
                return false;
            }
            fraction = fraction * 10U + (uint64_t)(peek_cp(state, 0) - '0');
            fraction_digits++;
            advance_char(state);
        }
    }
    while (fraction_digits < EC_FRACTION_DIGITS) {
        fraction *= 10U;
        fraction_digits++;
    }

    uint64_t units = whole * (uint64_t)EC_SCALE + fraction;
    if (units > (uint64_t)EC_MAX_UNITS) {
        ec_error_set(state->error, start_line, start_column, "number is too large.");
        return false;
    }

    ec_token token;
    token.kind = EC_TOKEN_NUMBER;
    token.line = start_line;
    token.column = start_column;
    token.units = (int64_t)units;
    token.text_start = start;
    token.text_length = state->pos - start;
    return push_token(state->tokens, token);
}

static bool scan_identifier(tokenizer_state *state)
{
    int start_line = state->line;
    int start_column = state->column;
    size_t start = state->pos;
    while (has_cp(state, 0) && is_ident_part(peek_cp(state, 0))) {
        advance_char(state);
    }
    ec_token token;
    token.kind = EC_TOKEN_IDENT;
    token.line = start_line;
    token.column = start_column;
    token.units = 0;
    token.text_start = start;
    token.text_length = state->pos - start;
    return push_token(state->tokens, token);
}

static bool single_kind(uint32_t code_point, ec_token_kind *kind)
{
    switch (code_point) {
    case '+': *kind = EC_TOKEN_PLUS; return true;
    case '-': *kind = EC_TOKEN_MINUS; return true;
    case '*': *kind = EC_TOKEN_STAR; return true;
    case '/': *kind = EC_TOKEN_SLASH; return true;
    case '%': *kind = EC_TOKEN_PERCENT; return true;
    case '^': *kind = EC_TOKEN_CARET; return true;
    case '(': *kind = EC_TOKEN_LPAREN; return true;
    case ')': *kind = EC_TOKEN_RPAREN; return true;
    case '=': *kind = EC_TOKEN_EQUALS; return true;
    case ';': *kind = EC_TOKEN_SEP; return true;
    default: return false;
    }
}

bool ec_tokenize(const ec_text *text, ec_token_list *tokens, ec_error *error)
{
    ec_token_list_init(tokens);
    tokenizer_state state;
    state.source = text;
    state.pos = 0;
    state.line = 1;
    state.column = 1;
    state.tokens = tokens;
    state.error = error;

    while (state.pos < text->length) {
        uint32_t code_point = text->data[state.pos];

        if (code_point == '#') {
            while (state.pos < text->length && text->data[state.pos] != '\r'
                   && text->data[state.pos] != '\n') {
                advance_char(&state);
            }
            continue;
        }

        if (code_point == ' ' || code_point == '\t') {
            advance_char(&state);
            continue;
        }

        if (code_point == '\r' || code_point == '\n') {
            ec_token token;
            token.kind = EC_TOKEN_SEP;
            token.line = state.line;
            token.column = state.column;
            token.units = 0;
            token.text_start = state.pos;
            token.text_length = 1;
            if (!push_token(tokens, token)) {
                return tokenizer_fail(&state, state.line, state.column,
                                      "%s", "out of memory.");
            }
            consume_newline(&state);
            continue;
        }

        if (is_ascii_digit(code_point)) {
            if (!scan_number(&state)) {
                return false;
            }
            continue;
        }

        if (is_ident_start(code_point)) {
            if (!scan_identifier(&state)) {
                return tokenizer_fail(&state, state.line, state.column,
                                      "%s", "out of memory.");
            }
            continue;
        }

        ec_token_kind kind;
        if (single_kind(code_point, &kind)) {
            ec_token token;
            token.kind = kind;
            token.line = state.line;
            token.column = state.column;
            token.units = 0;
            token.text_start = state.pos;
            token.text_length = 1;
            if (!push_token(tokens, token)) {
                return tokenizer_fail(&state, state.line, state.column,
                                      "%s", "out of memory.");
            }
            advance_char(&state);
            continue;
        }

        if (code_point < 0x20 || code_point == 0x7F) {
            ec_error_set(error, state.line, state.column,
                         "unexpected control character U+%04X.", (unsigned)code_point);
        } else {
            ec_buffer message;
            ec_buffer_init(&message);
            bool built = ec_buffer_append(&message, "unexpected character '")
                      && ec_append_codepoint(&message, code_point)
                      && ec_buffer_append(&message, "'.");
            if (built) {
                ec_error_set(error, state.line, state.column, "%s", message.data);
            } else {
                ec_error_set(error, state.line, state.column, "%s", "out of memory.");
            }
            ec_buffer_free(&message);
        }
        ec_token_list_free(tokens);
        return false;
    }

    ec_token eof;
    eof.kind = EC_TOKEN_EOF;
    eof.line = state.line;
    eof.column = state.column;
    eof.units = 0;
    eof.text_start = state.pos;
    eof.text_length = 0;
    if (!push_token(tokens, eof)) {
        ec_token_list_free(tokens);
        ec_error_set(error, state.line, state.column, "%s", "out of memory.");
        return false;
    }
    return true;
}

bool ec_token_text(const ec_text *text, const ec_token *token, ec_buffer *out)
{
    for (size_t i = 0; i < token->text_length; i++) {
        if (!ec_append_codepoint(out, text->data[token->text_start + i])) {
            return false;
        }
    }
    return true;
}

bool ec_describe_token(const ec_text *text, const ec_token *token, ec_buffer *out)
{
    switch (token->kind) {
    case EC_TOKEN_EOF:
        return ec_buffer_append(out, "end of input");
    case EC_TOKEN_SEP:
        return ec_buffer_append(out, "end of statement");
    case EC_TOKEN_NUMBER:
        return ec_buffer_append(out, "number '") && ec_token_text(text, token, out)
            && ec_buffer_append_char(out, '\'');
    case EC_TOKEN_IDENT:
        return ec_buffer_append(out, "identifier '") && ec_token_text(text, token, out)
            && ec_buffer_append_char(out, '\'');
    default:
        return ec_buffer_append_char(out, '\'') && ec_token_text(text, token, out)
            && ec_buffer_append_char(out, '\'');
    }
}

/* ====================================================================== */
/* 5. Parser                                                               */
/* ====================================================================== */

typedef struct {
    const ec_text *source;
    const ec_token *tokens;
    size_t count;
    size_t pos;
    ec_program *program;
    ec_error *error;
} parser_state;

void ec_program_init(ec_program *program)
{
    program->data = NULL;
    program->length = 0;
    program->capacity = 0;
}

static void node_free(ec_node *node)
{
    if (node == NULL) {
        return;
    }
    node_free(node->left);
    node_free(node->right);
    free(node->name);
    free(node);
}

void ec_program_free(ec_program *program)
{
    for (size_t i = 0; i < program->length; i++) {
        free(program->data[i].name);
        node_free(program->data[i].expression);
    }
    free(program->data);
    program->data = NULL;
    program->length = 0;
    program->capacity = 0;
}

static ec_node *node_new(ec_node_kind kind, int line, int column)
{
    ec_node *node = calloc(1, sizeof *node);
    if (node == NULL) {
        return NULL;
    }
    node->kind = kind;
    node->line = line;
    node->column = column;
    return node;
}

/* Copies an ASCII identifier token into a newly allocated C string. */
static char *copy_identifier(const ec_text *source, const ec_token *token)
{
    char *name = malloc(token->text_length + 1);
    if (name == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < token->text_length; i++) {
        name[i] = (char)source->data[token->text_start + i];
    }
    name[token->text_length] = '\0';
    return name;
}

static bool push_statement(ec_program *program, ec_statement statement)
{
    if (program->length == program->capacity) {
        size_t capacity = program->capacity == 0 ? 8 : program->capacity * 2;
        ec_statement *grown = realloc(program->data, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        program->data = grown;
        program->capacity = capacity;
    }
    program->data[program->length++] = statement;
    return true;
}

static const ec_token *current_token(const parser_state *state)
{
    return &state->tokens[state->pos];
}

static const ec_token *advance_token(parser_state *state)
{
    const ec_token *token = &state->tokens[state->pos];
    if (token->kind != EC_TOKEN_EOF) {
        state->pos++;
    }
    return token;
}

static bool check_kind(const parser_state *state, ec_token_kind kind)
{
    return current_token(state)->kind == kind;
}

static bool parser_unexpected(parser_state *state, const ec_token *token)
{
    ec_buffer described;
    ec_buffer_init(&described);
    bool ok = ec_describe_token(state->source, token, &described);
    if (ok) {
        ec_error_set(state->error, token->line, token->column,
                     "unexpected %s.", described.data);
    } else {
        ec_error_set(state->error, token->line, token->column, "%s", "out of memory.");
    }
    ec_buffer_free(&described);
    return false;
}

static bool parser_expected(parser_state *state, const ec_token *token, char expected)
{
    ec_buffer described;
    ec_buffer_init(&described);
    bool ok = ec_describe_token(state->source, token, &described);
    if (ok) {
        ec_error_set(state->error, token->line, token->column,
                     "expected '%c' but found %s.", expected, described.data);
    } else {
        ec_error_set(state->error, token->line, token->column, "%s", "out of memory.");
    }
    ec_buffer_free(&described);
    return false;
}

static ec_node *parse_expression(parser_state *state);
static ec_node *parse_unary(parser_state *state);

static ec_node *parse_primary(parser_state *state)
{
    const ec_token *token = current_token(state);
    if (token->kind == EC_TOKEN_NUMBER) {
        advance_token(state);
        ec_node *node = node_new(EC_NODE_NUMBER, token->line, token->column);
        if (node == NULL) {
            ec_error_set(state->error, token->line, token->column, "%s", "out of memory.");
            return NULL;
        }
        node->units = token->units;
        return node;
    }
    if (token->kind == EC_TOKEN_IDENT) {
        advance_token(state);
        char *name = copy_identifier(state->source, token);
        ec_node *node = name == NULL ? NULL
                                     : node_new(EC_NODE_VARIABLE, token->line, token->column);
        if (node == NULL) {
            free(name);
            ec_error_set(state->error, token->line, token->column, "%s", "out of memory.");
            return NULL;
        }
        node->name = name;
        return node;
    }
    if (token->kind == EC_TOKEN_LPAREN) {
        advance_token(state);
        ec_node *inner = parse_expression(state);
        if (inner == NULL) {
            return NULL;
        }
        if (!check_kind(state, EC_TOKEN_RPAREN)) {
            const ec_token *found = current_token(state);
            parser_expected(state, found, ')');
            node_free(inner);
            return NULL;
        }
        advance_token(state);
        return inner;
    }
    parser_unexpected(state, token);
    return NULL;
}

static ec_node *parse_power(parser_state *state)
{
    ec_node *base = parse_primary(state);
    if (base == NULL) {
        return NULL;
    }
    if (check_kind(state, EC_TOKEN_CARET)) {
        const ec_token *operator_token = advance_token(state);
        ec_node *exponent = parse_unary(state);
        if (exponent == NULL) {
            node_free(base);
            return NULL;
        }
        ec_node *node = node_new(EC_NODE_BINARY, operator_token->line, operator_token->column);
        if (node == NULL) {
            node_free(base);
            node_free(exponent);
            ec_error_set(state->error, operator_token->line, operator_token->column,
                         "%s", "out of memory.");
            return NULL;
        }
        node->op = '^';
        node->left = base;
        node->right = exponent;
        return node;
    }
    return base;
}

static ec_node *parse_unary(parser_state *state)
{
    if (check_kind(state, EC_TOKEN_PLUS) || check_kind(state, EC_TOKEN_MINUS)) {
        const ec_token *operator_token = advance_token(state);
        ec_node *operand = parse_unary(state);
        if (operand == NULL) {
            return NULL;
        }
        ec_node *node = node_new(EC_NODE_UNARY, operator_token->line, operator_token->column);
        if (node == NULL) {
            node_free(operand);
            ec_error_set(state->error, operator_token->line, operator_token->column,
                         "%s", "out of memory.");
            return NULL;
        }
        node->op = operator_token->kind == EC_TOKEN_PLUS ? '+' : '-';
        node->left = operand;
        return node;
    }
    return parse_power(state);
}

static ec_node *parse_multiplicative(parser_state *state)
{
    ec_node *left = parse_unary(state);
    if (left == NULL) {
        return NULL;
    }
    while (check_kind(state, EC_TOKEN_STAR) || check_kind(state, EC_TOKEN_SLASH)
           || check_kind(state, EC_TOKEN_PERCENT)) {
        const ec_token *operator_token = advance_token(state);
        ec_node *right = parse_unary(state);
        if (right == NULL) {
            node_free(left);
            return NULL;
        }
        ec_node *node = node_new(EC_NODE_BINARY, operator_token->line, operator_token->column);
        if (node == NULL) {
            node_free(left);
            node_free(right);
            ec_error_set(state->error, operator_token->line, operator_token->column,
                         "%s", "out of memory.");
            return NULL;
        }
        node->op = (char)state->source->data[operator_token->text_start];
        node->left = left;
        node->right = right;
        left = node;
    }
    return left;
}

static ec_node *parse_additive(parser_state *state)
{
    ec_node *left = parse_multiplicative(state);
    if (left == NULL) {
        return NULL;
    }
    while (check_kind(state, EC_TOKEN_PLUS) || check_kind(state, EC_TOKEN_MINUS)) {
        const ec_token *operator_token = advance_token(state);
        ec_node *right = parse_multiplicative(state);
        if (right == NULL) {
            node_free(left);
            return NULL;
        }
        ec_node *node = node_new(EC_NODE_BINARY, operator_token->line, operator_token->column);
        if (node == NULL) {
            node_free(left);
            node_free(right);
            ec_error_set(state->error, operator_token->line, operator_token->column,
                         "%s", "out of memory.");
            return NULL;
        }
        node->op = (char)state->source->data[operator_token->text_start];
        node->left = left;
        node->right = right;
        left = node;
    }
    return left;
}

static ec_node *parse_expression(parser_state *state)
{
    return parse_additive(state);
}

static bool parse_statement(parser_state *state)
{
    const ec_token *first = current_token(state);
    const ec_token *second = state->pos + 1 < state->count
                                 ? &state->tokens[state->pos + 1]
                                 : NULL;
    ec_statement statement;
    memset(&statement, 0, sizeof statement);

    if (first->kind == EC_TOKEN_IDENT && second != NULL
        && second->kind == EC_TOKEN_EQUALS) {
        advance_token(state);
        advance_token(state);
        char *name = copy_identifier(state->source, first);
        if (name == NULL) {
            ec_error_set(state->error, first->line, first->column, "%s", "out of memory.");
            return false;
        }
        ec_node *expression = parse_expression(state);
        if (expression == NULL) {
            free(name);
            return false;
        }
        statement.kind = EC_STMT_ASSIGNMENT;
        statement.name = name;
        statement.line = first->line;
        statement.column = first->column;
        statement.expression = expression;
    } else {
        ec_node *expression = parse_expression(state);
        if (expression == NULL) {
            return false;
        }
        statement.kind = EC_STMT_EXPRESSION;
        statement.line = first->line;
        statement.column = first->column;
        statement.expression = expression;
    }

    if (!push_statement(state->program, statement)) {
        free(statement.name);
        node_free(statement.expression);
        ec_error_set(state->error, statement.line, statement.column, "%s", "out of memory.");
        return false;
    }
    return true;
}

bool ec_parse_program(const ec_text *text, const ec_token_list *tokens,
                      ec_program *program, ec_error *error)
{
    ec_program_init(program);
    parser_state state;
    state.source = text;
    state.tokens = tokens->data;
    state.count = tokens->length;
    state.pos = 0;
    state.program = program;
    state.error = error;

    for (;;) {
        while (check_kind(&state, EC_TOKEN_SEP)) {
            advance_token(&state);
        }
        if (check_kind(&state, EC_TOKEN_EOF)) {
            break;
        }
        if (!parse_statement(&state)) {
            ec_program_free(program);
            return false;
        }
        if (!check_kind(&state, EC_TOKEN_SEP) && !check_kind(&state, EC_TOKEN_EOF)) {
            parser_unexpected(&state, current_token(&state));
            ec_program_free(program);
            return false;
        }
    }
    return true;
}

/* ====================================================================== */
/* 6. Evaluator                                                            */
/* ====================================================================== */

void ec_environment_init(ec_environment *environment)
{
    environment->data = NULL;
    environment->length = 0;
    environment->capacity = 0;
}

void ec_environment_free(ec_environment *environment)
{
    for (size_t i = 0; i < environment->length; i++) {
        free(environment->data[i].name);
    }
    free(environment->data);
    environment->data = NULL;
    environment->length = 0;
    environment->capacity = 0;
}

static int64_t *environment_find(ec_environment *environment, const char *name)
{
    for (size_t i = 0; i < environment->length; i++) {
        if (strcmp(environment->data[i].name, name) == 0) {
            return &environment->data[i].value;
        }
    }
    return NULL;
}

static bool environment_assign(ec_environment *environment, const char *name,
                               int64_t value)
{
    int64_t *existing = environment_find(environment, name);
    if (existing != NULL) {
        *existing = value;
        return true;
    }
    if (environment->length == environment->capacity) {
        size_t capacity = environment->capacity == 0 ? 8 : environment->capacity * 2;
        ec_variable *grown = realloc(environment->data, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        environment->data = grown;
        environment->capacity = capacity;
    }
    char *copy = malloc(strlen(name) + 1);
    if (copy == NULL) {
        return false;
    }
    strcpy(copy, name);
    environment->data[environment->length].name = copy;
    environment->data[environment->length].value = value;
    environment->length++;
    return true;
}

static bool eval_node(const ec_node *node, ec_environment *environment,
                      int64_t *out, ec_error *error)
{
    const char *fault = NULL;
    switch (node->kind) {
    case EC_NODE_NUMBER:
        *out = node->units;
        return true;

    case EC_NODE_VARIABLE: {
        int64_t *found = environment_find(environment, node->name);
        if (found == NULL) {
            ec_error_set(error, node->line, node->column,
                         "undefined variable '%s'.", node->name);
            return false;
        }
        *out = *found;
        return true;
    }

    case EC_NODE_UNARY: {
        int64_t value = 0;
        if (!eval_node(node->left, environment, &value, error)) {
            return false;
        }
        if (node->op == '+') {
            *out = value;
            return true;
        }
        if (!ec_scaled_negate(value, out, &fault)) {
            ec_error_set(error, node->line, node->column, "%s", fault);
            return false;
        }
        return true;
    }

    case EC_NODE_BINARY: {
        int64_t left = 0;
        int64_t right = 0;
        if (!eval_node(node->left, environment, &left, error)) {
            return false;
        }
        if (!eval_node(node->right, environment, &right, error)) {
            return false;
        }
        bool ok;
        switch (node->op) {
        case '+':
            ok = ec_scaled_add(left, right, out, &fault);
            break;
        case '-':
            ok = ec_scaled_subtract(left, right, out, &fault);
            break;
        case '*':
            ok = ec_scaled_multiply(left, right, out, &fault);
            break;
        case '/':
            ok = ec_scaled_divide(left, right, out, &fault);
            break;
        case '%':
            ok = ec_scaled_modulo(left, right, out, &fault);
            break;
        default:
            ok = ec_scaled_power(left, right, out, &fault);
            break;
        }
        if (!ok) {
            ec_error_set(error, node->line, node->column, "%s", fault);
            return false;
        }
        return true;
    }
    }
    ec_error_set(error, node->line, node->column, "%s", "internal error: unknown node.");
    return false;
}

bool ec_evaluate_program(const ec_program *program, int64_t **results,
                         size_t *result_count, ec_environment *environment,
                         ec_error *error)
{
    *results = NULL;
    *result_count = 0;
    size_t capacity = 0;
    size_t count = 0;

    for (size_t i = 0; i < program->length; i++) {
        const ec_statement *statement = &program->data[i];
        int64_t value = 0;
        if (!eval_node(statement->expression, environment, &value, error)) {
            free(*results);
            *results = NULL;
            *result_count = 0;
            return false;
        }
        if (statement->kind == EC_STMT_ASSIGNMENT) {
            if (!environment_assign(environment, statement->name, value)) {
                free(*results);
                *results = NULL;
                *result_count = 0;
                ec_error_set(error, statement->line, statement->column, "%s",
                             "out of memory.");
                return false;
            }
        } else {
            if (count == capacity) {
                size_t grown_capacity = capacity == 0 ? 8 : capacity * 2;
                int64_t *grown = realloc(*results, grown_capacity * sizeof *grown);
                if (grown == NULL) {
                    free(*results);
                    *results = NULL;
                    *result_count = 0;
                    ec_error_set(error, statement->line, statement->column, "%s",
                                 "out of memory.");
                    return false;
                }
                *results = grown;
                capacity = grown_capacity;
            }
            (*results)[count++] = value;
        }
    }
    *result_count = count;
    return true;
}

/* ====================================================================== */
/* 7. Rendering                                                            */
/* ====================================================================== */

bool ec_json_quote(ec_buffer *out, const char *text)
{
    if (!ec_buffer_append_char(out, '"')) {
        return false;
    }
    for (const unsigned char *cursor = (const unsigned char *)text; *cursor != '\0';
         cursor++) {
        unsigned char c = *cursor;
        switch (c) {
        case '"':
            if (!ec_buffer_append(out, "\\\"")) return false;
            break;
        case '\\':
            if (!ec_buffer_append(out, "\\\\")) return false;
            break;
        case '\n':
            if (!ec_buffer_append(out, "\\n")) return false;
            break;
        case '\r':
            if (!ec_buffer_append(out, "\\r")) return false;
            break;
        case '\t':
            if (!ec_buffer_append(out, "\\t")) return false;
            break;
        case '\b':
            if (!ec_buffer_append(out, "\\b")) return false;
            break;
        case '\f':
            if (!ec_buffer_append(out, "\\f")) return false;
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (unsigned)c);
                if (!ec_buffer_append(out, escaped)) return false;
            } else {
                if (!ec_buffer_append_char(out, (char)c)) return false;
            }
            break;
        }
    }
    return ec_buffer_append_char(out, '"');
}

bool ec_render_text(ec_buffer *out, const int64_t *results, size_t result_count)
{
    for (size_t i = 0; i < result_count; i++) {
        char formatted[64];
        ec_format_units(results[i], formatted, sizeof formatted);
        if (!ec_buffer_append(out, formatted) || !ec_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return true;
}

static int compare_names(const void *left, const void *right)
{
    const char *const *a = left;
    const char *const *b = right;
    return strcmp(*a, *b);
}

bool ec_render_json(ec_buffer *out, const int64_t *results, size_t result_count,
                    const ec_environment *environment)
{
    if (!ec_buffer_append(out, "{\n")) {
        return false;
    }

    if (result_count == 0) {
        if (!ec_buffer_append(out, "  \"results\": [],\n")) {
            return false;
        }
    } else {
        if (!ec_buffer_append(out, "  \"results\": [\n")) {
            return false;
        }
        for (size_t i = 0; i < result_count; i++) {
            char formatted[64];
            ec_format_units(results[i], formatted, sizeof formatted);
            if (!ec_buffer_append(out, "    ") || !ec_json_quote(out, formatted)
                || !ec_buffer_append(out, i + 1 < result_count ? ",\n" : "\n")) {
                return false;
            }
        }
        if (!ec_buffer_append(out, "  ],\n")) {
            return false;
        }
    }

    if (environment->length == 0) {
        if (!ec_buffer_append(out, "  \"variables\": {}\n")) {
            return false;
        }
    } else {
        const char **names = malloc(environment->length * sizeof *names);
        if (names == NULL) {
            return false;
        }
        for (size_t i = 0; i < environment->length; i++) {
            names[i] = environment->data[i].name;
        }
        qsort(names, environment->length, sizeof *names, compare_names);

        if (!ec_buffer_append(out, "  \"variables\": {\n")) {
            free(names);
            return false;
        }
        for (size_t i = 0; i < environment->length; i++) {
            int64_t value = 0;
            for (size_t j = 0; j < environment->length; j++) {
                if (strcmp(environment->data[j].name, names[i]) == 0) {
                    value = environment->data[j].value;
                    break;
                }
            }
            char formatted[64];
            ec_format_units(value, formatted, sizeof formatted);
            if (!ec_buffer_append(out, "    ") || !ec_json_quote(out, names[i])
                || !ec_buffer_append(out, ": ") || !ec_json_quote(out, formatted)
                || !ec_buffer_append(out, i + 1 < environment->length ? ",\n" : "\n")) {
                free(names);
                return false;
            }
        }
        free(names);
        if (!ec_buffer_append(out, "  }\n")) {
            return false;
        }
    }

    return ec_buffer_append(out, "}\n");
}

/* ====================================================================== */
/* 8. Whole program                                                        */
/* ====================================================================== */

bool ec_run(const ec_text *program, bool as_json, ec_buffer *out, ec_error *error)
{
    ec_token_list tokens;
    ec_program parsed;
    ec_environment environment;
    ec_program_init(&parsed);
    ec_environment_init(&environment);
    int64_t *results = NULL;
    size_t result_count = 0;
    bool ok = false;

    if (!ec_tokenize(program, &tokens, error)) {
        return false;
    }
    if (!ec_parse_program(program, &tokens, &parsed, error)) {
        ec_token_list_free(&tokens);
        return false;
    }
    if (!ec_evaluate_program(&parsed, &results, &result_count, &environment, error)) {
        ec_program_free(&parsed);
        ec_environment_free(&environment);
        ec_token_list_free(&tokens);
        return false;
    }

    if (as_json) {
        ok = ec_render_json(out, results, result_count, &environment);
    } else {
        ok = ec_render_text(out, results, result_count);
    }
    if (!ok) {
        ec_error_set(error, 1, 1, "%s", "out of memory.");
    }

    free(results);
    ec_environment_free(&environment);
    ec_program_free(&parsed);
    ec_token_list_free(&tokens);
    return ok;
}
