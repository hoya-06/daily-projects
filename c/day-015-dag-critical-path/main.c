/*
 * Day 15 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a file of "-" (or no file) means standard input.
 *
 * Exit status: 0 success, 2 usage error or script error, 3 unreadable script
 * or invalid UTF-8.
 */
#include "dagops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_ERROR 2
#define EXIT_INPUT 3

static const char USAGE[] =
    "Usage: dagops [options] [FILE]\n"
    "\n"
    "Run a DAG topological ordering and critical path operation script. The graph\n"
    "is a directed weighted graph with sorted vertex names; Kahn's algorithm uses\n"
    "a hand-written binary min-heap keyed by Unicode code-point order, and a\n"
    "forward and a backward pass over the topological order compute earliest and\n"
    "latest times, slack and the critical path. FILE may be '-' or omitted for\n"
    "standard input.\n"
    "\n"
    "Options:\n"
    "      --stats         print a statistics summary instead of operation output\n"
    "      --json          print the statistics as JSON instead of operation output\n"
    "  -h, --help          show this help and exit\n"
    "\n"
    "Commands: addVertex V, addEdge U V W, vertices, edges, empty, clear,\n"
    "toposort, schedule, criticalPath, dump.\n"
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
        fprintf(stderr, "Error: %s\nTry 'dagops --help' for more information.\n", message);
        return EXIT_ERROR;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        return EXIT_OK;
    }

    du_buffer error;
    du_buffer_init(&error);

    du_source source;
    if (!du_read_source(options.file, stdin, &source, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        du_buffer_free(&error);
        return EXIT_INPUT;
    }

    du_program program;
    if (!du_parse_source(&source, &program, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        du_program_free(&program);
        du_source_free(&source);
        du_buffer_free(&error);
        return EXIT_ERROR;
    }

    du_result result;
    if (!du_execute(&source, &program, &result, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        du_program_free(&program);
        du_source_free(&source);
        du_buffer_free(&error);
        return EXIT_ERROR;
    }

    du_buffer output;
    du_buffer_init(&output);
    bool rendered;
    if (options.as_json) {
        rendered = du_render_json(&result, &output);
    } else if (options.as_stats) {
        rendered = du_render_stats(&result, &output);
    } else {
        rendered = du_buffer_append_n(&output, result.output.data, result.output.length);
    }

    int status = EXIT_OK;
    if (!rendered) {
        print_error("out of memory while formatting the output.",
                    strlen("out of memory while formatting the output."));
        status = EXIT_INPUT;
    } else if (output.length > 0) {
        fwrite(output.data, 1, output.length, stdout);
    }

    du_buffer_free(&output);
    du_result_free(&result);
    du_program_free(&program);
    du_source_free(&source);
    du_buffer_free(&error);
    return status;
}
