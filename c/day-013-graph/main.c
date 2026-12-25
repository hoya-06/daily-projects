/*
 * Day 13 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a file of "-" (or no file) means standard input.
 *
 * Exit status: 0 success, 2 usage error or script error, 3 unreadable script
 * or invalid UTF-8.
 */
#include "graphops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_ERROR 2
#define EXIT_INPUT 3

static const char USAGE[] =
    "Usage: graphops [options] [FILE]\n"
    "\n"
    "Run a weighted graph operation script against a graph built from scratch with\n"
    "sorted adjacency lists, iterative BFS/DFS and Dijkstra's algorithm using a\n"
    "hand-written binary min-heap. FILE may be '-' or omitted for standard input.\n"
    "\n"
    "Options:\n"
    "  -v, --variant NAME  graph variant: undirected (default) or directed\n"
    "      --stats         print a statistics summary instead of operation output\n"
    "      --json          print the statistics as JSON instead of operation output\n"
    "  -h, --help          show this help and exit\n"
    "\n"
    "Commands: addVertex V, addEdge U V W, removeEdge U V, hasEdge U V,\n"
    "neighbors V, degree V, vertices, edges, empty, clear, bfs START, dfs START,\n"
    "connected A B, components, distances START, shortestPath START END, dump.\n"
    "Lines whose first non-blank character is '#' are comments.\n"
    "\n"
    "Exit status: 0 success, 2 usage or script error, 3 unreadable or invalid input.\n";

typedef struct {
    const char *file;
    const char *variant;
    bool as_json;
    bool as_stats;
    bool want_help;
} cli_options;

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    memset(options, 0, sizeof *options);
    options->file = "-";
    options->variant = "undirected";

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
        } else if (strcmp(argument, "-v") == 0 || strcmp(argument, "--variant") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            options->variant = argv[index];
            index++;
        } else if (strncmp(argument, "--variant=", 10) == 0) {
            options->variant = argument + 10;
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
    if (strcmp(options->variant, "undirected") != 0 && strcmp(options->variant, "directed") != 0) {
        snprintf(message, message_len,
                 "invalid variant '%s': expected 'undirected' or 'directed'.", options->variant);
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
        fprintf(stderr, "Error: %s\nTry 'graphops --help' for more information.\n", message);
        return EXIT_ERROR;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        return EXIT_OK;
    }

    bool directed = strcmp(options.variant, "directed") == 0;

    go_buffer error;
    go_buffer_init(&error);

    go_source source;
    if (!go_read_source(options.file, stdin, &source, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        go_buffer_free(&error);
        return EXIT_INPUT;
    }

    go_program program;
    if (!go_parse_source(&source, &program, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        go_program_free(&program);
        go_source_free(&source);
        go_buffer_free(&error);
        return EXIT_ERROR;
    }

    go_result result;
    if (!go_execute(&source, &program, directed, &result, &error)) {
        print_error(error.data == NULL ? "" : error.data, error.length);
        go_program_free(&program);
        go_source_free(&source);
        go_buffer_free(&error);
        return EXIT_ERROR;
    }

    go_buffer output;
    go_buffer_init(&output);
    bool rendered;
    if (options.as_json) {
        rendered = go_render_json(&result, &output);
    } else if (options.as_stats) {
        rendered = go_render_stats(&result, &output);
    } else {
        rendered = go_buffer_append_n(&output, result.output.data, result.output.length);
    }

    int status = EXIT_OK;
    if (!rendered) {
        print_error("out of memory while formatting the output.",
                    strlen("out of memory while formatting the output."));
        status = EXIT_INPUT;
    } else if (output.length > 0) {
        fwrite(output.data, 1, output.length, stdout);
    }

    go_buffer_free(&output);
    go_result_free(&result);
    go_program_free(&program);
    go_source_free(&source);
    go_buffer_free(&error);
    return status;
}
