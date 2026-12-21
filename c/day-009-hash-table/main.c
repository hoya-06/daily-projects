/*
 * Day 9 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a file of "-" (or no file) means standard input.
 *
 * Exit status: 0 success, 2 usage error or script error, 3 unreadable script
 * or invalid UTF-8.
 */
#include "hashops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_ERROR 2
#define EXIT_INPUT 3

static const char USAGE[] =
    "Usage: hashops [options] [FILE]\n"
    "\n"
    "Run a hash table operation script against a hash table built from scratch,\n"
    "with separate-chaining or open-addressing (linear probing) collision\n"
    "resolution. FILE may be '-' or omitted for standard input.\n"
    "\n"
    "Options:\n"
    "  -s, --strategy NAME  collision strategy: chaining (default) or probing\n"
    "  -c, --capacity N     initial bucket count: a power of two from 4 to 1048576\n"
    "      --stats          print a statistics summary instead of operation output\n"
    "      --json           print the statistics as JSON instead of operation output\n"
    "  -h, --help           show this help and exit\n"
    "\n"
    "Commands: put K V, get K, delete K, has K, hash K, size, empty, clear,\n"
    "keys, load, dump. Lines whose first non-blank character is '#' are comments.\n"
    "\n"
    "Exit status: 0 success, 2 usage or script error, 3 unreadable or invalid input.\n";

typedef struct {
    const char *file;
    const char *strategy;
    bool has_capacity;
    size_t capacity;
    bool as_json;
    bool as_stats;
    bool want_help;
} cli_options;

/* Parses a power-of-two capacity from 4 to 1,048,576, or sets message and fails. */
static bool parse_capacity(const char *value, size_t *out, bool *has_capacity, char *message,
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
            if (number > HO_MAX_CAPACITY) {
                valid = false;
            }
        }
    }
    if (!valid || number < HO_MIN_CAPACITY || (number & (number - 1)) != 0) {
        snprintf(message, message_len,
                 "invalid capacity '%s': expected a power of two between %zu and %zu.", value,
                 HO_MIN_CAPACITY, HO_MAX_CAPACITY);
        return false;
    }
    *out = number;
    *has_capacity = true;
    return true;
}

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    memset(options, 0, sizeof *options);
    options->file = "-";
    options->strategy = "chaining";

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
        } else if (strcmp(argument, "-s") == 0 || strcmp(argument, "--strategy") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            options->strategy = argv[index];
            index++;
        } else if (strncmp(argument, "--strategy=", 11) == 0) {
            options->strategy = argument + 11;
        } else if (strcmp(argument, "-c") == 0 || strcmp(argument, "--capacity") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            if (!parse_capacity(argv[index], &options->capacity, &options->has_capacity, message,
                                message_len)) {
                return false;
            }
            index++;
        } else if (strncmp(argument, "--capacity=", 11) == 0) {
            if (!parse_capacity(argument + 11, &options->capacity, &options->has_capacity,
                                message, message_len)) {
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
    if (strcmp(options->strategy, "chaining") != 0 && strcmp(options->strategy, "probing") != 0) {
        snprintf(message, message_len, "invalid strategy '%s': expected 'chaining' or 'probing'.",
                 options->strategy);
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
        fprintf(stderr, "Error: %s\nTry 'hashops --help' for more information.\n", message);
        return EXIT_ERROR;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        return EXIT_OK;
    }

    ho_source source;
    if (!ho_read_source(options.file, stdin, &source, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        return EXIT_INPUT;
    }

    ho_program program;
    if (!ho_parse_source(&source, &program, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        ho_source_free(&source);
        return EXIT_ERROR;
    }

    ho_result result;
    if (!ho_execute(&source, &program, options.strategy, options.has_capacity, options.capacity,
                    &result, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        ho_program_free(&program);
        ho_source_free(&source);
        return EXIT_ERROR;
    }

    ho_buffer output;
    ho_buffer_init(&output);
    bool rendered;
    if (options.as_json) {
        rendered = ho_render_json(&result, &output);
    } else if (options.as_stats) {
        rendered = ho_render_stats(&result, &output);
    } else {
        rendered = ho_buffer_append_n(&output, result.output.data, result.output.length);
    }

    int status = EXIT_OK;
    if (!rendered) {
        fprintf(stderr, "Error: %s\n", "out of memory while formatting the output.");
        status = EXIT_INPUT;
    } else if (output.length > 0) {
        fwrite(output.data, 1, output.length, stdout);
    }

    ho_buffer_free(&output);
    ho_result_free(&result);
    ho_program_free(&program);
    ho_source_free(&source);
    return status;
}
