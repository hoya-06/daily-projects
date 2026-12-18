/*
 * Day 6 — tests for strict UTF-8 decoding, scaled arithmetic, the tokenizer,
 * the parser, the evaluator, the renderers and the whole pipeline.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "exprcalc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks_run;
static int checks_failed;

static void check(const char *name, bool ok)
{
    checks_run++;
    if (!ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static void check_string(const char *name, const char *expected, const char *actual)
{
    checks_run++;
    if (strcmp(expected, actual) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%s>\n  but was  <%s>\n", name, expected,
                actual);
    }
}

static void check_long(const char *name, long long expected, long long actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%lld>\n  but was  <%lld>\n", name,
                expected, actual);
    }
}

static void check_size(const char *name, size_t expected, size_t actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%zu>\n  but was  <%zu>\n", name, expected,
                actual);
    }
}

/* -- helpers -------------------------------------------------------------- */

static bool decode_text(const char *source, ec_text *text)
{
    char message[512];
    return ec_decode_utf8((const unsigned char *)source, strlen(source), "<test>", text,
                          message, sizeof message);
}

static bool run_source(const char *source, bool as_json, ec_buffer *out, ec_error *error)
{
    ec_text text;
    if (!decode_text(source, &text)) {
        ec_error_set(error, 0, 0, "%s", "decode failed");
        return false;
    }
    bool ok = ec_run(&text, as_json, out, error);
    ec_text_free(&text);
    return ok;
}

/* Runs source and compares the plain-text output, or the JSON output. */
static void expect_output(const char *name, const char *source, bool as_json,
                          const char *expected)
{
    ec_buffer out;
    ec_buffer_init(&out);
    ec_error error;
    memset(&error, 0, sizeof error);
    if (!run_source(source, as_json, &out, &error)) {
        checks_run++;
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  unexpected error at %d:%d: %s\n", name, error.line,
                error.column, error.message);
    } else {
        check_string(name, expected, out.data == NULL ? "" : out.data);
    }
    ec_buffer_free(&out);
}

static void expect_error(const char *name, const char *source, int line, int column,
                         const char *message)
{
    ec_buffer out;
    ec_buffer_init(&out);
    ec_error error;
    memset(&error, 0, sizeof error);
    bool ok = run_source(source, false, &out, &error);
    checks_run++;
    if (ok || error.line != line || error.column != column
        || strcmp(error.message, message) != 0) {
        checks_failed++;
        fprintf(stderr,
                "FAIL: %s\n  expected error at %d:%d <%s>\n  but was ok=%d at %d:%d <%s>\n",
                name, line, column, message, ok ? 1 : 0, error.line, error.column,
                error.message);
    }
    ec_buffer_free(&out);
}

/* -- scaled arithmetic ---------------------------------------------------- */

static void format_checks(void)
{
    char buffer[64];
    ec_format_units(0, buffer, sizeof buffer);
    check_string("zero formats as 0", "0", buffer);
    ec_format_units(3 * EC_SCALE, buffer, sizeof buffer);
    check_string("integer units format plainly", "3", buffer);
    ec_format_units(-3 * EC_SCALE, buffer, sizeof buffer);
    check_string("negative integer", "-3", buffer);
    ec_format_units(3500000, buffer, sizeof buffer);
    check_string("one fraction digit", "3.5", buffer);
    ec_format_units(-250000, buffer, sizeof buffer);
    check_string("negative decimal", "-0.25", buffer);
    ec_format_units(1, buffer, sizeof buffer);
    check_string("smallest unit", "0.000001", buffer);
    ec_format_units(-1, buffer, sizeof buffer);
    check_string("negative smallest unit", "-0.000001", buffer);
    ec_format_units(EC_MAX_UNITS, buffer, sizeof buffer);
    check_string("maximum value", "1000000000000", buffer);
    ec_format_units(-EC_MAX_UNITS, buffer, sizeof buffer);
    check_string("negative maximum", "-1000000000000", buffer);
}

static void arithmetic_checks(void)
{
    const char *fault = NULL;
    int64_t out = 0;

    check("add", ec_scaled_add(1500000, 2250000, &out, &fault) && out == 3750000);
    check("subtract", ec_scaled_subtract(2 * EC_SCALE, 3500000, &out, &fault)
                      && out == -1500000);
    check("0.1 + 0.2 is exactly 0.3",
          ec_scaled_add(100000, 200000, &out, &fault) && out == 300000);
    check("multiply integers",
          ec_scaled_multiply(2 * EC_SCALE, 3 * EC_SCALE, &out, &fault)
              && out == 6 * EC_SCALE);
    check("multiply decimals",
          ec_scaled_multiply(100000, 200000, &out, &fault) && out == 20000);
    check("multiply rounding tie up",
          ec_scaled_multiply(1, 500000, &out, &fault) && out == 1);
    check("multiply rounding tie down",
          ec_scaled_multiply(-1, 500000, &out, &fault) && out == -1);
    check("multiply tiny values to zero",
          ec_scaled_multiply(3, 2, &out, &fault) && out == 0);
    check("divide into half",
          ec_scaled_divide(EC_SCALE, 2 * EC_SCALE, &out, &fault) && out == 500000);
    check("divide two thirds",
          ec_scaled_divide(2 * EC_SCALE, 3 * EC_SCALE, &out, &fault) && out == 666667);
    check("divide negative two thirds",
          ec_scaled_divide(-2 * EC_SCALE, 3 * EC_SCALE, &out, &fault) && out == -666667);
    check("divide with negative divisor",
          ec_scaled_divide(EC_SCALE, -3 * EC_SCALE, &out, &fault) && out == -333333);
    check("divide two negatives",
          ec_scaled_divide(-EC_SCALE, -4 * EC_SCALE, &out, &fault) && out == 250000);
    check("divide by zero is a fault",
          !ec_scaled_divide(1, 0, &out, &fault) && strcmp(fault, "division by zero.") == 0);
    check("modulo by zero is a fault",
          !ec_scaled_modulo(1, 0, &out, &fault) && strcmp(fault, "division by zero.") == 0);
    check("modulo positive",
          ec_scaled_modulo(7500000, 2 * EC_SCALE, &out, &fault) && out == 1500000);
    check("modulo negative dividend",
          ec_scaled_modulo(-7500000, 2 * EC_SCALE, &out, &fault) && out == -1500000);
    check("modulo negative divisor",
          ec_scaled_modulo(7500000, -2 * EC_SCALE, &out, &fault) && out == 1500000);
    check("modulo both negative",
          ec_scaled_modulo(-7500000, -2 * EC_SCALE, &out, &fault) && out == -1500000);
    check("negate", ec_scaled_negate(5 * EC_SCALE, &out, &fault) && out == -5 * EC_SCALE);
}

static void overflow_and_power_checks(void)
{
    const char *fault = NULL;
    int64_t out = 0;
    char buffer[64];

    check("add overflow",
          !ec_scaled_add(EC_MAX_UNITS, 1, &out, &fault)
              && strcmp(fault, "arithmetic overflow.") == 0);
    check("subtract overflow",
          !ec_scaled_subtract(-EC_MAX_UNITS, 1, &out, &fault)
              && strcmp(fault, "arithmetic overflow.") == 0);
    check("multiply overflow",
          !ec_scaled_multiply(EC_MAX_UNITS, 2 * EC_SCALE, &out, &fault)
              && strcmp(fault, "arithmetic overflow.") == 0);
    check("divide overflow",
          !ec_scaled_divide(EC_MAX_UNITS, EC_SCALE / 1000, &out, &fault)
              && strcmp(fault, "arithmetic overflow.") == 0);
    check("exact limit is allowed",
          ec_scaled_add(EC_MAX_UNITS - 1, 1, &out, &fault) && out == EC_MAX_UNITS);

    check("small power",
          ec_scaled_power(2 * EC_SCALE, 10 * EC_SCALE, &out, &fault)
              && out == 1024 * EC_SCALE);
    check("power zero", ec_scaled_power(2 * EC_SCALE, 0, &out, &fault) && out == EC_SCALE);
    check("zero to zero is one", ec_scaled_power(0, 0, &out, &fault) && out == EC_SCALE);
    check("zero to positive is zero",
          ec_scaled_power(0, 5 * EC_SCALE, &out, &fault) && out == 0);
    check("negative power",
          ec_scaled_power(2 * EC_SCALE, -EC_SCALE, &out, &fault) && out == 500000);
    ec_scaled_power(4 * EC_SCALE, -EC_SCALE, &out, &fault);
    ec_format_units(out, buffer, sizeof buffer);
    check_string("negative power of four", "0.25", buffer);
    ec_scaled_power(2 * EC_SCALE, -10 * EC_SCALE, &out, &fault);
    ec_format_units(out, buffer, sizeof buffer);
    check_string("small negative power", "0.000977", buffer);

    check("fractional exponent rejected",
          !ec_scaled_power(4 * EC_SCALE, 500000, &out, &fault)
              && strcmp(fault, "exponent must be an integer.") == 0);
    check("huge exponent rejected",
          !ec_scaled_power(2 * EC_SCALE, 1001 * EC_SCALE, &out, &fault)
              && strcmp(fault, "exponent is too large (limit 1000).") == 0);
    check("negative huge exponent rejected",
          !ec_scaled_power(2 * EC_SCALE, -1001 * EC_SCALE, &out, &fault)
              && strcmp(fault, "exponent is too large (limit 1000).") == 0);
    check("zero negative exponent rejected",
          !ec_scaled_power(0, -EC_SCALE, &out, &fault)
              && strcmp(fault, "zero cannot be raised to a negative exponent.") == 0);
    check("overflow during power",
          !ec_scaled_power(2 * EC_SCALE, 100 * EC_SCALE, &out, &fault)
              && strcmp(fault, "arithmetic overflow.") == 0);
}

/* -- decoding ------------------------------------------------------------- */

static void decode_checks(void)
{
    ec_text text;
    char message[512];

    check("plain ascii decodes",
          ec_decode_utf8((const unsigned char *)"1 + 2", 5, "<x>", &text, message,
                         sizeof message)
              && text.length == 5);
    ec_text_free(&text);

    check("korean and emoji decode to code points",
          ec_decode_utf8((const unsigned char *)"가😀", strlen("가😀"), "<x>", &text,
                         message, sizeof message)
              && text.length == 2 && text.data[0] == 0xAC00 && text.data[1] == 0x1F600);
    ec_text_free(&text);

    check("one leading bom is dropped",
          ec_decode_utf8((const unsigned char *)"\xEF\xBB\xBF" "1", 4, "<x>", &text,
                         message, sizeof message)
              && text.length == 1 && text.data[0] == '1');
    ec_text_free(&text);

    check("a second bom is kept",
          ec_decode_utf8((const unsigned char *)"\xEF\xBB\xBF\xEF\xBB\xBF" "1", 7, "<x>",
                         &text, message, sizeof message)
              && text.length == 2 && text.data[0] == 0xFEFF && text.data[1] == '1');
    ec_text_free(&text);

    const unsigned char invalid_continuation[] = {'1', ' ', '+', ' ', 0x80};
    check("invalid byte offset",
          !ec_decode_utf8(invalid_continuation, sizeof invalid_continuation, "<x>", &text,
                          message, sizeof message)
              && strcmp(message, "'<x>' is not valid UTF-8 (byte offset 4).") == 0);

    const unsigned char truncated[] = {0xE2, 0x82};
    check("truncated sequence offset",
          !ec_decode_utf8(truncated, sizeof truncated, "<x>", &text, message,
                          sizeof message)
              && strcmp(message, "'<x>' is not valid UTF-8 (byte offset 0).") == 0);

    const unsigned char overlong[] = {0xC0, 0xAF};
    check("overlong sequence rejected",
          !ec_decode_utf8(overlong, sizeof overlong, "<x>", &text, message,
                          sizeof message)
              && strcmp(message, "'<x>' is not valid UTF-8 (byte offset 0).") == 0);

    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    check("surrogate rejected",
          !ec_decode_utf8(surrogate, sizeof surrogate, "<x>", &text, message,
                          sizeof message)
              && strcmp(message, "'<x>' is not valid UTF-8 (byte offset 0).") == 0);

    const unsigned char too_high[] = {0xF4, 0x90, 0x80, 0x80};
    check("above U+10FFFF rejected",
          !ec_decode_utf8(too_high, sizeof too_high, "<x>", &text, message,
                          sizeof message)
              && strcmp(message, "'<x>' is not valid UTF-8 (byte offset 0).") == 0);
}

/* -- tokenizer ------------------------------------------------------------ */

static void tokenizer_checks(void)
{
    ec_text text;
    ec_token_list tokens;
    ec_error error;
    memset(&error, 0, sizeof error);

    decode_text("", &text);
    check("empty input tokenizes", ec_tokenize(&text, &tokens, &error));
    check_size("empty input is only EOF", 1, tokens.length);
    check("empty input kind", tokens.data[0].kind == EC_TOKEN_EOF && tokens.data[0].line == 1
                                  && tokens.data[0].column == 1);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("12 0 3.5 0.125 007", &text);
    check("numbers tokenize", ec_tokenize(&text, &tokens, &error));
    check_long("integer units", 12000000, tokens.data[0].units);
    check_long("zero units", 0, tokens.data[1].units);
    check_long("decimal units", 3500000, tokens.data[2].units);
    check_long("fraction units", 125000, tokens.data[3].units);
    check_long("leading zeros", 7000000, tokens.data[4].units);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("1000000000000", &text);
    check("maximum literal tokenizes", ec_tokenize(&text, &tokens, &error));
    check_long("maximum literal units", EC_MAX_UNITS, tokens.data[0].units);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("1\n2\r\n3\r4", &text);
    check("newline styles tokenize", ec_tokenize(&text, &tokens, &error));
    check_size("newlines produce separators", 8, tokens.length);
    check("first separator position",
          tokens.data[1].kind == EC_TOKEN_SEP && tokens.data[1].line == 1
              && tokens.data[1].column == 2);
    check("second separator position",
          tokens.data[3].kind == EC_TOKEN_SEP && tokens.data[3].line == 2
              && tokens.data[3].column == 2);
    check("third separator position",
          tokens.data[5].kind == EC_TOKEN_SEP && tokens.data[5].line == 3
              && tokens.data[5].column == 2);
    check("eof position after bare cr",
          tokens.data[7].kind == EC_TOKEN_EOF && tokens.data[7].line == 4
              && tokens.data[7].column == 2);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("1 + 2 # a note\n3", &text);
    check("comment tokenizes", ec_tokenize(&text, &tokens, &error));
    check_size("comment ends at newline", 6, tokens.length);
    check("comment leaves separator", tokens.data[3].kind == EC_TOKEN_SEP);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("1 + 가", &text);
    check("bad character fails",
          !ec_tokenize(&text, &tokens, &error)
              && strcmp(error.message, "unexpected character '가'.") == 0
              && error.line == 1 && error.column == 5);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("1 \x01 2", &text);
    check("control character fails",
          !ec_tokenize(&text, &tokens, &error)
              && strcmp(error.message, "unexpected control character U+0001.") == 0
              && error.column == 3);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("0.1234567", &text);
    check("too many fraction digits fails",
          !ec_tokenize(&text, &tokens, &error)
              && strcmp(error.message, "too many fraction digits (limit 6).") == 0
              && error.column == 9);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("1.", &text);
    check("missing fraction digit fails",
          !ec_tokenize(&text, &tokens, &error)
              && strcmp(error.message, "expected a digit after the decimal point.") == 0
              && error.column == 2);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("1000000000001", &text);
    check("number too large fails",
          !ec_tokenize(&text, &tokens, &error)
              && strcmp(error.message, "number is too large.") == 0);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text(".5", &text);
    check("bare dot fails",
          !ec_tokenize(&text, &tokens, &error)
              && strcmp(error.message, "unexpected character '.'.") == 0);
    ec_token_list_free(&tokens);
    ec_text_free(&text);
}

/* -- evaluation and errors ------------------------------------------------ */

static void evaluation_checks(void)
{
    expect_output("addition", "1 + 2", false, "3\n");
    expect_output("subtraction", "7 - 10", false, "-3\n");
    expect_output("multiplication", "6 * 7", false, "42\n");
    expect_output("division", "1 / 8", false, "0.125\n");
    expect_output("modulo", "10 % 4", false, "2\n");
    expect_output("precedence", "1 + 2 * 3", false, "7\n");
    expect_output("parentheses", "(1 + 2) * 3", false, "9\n");
    expect_output("left associative subtraction", "10 - 4 - 3", false, "3\n");
    expect_output("left associative division", "20 / 5 / 2", false, "2\n");
    expect_output("double negation", "--3", false, "3\n");
    expect_output("mixed unary", "-+-4", false, "4\n");
    expect_output("unary after multiply", "2 * -3", false, "-6\n");
    expect_output("unary looser than power", "-2 ^ 2", false, "-4\n");
    expect_output("negative base in parentheses", "(-2) ^ 2", false, "4\n");
    expect_output("right associative power", "2 ^ 3 ^ 2", false, "512\n");
    expect_output("decimal addition", "1.5 + 2.25", false, "3.75\n");
    expect_output("exact decimal sum", "0.1 + 0.2", false, "0.3\n");
    expect_output("exact decimal product", "1.1 * 1.1", false, "1.21\n");
    expect_output("smallest difference", "1 - 0.999999", false, "0.000001\n");
    expect_output("division rounding up", "2 / 3", false, "0.666667\n");
    expect_output("negative division rounding", "-2 / 3", false, "-0.666667\n");
    expect_output("modulo sign", "7.5 % 2", false, "1.5\n");
    expect_output("negative modulo sign", "-7.5 % 2", false, "-1.5\n");
    expect_output("powers", "2 ^ 10", false, "1024\n");
    expect_output("negative power", "2 ^ -1", false, "0.5\n");
    expect_output("zero to zero", "0 ^ 0", false, "1\n");
    expect_output("negative base power", "(-3) ^ 3", false, "-27\n");
    expect_output("decimal base power", "2.5 ^ 2", false, "6.25\n");
    expect_output("negative zero prints zero", "-0", false, "0\n");
    expect_output("unary plus", "+7", false, "7\n");
    expect_output("maximum literal", "1000000000000", false, "1000000000000\n");
    expect_output("multiple results", "1; 2 + 3\n4 * 5", false, "1\n5\n20\n");
    expect_output("empty program", "", false, "");
    expect_output("blank statements", " ; ; \n", false, "");
    expect_output("assignment is silent", "x = 5", false, "");
    expect_output("variables carry", "x = 2; y = x ^ 3; y + x; x = 10; x * y", false,
                  "10\n80\n");
    expect_output("assignment replaces", "x = 1; x = 2; x", false, "2\n");
    expect_output("comments are ignored", "x = 3 # note\nx * 2 # double", false, "6\n");
    expect_output("crlf and bare cr", "1\r\n2\r3", false, "1\n2\n3\n");

    expect_output("json report", "x = 1.5; x * 2", true,
                  "{\n"
                  "  \"results\": [\n"
                  "    \"3\"\n"
                  "  ],\n"
                  "  \"variables\": {\n"
                  "    \"x\": \"1.5\"\n"
                  "  }\n"
                  "}\n");
    expect_output("json report sorts variables", "x = 1; a = 2; x + a", true,
                  "{\n"
                  "  \"results\": [\n"
                  "    \"3\"\n"
                  "  ],\n"
                  "  \"variables\": {\n"
                  "    \"a\": \"2\",\n"
                  "    \"x\": \"1\"\n"
                  "  }\n"
                  "}\n");
    expect_output("json empty report", "", true,
                  "{\n  \"results\": [],\n  \"variables\": {}\n}\n");
}

static void evaluation_error_checks(void)
{
    expect_error("undefined variable", "1 + foo", 1, 5, "undefined variable 'foo'.");
    expect_error("undefined variable in assignment", "a = b", 1, 5,
                 "undefined variable 'b'.");
    expect_error("use before assignment", "x + 1; x = 2", 1, 1,
                 "undefined variable 'x'.");
    expect_error("division by zero", "1 / 0", 1, 3, "division by zero.");
    expect_error("division by computed zero", "1 / (2 - 2)", 1, 3, "division by zero.");
    expect_error("modulo by computed zero", "5 % (3 - 3)", 1, 3, "division by zero.");
    expect_error("division by decimal zero", "1 / 0.000000", 1, 3, "division by zero.");
    expect_error("zero to negative power", "0 ^ -1", 1, 3,
                 "zero cannot be raised to a negative exponent.");
    expect_error("computed zero to negative power", "(5 - 5) ^ -2", 1, 9,
                 "zero cannot be raised to a negative exponent.");
    expect_error("fractional exponent", "4 ^ 0.5", 1, 3, "exponent must be an integer.");
    expect_error("exponent too large", "2 ^ 1001", 1, 3,
                 "exponent is too large (limit 1000).");
    expect_error("negative exponent too large", "2 ^ -1001", 1, 3,
                 "exponent is too large (limit 1000).");
    expect_error("add overflow", "1000000000000 + 1", 1, 15, "arithmetic overflow.");
    expect_error("multiply overflow", "1000000000000 * 2", 1, 15,
                 "arithmetic overflow.");
    expect_error("divide overflow", "1000000000000 / 0.001", 1, 15,
                 "arithmetic overflow.");
    expect_error("power overflow", "2 ^ 100", 1, 3, "arithmetic overflow.");
    expect_error("negative power overflow", "2 ^ -100", 1, 3, "arithmetic overflow.");
    expect_error("left error reported first", "1 / 0 + missing", 1, 3,
                 "division by zero.");
    expect_error("left undefined reported first", "missing + 1 / 0", 1, 1,
                 "undefined variable 'missing'.");
    expect_error("parse error wins over runtime error", "1 / 0\n(2 +", 2, 5,
                 "unexpected end of input.");
}

static void syntax_error_checks(void)
{
    expect_error("missing operand at end", "1 +", 1, 4, "unexpected end of input.");
    expect_error("operator where operand expected", "1 + * 2", 1, 5,
                 "unexpected '*'.");
    expect_error("leading binary operator", "* 2", 1, 1, "unexpected '*'.");
    expect_error("empty parentheses", "()", 1, 2, "unexpected ')'.");
    expect_error("missing closing parenthesis at end", "(1 + 2", 1, 7,
                 "expected ')' but found end of input.");
    expect_error("incomplete expression in parentheses", "(1 + 2 *", 1, 9,
                 "unexpected end of input.");
    expect_error("missing closing parenthesis before number", "(1 + 2 3)", 1, 8,
                 "expected ')' but found number '3'.");
    expect_error("two expressions without separator", "1 2", 1, 3,
                 "unexpected number '2'.");
    expect_error("adjacent parentheses", "(1) (2)", 1, 5, "unexpected '('.");
    expect_error("number followed by identifier", "2x", 1, 2,
                 "unexpected identifier 'x'.");
    expect_error("equals at statement start", "= 5", 1, 1, "unexpected '='.");
    expect_error("assignment without expression", "x =", 1, 4,
                 "unexpected end of input.");
    expect_error("equals after an expression", "1 = 2", 1, 3, "unexpected '='.");
    expect_error("chained assignment", "x = y = 2", 1, 7, "unexpected '='.");
    expect_error("unbalanced closing parenthesis", "1 + 2)", 1, 6,
                 "unexpected ')'.");
    expect_error("newline ends an expression", "1 +\n2", 1, 4,
                 "unexpected end of statement.");
    expect_error("newline inside parentheses", "(1 +\n2)", 1, 5,
                 "unexpected end of statement.");
    expect_error("operator at start of second line", "1\n* 2", 2, 1,
                 "unexpected '*'.");
    expect_error("error on a later line", "1 + 2\n3 * )", 2, 5, "unexpected ')'.");
}

/* -- rendering ------------------------------------------------------------ */

static void report_checks(void)
{
    ec_buffer out;

    ec_buffer_init(&out);
    check("json quote plain",
          ec_json_quote(&out, "hello") && strcmp(out.data, "\"hello\"") == 0);
    ec_buffer_free(&out);

    ec_buffer_init(&out);
    check("json quote escapes",
          ec_json_quote(&out, "a\"b\\c") && strcmp(out.data, "\"a\\\"b\\\\c\"") == 0);
    ec_buffer_free(&out);

    ec_buffer_init(&out);
    check("json quote control characters",
          ec_json_quote(&out, "a\nb\tc") && strcmp(out.data, "\"a\\nb\\tc\"") == 0);
    ec_buffer_free(&out);

    ec_buffer_init(&out);
    check("json quote low control",
          ec_json_quote(&out, "\x01") && strcmp(out.data, "\"\\u0001\"") == 0);
    ec_buffer_free(&out);

    ec_buffer_init(&out);
    check("json quote keeps korean",
          ec_json_quote(&out, "한글") && strcmp(out.data, "\"한글\"") == 0);
    ec_buffer_free(&out);

    ec_buffer_init(&out);
    int64_t results[] = {3 * EC_SCALE, 500000};
    check("text report", ec_render_text(&out, results, 2)
                             && strcmp(out.data, "3\n0.5\n") == 0);
    ec_buffer_free(&out);

    ec_buffer_init(&out);
    check("empty text report", ec_render_text(&out, results, 0) && out.length == 0);
    ec_buffer_free(&out);
}

/* -- parser structure ----------------------------------------------------- */

static void structure_checks(void)
{
    ec_text text;
    ec_token_list tokens;
    ec_program program;
    ec_error error;
    memset(&error, 0, sizeof error);

    decode_text("1 + 2 * 3; x = -4 ^ 2", &text);
    check("program tokenizes", ec_tokenize(&text, &tokens, &error));
    check("program parses", ec_parse_program(&text, &tokens, &program, &error));
    check_size("two statements", 2, program.length);
    check("first is an expression statement",
          program.data[0].kind == EC_STMT_EXPRESSION);
    check("expression root is addition",
          program.data[0].expression->kind == EC_NODE_BINARY
              && program.data[0].expression->op == '+');
    check("right side of addition is multiplication",
          program.data[0].expression->right->kind == EC_NODE_BINARY
              && program.data[0].expression->right->op == '*');
    check("second statement is an assignment",
          program.data[1].kind == EC_STMT_ASSIGNMENT
              && strcmp(program.data[1].name, "x") == 0);
    check("assignment value is a unary minus",
          program.data[1].expression->kind == EC_NODE_UNARY
              && program.data[1].expression->op == '-');
    check("unary operand is a power",
          program.data[1].expression->left->kind == EC_NODE_BINARY
              && program.data[1].expression->left->op == '^');
    ec_program_free(&program);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("2 ^ 3 ^ 2", &text);
    ec_tokenize(&text, &tokens, &error);
    ec_parse_program(&text, &tokens, &program, &error);
    check("power is right associative",
          program.data[0].expression->kind == EC_NODE_BINARY
              && program.data[0].expression->op == '^'
              && program.data[0].expression->right->kind == EC_NODE_BINARY
              && program.data[0].expression->right->op == '^'
              && program.data[0].expression->left->kind == EC_NODE_NUMBER);
    ec_program_free(&program);
    ec_token_list_free(&tokens);
    ec_text_free(&text);

    decode_text("1 + x", &text);
    ec_tokenize(&text, &tokens, &error);
    ec_parse_program(&text, &tokens, &program, &error);
    check("variable position", program.data[0].expression->right->column == 5);
    check("operator position", program.data[0].expression->column == 3);
    ec_program_free(&program);
    ec_token_list_free(&tokens);
    ec_text_free(&text);
}

int main(void)
{
    format_checks();
    arithmetic_checks();
    overflow_and_power_checks();
    decode_checks();
    tokenizer_checks();
    evaluation_checks();
    evaluation_error_checks();
    syntax_error_checks();
    report_checks();
    structure_checks();

    if (checks_failed == 0) {
        printf("%d checks passed.\n", checks_run);
        return 0;
    }
    printf("%d passed, %d failed.\n", checks_run - checks_failed, checks_failed);
    return 1;
}
