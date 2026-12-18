/*
 * Day 6 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a single "-" means standard input. --eval EXPR may be repeated;
 * the expressions run in order as if they were on consecutive lines.
 *
 * Exit status: 0 success, 2 usage error, 3 unreadable input or an expression
 * error (syntax or evaluation).
 */
#include "exprcalc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_USAGE 2
#define EXIT_INPUT 3

#define STDIN_NAME "<stdin>"
#define EVAL_NAME "<expr>"

static const char USAGE[] =
    "Usage: exprcalc [options] [FILE]\n"
    "\n"
    "Evaluate arithmetic expressions and print one result per expression\n"
    "statement. Statements are separated by a newline or ';', and\n"
    "'name = expr' assigns a variable.\n"
    "\n"
    "Reads the expression from FILE, from --eval EXPR, or from standard input\n"
    "when FILE is omitted or is '-'.\n"
    "\n"
    "Options:\n"
    "  -e, --eval EXPR    evaluate EXPR; may be repeated, with each EXPR\n"
    "                     evaluated in order\n"
    "      --json         print the results and variables as JSON\n"
    "  -h, --help         show this help and exit\n"
    "\n"
    "Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.\n";

/* A parsed command line. */
typedef struct {
    const char *source;
    const char **evals;
    size_t eval_count;
    bool as_json;
    bool want_help;
} cli_options;

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    const char *positional[2] = {NULL, NULL};
    size_t positional_count = 0;
    int index = 1;

    options->source = "-";
    options->eval_count = 0;
    options->as_json = false;
    options->want_help = false;
    options->evals = calloc((size_t)argc + 1, sizeof *options->evals);
    if (options->evals == NULL) {
        snprintf(message, message_len, "%s", "out of memory while reading the command line.");
        return false;
    }

    while (index < argc) {
        const char *argument = argv[index++];

        if (strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0) {
            options->want_help = true;
        } else if (strcmp(argument, "--json") == 0) {
            options->as_json = true;
        } else if (strcmp(argument, "-e") == 0 || strcmp(argument, "--eval") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            options->evals[options->eval_count++] = argv[index++];
        } else if (strncmp(argument, "--eval=", 7) == 0) {
            options->evals[options->eval_count++] = argument + 7;
        } else if (strcmp(argument, "--") == 0) {
            while (index < argc) {
                if (positional_count < 2) {
                    positional[positional_count] = argv[index];
                }
                positional_count++;
                index++;
            }
        } else if (strcmp(argument, "-") == 0 || argument[0] != '-') {
            if (positional_count < 2) {
                positional[positional_count] = argument;
            }
            positional_count++;
        } else {
            snprintf(message, message_len, "unknown option '%s'.", argument);
            return false;
        }
    }

    if (positional_count > 1) {
        snprintf(message, message_len, "expected at most one input file, got %zu.",
                 positional_count);
        return false;
    }
    if (positional_count > 0 && options->eval_count > 0) {
        snprintf(message, message_len, "%s",
                 "an input file and --eval cannot be used together.");
        return false;
    }
    if (positional_count > 0) {
        options->source = positional[0];
    }
    return true;
}

/* Growable byte array used while reading the input. */
typedef struct {
    unsigned char *data;
    size_t length;
    size_t capacity;
} byte_buffer;

static void byte_buffer_init(byte_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static void byte_buffer_free(byte_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool byte_buffer_append(byte_buffer *buffer, const unsigned char *bytes,
                               size_t length)
{
    if (buffer->length + length > buffer->capacity) {
        size_t capacity = buffer->capacity == 0 ? 256 : buffer->capacity;
        while (capacity < buffer->length + length) {
            if (capacity > (size_t)-1 / 2) {
                return false;
            }
            capacity *= 2;
        }
        unsigned char *grown = realloc(buffer->data, capacity);
        if (grown == NULL) {
            return false;
        }
        buffer->data = grown;
        buffer->capacity = capacity;
    }
    if (length > 0) {
        memcpy(buffer->data + buffer->length, bytes, length);
    }
    buffer->length += length;
    return true;
}

static bool read_stream(FILE *stream, byte_buffer *buffer, char *message,
                        size_t message_len)
{
    unsigned char chunk[4096];
    for (;;) {
        size_t read = fread(chunk, 1, sizeof chunk, stream);
        if (read > 0 && !byte_buffer_append(buffer, chunk, read)) {
            snprintf(message, message_len, "%s", "out of memory while reading the input.");
            return false;
        }
        if (read < sizeof chunk) {
            if (ferror(stream)) {
                snprintf(message, message_len, "%s", strerror(errno));
                return false;
            }
            break;
        }
    }
    return true;
}

static bool read_file(const char *path, byte_buffer *buffer, char *message,
                      size_t message_len)
{
    FILE *stream = fopen(path, "rb");
    if (stream == NULL) {
        snprintf(message, message_len, "cannot read '%s': %s", path, strerror(errno));
        return false;
    }
    char reason[256];
    reason[0] = '\0';
    bool ok = read_stream(stream, buffer, reason, sizeof reason);
    fclose(stream);
    if (!ok) {
        snprintf(message, message_len, "cannot read '%s': %s", path, reason);
    }
    return ok;
}

static bool read_stdin(byte_buffer *buffer, char *message, size_t message_len)
{
    char reason[256];
    reason[0] = '\0';
    if (!read_stream(stdin, buffer, reason, sizeof reason)) {
        snprintf(message, message_len, "cannot read %s: %s", STDIN_NAME, reason);
        return false;
    }
    return true;
}

int main(int argc, char **argv)
{
    cli_options options;
    char message[512];
    message[0] = '\0';

    if (!parse_args(argc, argv, &options, message, sizeof message)) {
        fprintf(stderr, "Error: %s\nTry 'exprcalc --help' for more information.\n", message);
        free(options.evals);
        return EXIT_USAGE;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        free(options.evals);
        return EXIT_OK;
    }

    byte_buffer bytes;
    byte_buffer_init(&bytes);
    const char *name = NULL;
    bool loaded = false;

    if (options.eval_count > 0) {
        name = EVAL_NAME;
        loaded = true;
        for (size_t i = 0; i < options.eval_count && loaded; i++) {
            if (i > 0 && !byte_buffer_append(&bytes, (const unsigned char *)"\n", 1)) {
                loaded = false;
                break;
            }
            if (!byte_buffer_append(&bytes, (const unsigned char *)options.evals[i],
                                    strlen(options.evals[i]))) {
                loaded = false;
            }
        }
        if (!loaded) {
            snprintf(message, sizeof message, "%s", "out of memory while reading the input.");
        }
    } else if (strcmp(options.source, "-") == 0) {
        name = STDIN_NAME;
        loaded = read_stdin(&bytes, message, sizeof message);
    } else {
        name = options.source;
        loaded = read_file(options.source, &bytes, message, sizeof message);
    }
    if (!loaded) {
        fprintf(stderr, "Error: %s\n", message);
        byte_buffer_free(&bytes);
        free(options.evals);
        return EXIT_INPUT;
    }

    ec_text program;
    if (!ec_decode_utf8(bytes.data, bytes.length, name, &program, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        byte_buffer_free(&bytes);
        free(options.evals);
        return EXIT_INPUT;
    }
    byte_buffer_free(&bytes);

    ec_buffer output;
    ec_buffer_init(&output);
    ec_error error;
    memset(&error, 0, sizeof error);
    if (!ec_run(&program, options.as_json, &output, &error)) {
        fprintf(stderr, "Error: %s: line %d, column %d: %s\n", name, error.line,
                error.column, error.message);
        ec_text_free(&program);
        ec_buffer_free(&output);
        free(options.evals);
        return EXIT_INPUT;
    }

    if (output.length > 0) {
        fwrite(output.data, 1, output.length, stdout);
    }

    ec_buffer_free(&output);
    ec_text_free(&program);
    free(options.evals);
    return EXIT_OK;
}
