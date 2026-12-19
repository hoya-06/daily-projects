/*
 * Day 7 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the files, "--" ends option
 * parsing, and a file of "-" means standard input (at most one of them).
 *
 * Exit status: 0 no differences, 1 differences found, 2 usage error,
 * 3 unreadable input, invalid UTF-8, or inputs too large to compare.
 */
#include "unidiff.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_SAME 0
#define EXIT_DIFF 1
#define EXIT_USAGE 2
#define EXIT_INPUT 3

#define MAX_CONTEXT 1000000

static const char USAGE[] =
    "Usage: unidiff [options] OLD NEW\n"
    "\n"
    "Compare OLD and NEW line by line and print a unified diff, a summary\n"
    "(--stats) or a JSON report (--json). A file may be '-' for standard input;\n"
    "at most one of OLD and NEW may be '-'.\n"
    "\n"
    "Options:\n"
    "  -U, --context N    show N lines of context around each change\n"
    "                     (default 3; N is a non-negative integer)\n"
    "      --json         print the report as JSON instead of a diff\n"
    "      --stats        print a difference summary instead of a diff\n"
    "  -h, --help         show this help and exit\n"
    "\n"
    "Exit status: 0 no differences, 1 differences found, 2 usage error,\n"
    "3 unreadable or invalid input.\n";

/* A parsed command line. */
typedef struct {
    const char *files[2];
    size_t file_count;
    int context;
    bool as_json;
    bool as_stats;
    bool want_help;
} cli_options;

/* Parses a non-negative context length, or sets message and returns false. */
static bool parse_context(const char *value, int *out, char *message, size_t message_len)
{
    bool digits_only = value[0] != '\0';
    long number = 0;
    for (size_t index = 0; value[index] != '\0' && digits_only; index++) {
        char c = value[index];
        if (c < '0' || c > '9') {
            digits_only = false;
        } else {
            number = number * 10 + (c - '0');
            if (number > MAX_CONTEXT) {
                number = MAX_CONTEXT + 1L;
            }
        }
    }
    if (!digits_only || number > MAX_CONTEXT) {
        snprintf(message, message_len,
                 "invalid context length '%s': expected a non-negative integer.", value);
        return false;
    }
    *out = (int)number;
    return true;
}

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    memset(options, 0, sizeof *options);
    options->context = 3;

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
        } else if (strcmp(argument, "-U") == 0 || strcmp(argument, "--context") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            if (!parse_context(argv[index], &options->context, message, message_len)) {
                return false;
            }
            index++;
        } else if (strncmp(argument, "--context=", 10) == 0) {
            if (!parse_context(argument + 10, &options->context, message, message_len)) {
                return false;
            }
        } else if (strcmp(argument, "--") == 0) {
            while (index < argc) {
                if (options->file_count < 2) {
                    options->files[options->file_count] = argv[index];
                }
                options->file_count++;
                index++;
            }
        } else if (strcmp(argument, "-") == 0 || argument[0] != '-') {
            if (options->file_count < 2) {
                options->files[options->file_count] = argument;
            }
            options->file_count++;
        } else {
            snprintf(message, message_len, "unknown option '%s'.", argument);
            return false;
        }
    }

    if (options->want_help) {
        return true;
    }
    if (options->file_count != 2) {
        snprintf(message, message_len, "expected two input files, got %zu.",
                 options->file_count);
        return false;
    }
    if (strcmp(options->files[0], "-") == 0 && strcmp(options->files[1], "-") == 0) {
        snprintf(message, message_len, "%s",
                 "only one input may be read from standard input.");
        return false;
    }
    if (options->as_json && options->as_stats) {
        snprintf(message, message_len, "%s",
                 "options '--json' and '--stats' cannot be used together.");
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
        fprintf(stderr, "Error: %s\nTry 'unidiff --help' for more information.\n", message);
        return EXIT_USAGE;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        return EXIT_SAME;
    }

    ud_file old_file;
    ud_file new_file;
    memset(&old_file, 0, sizeof old_file);
    memset(&new_file, 0, sizeof new_file);
    if (!ud_read_source(options.files[0], stdin, &old_file, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        return EXIT_INPUT;
    }
    if (!ud_read_source(options.files[1], stdin, &new_file, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        ud_file_free(&old_file);
        return EXIT_INPUT;
    }

    ud_script script;
    memset(&script, 0, sizeof script);
    if (!ud_build_script(&old_file, &new_file, &script, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        ud_file_free(&old_file);
        ud_file_free(&new_file);
        return EXIT_INPUT;
    }

    ud_summary summary;
    memset(&summary, 0, sizeof summary);
    if (!ud_build_summary(&old_file, &new_file, &script, options.context, &summary, message,
                          sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        ud_script_free(&script);
        ud_file_free(&old_file);
        ud_file_free(&new_file);
        return EXIT_INPUT;
    }

    char *output = NULL;
    bool rendered;
    if (options.as_json) {
        rendered = ud_render_json(&summary, &output);
    } else if (options.as_stats) {
        rendered = ud_render_stats(&summary, &output);
    } else {
        rendered = ud_render_diff(&summary, &script, &output);
    }
    int status;
    if (!rendered) {
        fprintf(stderr, "Error: %s\n", "out of memory while formatting the output.");
        status = EXIT_INPUT;
    } else {
        fputs(output, stdout);
        status = summary.identical ? EXIT_SAME : EXIT_DIFF;
    }

    free(output);
    ud_summary_free(&summary);
    ud_script_free(&script);
    ud_file_free(&old_file);
    ud_file_free(&new_file);
    return status;
}
