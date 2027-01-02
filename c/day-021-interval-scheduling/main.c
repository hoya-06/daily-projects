/*
 * Day 21 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a file of "-" (or no file) means standard input.
 *
 * Exit status: 0 success, 2 usage error or script error, 3 unreadable script
 * or invalid UTF-8.
 */
#include "intervalops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_ERROR 2
#define EXIT_INPUT 3

static const char USAGE[] =
    "Usage: intervalops [options] [FILE]\n"
    "\n"
    "Run a greedy interval scheduling operation script over half-open intervals\n"
    "[start, end) with non-negative 64-bit integer endpoints. An activity is\n"
    "chosen only when it starts at or after the finish of the previous one, so\n"
    "touching intervals [1, 3) and [3, 5) are compatible. Every sort is a\n"
    "hand-written stable bottom-up iterative merge sort.\n"
    "FILE may be '-' or omitted for standard input.\n"
    "\n"
    "Options:\n"
    "      --stats         print a statistics summary instead of operation output\n"
    "      --json          print the statistics as JSON instead of operation output\n"
    "  -h, --help          show this help and exit\n"
    "\n"
    "Commands: add NAME START END [WEIGHT], remove NAME, schedule, weighted,\n"
    "merge, dump, clear.\n"
    "Endpoints are 0 <= START < END <= 9223372036854775807; WEIGHT is a\n"
    "non-negative 64-bit integer (default 1).\n"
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
        fprintf(stderr, "Error: %s\nTry 'intervalops --help' for more information.\n", message);
        return EXIT_ERROR;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        return EXIT_OK;
    }

    iv_buffer error;
    iv_buffer_init(&error);

    iv_source source;
    if (!iv_read_source(options.file, stdin, &source, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        iv_buffer_free(&error);
        return EXIT_INPUT;
    }

    iv_program program;
    if (!iv_parse_source(&source, &program, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        iv_program_free(&program);
        iv_source_free(&source);
        iv_buffer_free(&error);
        return EXIT_ERROR;
    }

    iv_result result;
    if (!iv_execute(&source, &program, &result, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        iv_program_free(&program);
        iv_source_free(&source);
        iv_buffer_free(&error);
        return EXIT_ERROR;
    }

    iv_buffer output;
    iv_buffer_init(&output);
    bool rendered;
    if (options.as_json) {
        rendered = iv_render_json(&result, &output);
    } else if (options.as_stats) {
        rendered = iv_render_stats(&result, &output);
    } else {
        rendered = iv_buffer_append_n(&output, result.output.data, result.output.length);
    }

    int status = EXIT_OK;
    if (!rendered) {
        print_error("out of memory while formatting the output.",
                    strlen("out of memory while formatting the output."));
        status = EXIT_INPUT;
    } else if (output.length > 0) {
        fwrite(output.data, 1, output.length, stdout);
    }

    iv_buffer_free(&output);
    iv_result_free(&result);
    iv_program_free(&program);
    iv_source_free(&source);
    iv_buffer_free(&error);
    return status;
}
