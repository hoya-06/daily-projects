/*
 * Day 16 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a file of "-" (or no file) means standard input.
 *
 * Exit status: 0 success, 2 usage error or script error, 3 unreadable script
 * or invalid UTF-8.
 */
#include "knapops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_ERROR 2
#define EXIT_INPUT 3

static const char USAGE[] =
    "Usage: knapops [options] [FILE]\n"
    "\n"
    "Run a 0/1 knapsack dynamic programming operation script. The item catalog is\n"
    "a sorted array by Unicode code-point name; each solve builds the full\n"
    "bottom-up 2-D DP table dp[i][c] (0 <= i <= n, 0 <= c <= W) explicitly in\n"
    "memory and reconstructs the optimal subset with a prefer-skip tie-break.\n"
    "FILE may be '-' or omitted for standard input.\n"
    "\n"
    "Options:\n"
    "      --stats         print a statistics summary instead of operation output\n"
    "      --json          print the statistics as JSON instead of operation output\n"
    "  -h, --help          show this help and exit\n"
    "\n"
    "Commands: add NAME WEIGHT VALUE, remove NAME, solve CAPACITY, table CAPACITY,\n"
    "items, size, empty, dump, clear.\n"
    "Lines whose first non-blank character is '#' are comments.\n"
    "\n"
    "Exit status: 0 success, 2 usage or script error, 3 unreadable or invalid input.\n";

typedef struct {
    const char *file;
    bool as_json;
    bool as_stats;
    bool want_help;
} cli_options;

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    memset(options, 0, sizeof *options);
    options->file = "-";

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

/* Writes "Error: " + text + "\n" to stderr byte for byte (embedded NULs included). */
static void print_error(const char *text, size_t length)
{
    fputs("Error: ", stderr);
    if (length > 0) {
        fwrite(text, 1, length, stderr);
    }
    fputc('\n', stderr);
}

int main(int argc, char **argv)
{
    cli_options options;
    char message[512];
    message[0] = '\0';

    if (!parse_args(argc, argv, &options, message, sizeof message)) {
        fprintf(stderr, "Error: %s\nTry 'knapops --help' for more information.\n", message);
        return EXIT_ERROR;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        return EXIT_OK;
    }

    kn_buffer error;
    kn_buffer_init(&error);

    kn_source source;
    if (!kn_read_source(options.file, stdin, &source, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        kn_buffer_free(&error);
        return EXIT_INPUT;
    }

    kn_program program;
    if (!kn_parse_source(&source, &program, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        kn_program_free(&program);
        kn_source_free(&source);
        kn_buffer_free(&error);
        return EXIT_ERROR;
    }

    kn_result result;
    if (!kn_execute(&source, &program, &result, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        kn_program_free(&program);
        kn_source_free(&source);
        kn_buffer_free(&error);
        return EXIT_ERROR;
    }

    kn_buffer output;
    kn_buffer_init(&output);
    bool rendered;
    if (options.as_json) {
        rendered = kn_render_json(&result, &output);
    } else if (options.as_stats) {
        rendered = kn_render_stats(&result, &output);
    } else {
        rendered = kn_buffer_append_n(&output, result.output.data, result.output.length);
    }

    int status = EXIT_OK;
    if (!rendered) {
        print_error("out of memory while formatting the output.",
                    strlen("out of memory while formatting the output."));
        status = EXIT_INPUT;
    } else if (output.length > 0) {
        fwrite(output.data, 1, output.length, stdout);
    }

    kn_buffer_free(&output);
    kn_result_free(&result);
    kn_program_free(&program);
    kn_source_free(&source);
    kn_buffer_free(&error);
    return status;
}
