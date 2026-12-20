/*
 * Day 8 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a file of "-" (or no file) means standard input.
 *
 * Exit status: 0 success, 2 usage error or script error, 3 unreadable script
 * or invalid UTF-8.
 */
#include "dequeops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_ERROR 2
#define EXIT_INPUT 3

static const char USAGE[] =
    "Usage: dequeops [options] [FILE]\n"
    "\n"
    "Run a deque operation script against a double-ended queue built from\n"
    "scratch, with a circular-array or doubly-linked-list backend. FILE may be\n"
    "'-' or omitted for standard input.\n"
    "\n"
    "Options:\n"
    "  -b, --backend NAME   backend to use: array (default) or list\n"
    "  -c, --capacity N     maximum number of elements (positive integer)\n"
    "      --stats          print a statistics summary instead of operation output\n"
    "      --json           print the statistics as JSON instead of operation output\n"
    "  -h, --help           show this help and exit\n"
    "\n"
    "Commands: push_front V, push_back V, pop_front, pop_back, peek_front,\n"
    "peek_back, get I, size, empty, clear, dump. Lines whose first non-blank\n"
    "character is '#' are comments.\n"
    "\n"
    "Exit status: 0 success, 2 usage or script error, 3 unreadable or invalid input.\n";

typedef struct {
    const char *file;
    const char *backend;
    bool bounded;
    size_t limit;
    bool as_json;
    bool as_stats;
    bool want_help;
} cli_options;

/* Parses a positive capacity up to DQ_MAX_INDEX, or sets message and fails. */
static bool parse_capacity(const char *value, size_t *out, bool *bounded, char *message,
                           size_t message_len)
{
    bool valid = value[0] != '\0';
    size_t number = 0;
    for (size_t index = 0; value[index] != '\0' && valid; index++) {
        char c = value[index];
        if (c < '0' || c > '9') {
            valid = false;
        } else {
            number = number * 10 + (size_t)(c - '0');
            if (number > DQ_MAX_INDEX) {
                valid = false;
            }
        }
    }
    if (!valid || number < 1) {
        snprintf(message, message_len,
                 "invalid capacity '%s': expected a positive integer.", value);
        return false;
    }
    *out = number;
    *bounded = true;
    return true;
}

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    memset(options, 0, sizeof *options);
    options->file = "-";
    options->backend = "array";

    const char *positional[2] = {NULL, NULL};
    size_t positional_count = 0;

    int index = 1;
    while (index < argc) {
        const char *argument = argv[index];
        index++;

        if (strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0) {
            options->want_help = true;
        } else if (strcmp(argument, "--json") == 0) {
            options->as_json = true;
        } else if (strcmp(argument, "--stats") == 0) {
            options->as_stats = true;
        } else if (strcmp(argument, "-b") == 0 || strcmp(argument, "--backend") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            options->backend = argv[index];
            index++;
        } else if (strncmp(argument, "--backend=", 10) == 0) {
            options->backend = argument + 10;
        } else if (strcmp(argument, "-c") == 0 || strcmp(argument, "--capacity") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            if (!parse_capacity(argv[index], &options->limit, &options->bounded, message,
                                message_len)) {
                return false;
            }
            index++;
        } else if (strncmp(argument, "--capacity=", 11) == 0) {
            if (!parse_capacity(argument + 11, &options->limit, &options->bounded, message,
                                message_len)) {
                return false;
            }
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

    if (options->want_help) {
        return true;
    }
    if (strcmp(options->backend, "array") != 0 && strcmp(options->backend, "list") != 0) {
        snprintf(message, message_len, "invalid backend '%s': expected 'array' or 'list'.",
                 options->backend);
        return false;
    }
    if (positional_count > 1) {
        snprintf(message, message_len, "expected at most one input file, got %zu.",
                 positional_count);
        return false;
    }
    if (options->as_json && options->as_stats) {
        snprintf(message, message_len, "%s",
                 "options '--json' and '--stats' cannot be used together.");
        return false;
    }
    if (positional_count == 1) {
        options->file = positional[0];
    }
    return true;
}

int main(int argc, char **argv)
{
    cli_options options;
    char message[512];
    message[0] = '\0';

    if (!parse_args(argc, argv, &options, message, sizeof message)) {
        fprintf(stderr, "Error: %s\nTry 'dequeops --help' for more information.\n", message);
        return EXIT_ERROR;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        return EXIT_OK;
    }

    dq_source source;
    if (!dq_read_source(options.file, stdin, &source, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        return EXIT_INPUT;
    }

    dq_program program;
    if (!dq_parse_source(&source, &program, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        dq_source_free(&source);
        return EXIT_ERROR;
    }

    dq_result result;
    if (!dq_execute(&source, &program, options.backend, options.bounded, options.limit, &result,
                    message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        dq_program_free(&program);
        dq_source_free(&source);
        return EXIT_ERROR;
    }

    dq_buffer output;
    dq_buffer_init(&output);
    bool rendered;
    if (options.as_json) {
        rendered = dq_render_json(&result, &output);
    } else if (options.as_stats) {
        rendered = dq_render_stats(&result, &output);
    } else {
        rendered = dq_buffer_append_n(&output, result.output.data, result.output.length);
    }

    int status = EXIT_OK;
    if (!rendered) {
        fprintf(stderr, "Error: %s\n", "out of memory while formatting the output.");
        status = EXIT_INPUT;
    } else if (output.length > 0) {
        fwrite(output.data, 1, output.length, stdout);
    }

    dq_buffer_free(&output);
    dq_result_free(&result);
    dq_program_free(&program);
    dq_source_free(&source);
    return status;
}
