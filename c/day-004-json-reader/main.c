/*
 * Day 4 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a single "-" means standard input.
 *
 * Exit status: 0 success, 2 usage or path error, 3 unreadable or invalid input.
 */
#include "jsonread.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_USAGE 2
#define EXIT_INPUT 3

#define STDIN_NAME "<stdin>"

static const char USAGE[] =
    "Usage: jsonread [options] [FILE]\n"
    "\n"
    "Read a JSON document and report a summary of its tree, or print one value\n"
    "selected with --path.\n"
    "\n"
    "Reads standard input when FILE is omitted or is '-'.\n"
    "\n"
    "Options:\n"
    "  -p, --path QUERY   print the value at a dotted path such as user.name,\n"
    "                     items[0].price or [2] instead of the summary\n"
    "      --json         print the summary as JSON; with --path, print the selected\n"
    "                     value as compact JSON\n"
    "  -h, --help         show this help and exit\n"
    "\n"
    "Exit status: 0 success, 2 usage or path error, 3 unreadable or invalid input.\n";

/* A parsed command line. */
typedef struct {
    const char *source;
    const char *path_text;
    bool as_json;
    bool want_help;
} cli_options;

/* Validates a path now so a syntax error is reported when it is seen. */
static bool check_path(const char *text, char *message, size_t message_len)
{
    jr_path path;
    jr_status status = jr_path_parse(text, &path, message, message_len);

    if (status == JR_OK) {
        jr_path_free(&path);
        return true;
    }
    if (status == JR_ERR_NO_MEMORY) {
        snprintf(message, message_len, "out of memory while parsing the path.");
    }
    return false;
}

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    const char *positional[2] = {NULL, NULL};
    size_t positional_count = 0;
    int index = 1;

    options->source = "-";
    options->path_text = NULL;
    options->as_json = false;
    options->want_help = false;

    while (index < argc) {
        const char *argument = argv[index++];

        if (strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0) {
            options->want_help = true;
        } else if (strcmp(argument, "--json") == 0) {
            options->as_json = true;
        } else if (strcmp(argument, "-p") == 0 || strcmp(argument, "--path") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            options->path_text = argv[index++];
            if (!check_path(options->path_text, message, message_len)) {
                return false;
            }
        } else if (strncmp(argument, "--path=", 7) == 0) {
            options->path_text = argument + 7;
            if (!check_path(options->path_text, message, message_len)) {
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

    if (positional_count > 1) {
        snprintf(message, message_len, "expected at most one input file, got %zu.",
                 positional_count);
        return false;
    }
    if (positional_count == 1) {
        options->source = positional[0];
    }
    return true;
}

/* Reads all of @p stream into a freshly allocated buffer. */
static bool read_stream(FILE *stream, const char *label, unsigned char **data,
                        size_t *length, char *message, size_t message_len)
{
    size_t capacity = 0;
    size_t used = 0;
    unsigned char *buffer = NULL;

    for (;;) {
        size_t taken;

        if (used == capacity) {
            size_t grown_capacity = capacity == 0 ? 65536 : capacity * 2;
            unsigned char *grown = realloc(buffer, grown_capacity);
            if (grown == NULL) {
                free(buffer);
                snprintf(message, message_len, "cannot read %s: out of memory", label);
                return false;
            }
            buffer = grown;
            capacity = grown_capacity;
        }

        taken = fread(buffer + used, 1, capacity - used, stream);
        used += taken;
        if (taken == 0) {
            if (ferror(stream)) {
                snprintf(message, message_len, "cannot read %s: %s", label,
                         strerror(errno));
                free(buffer);
                return false;
            }
            break;
        }
    }

    *data = buffer;
    *length = used;
    return true;
}

int main(int argc, char **argv)
{
    cli_options options;
    char message[JR_ERROR_LEN];
    unsigned char *data = NULL;
    size_t length = 0;
    size_t bad_offset = 0;
    const char *name = STDIN_NAME;
    jr_text text;
    jr_node *root = NULL;
    jr_status status;
    jr_buffer report;

    if (!parse_args(argc, argv, &options, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        fprintf(stderr, "Try 'jsonread --help' for more information.\n");
        return EXIT_USAGE;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        return EXIT_OK;
    }

    if (strcmp(options.source, "-") == 0) {
        if (!read_stream(stdin, STDIN_NAME, &data, &length, message, sizeof message)) {
            fprintf(stderr, "Error: %s\n", message);
            return EXIT_INPUT;
        }
    } else {
        char label[JR_ERROR_LEN];
        FILE *stream;
        name = options.source;
        stream = fopen(options.source, "rb");
        if (stream == NULL) {
            fprintf(stderr, "Error: cannot read '%s': %s\n", options.source, strerror(errno));
            return EXIT_INPUT;
        }
        snprintf(label, sizeof label, "'%s'", options.source);
        if (!read_stream(stream, label, &data, &length, message, sizeof message)) {
            fclose(stream);
            fprintf(stderr, "Error: %s\n", message);
            return EXIT_INPUT;
        }
        fclose(stream);
    }

    status = jr_text_decode(data, length, &text, &bad_offset);
    if (status != JR_OK) {
        if (status == JR_ERR_NO_MEMORY) {
            fprintf(stderr, "Error: out of memory while reading '%s'.\n", name);
        } else {
            fprintf(stderr, "Error: '%s' is not valid UTF-8 (byte offset %zu).\n", name,
                    bad_offset);
        }
        free(data);
        return EXIT_INPUT;
    }
    free(data);

    status = jr_parse(&text, &root, message, sizeof message);
    jr_text_free(&text);
    if (status != JR_OK) {
        if (status == JR_ERR_NO_MEMORY) {
            fprintf(stderr, "Error: out of memory while parsing '%s'.\n", name);
        } else {
            fprintf(stderr, "Error: %s\n", message);
        }
        return EXIT_INPUT;
    }

    jr_buffer_init(&report);
    if (options.path_text != NULL) {
        jr_path path;
        const jr_node *selected = NULL;

        status = jr_path_parse(options.path_text, &path, message, sizeof message);
        if (status == JR_OK) {
            status = jr_path_lookup(root, &path, options.path_text, &selected, message,
                                    sizeof message);
            jr_path_free(&path);
        }
        if (status == JR_ERR_PATH_LOOKUP) {
            fprintf(stderr, "Error: %s\n", message);
            jr_node_free(root);
            return EXIT_USAGE;
        }
        if (status != JR_OK) {
            if (status == JR_ERR_PATH_SYNTAX) {
                fprintf(stderr, "Error: %s\n", message);
                fprintf(stderr, "Try 'jsonread --help' for more information.\n");
            } else {
                fprintf(stderr, "Error: out of memory while evaluating the path.\n");
            }
            jr_node_free(root);
            return EXIT_USAGE;
        }
        status = jr_render_selected(selected, options.as_json, &report);
    } else {
        jr_summary summary;
        status = jr_summarize(root, name, &summary);
        if (status == JR_OK) {
            status = options.as_json ? jr_render_summary_json(&summary, &report)
                                     : jr_render_summary_text(&summary, &report);
            jr_summary_free(&summary);
        }
    }

    if (status != JR_OK) {
        fprintf(stderr, "Error: out of memory while rendering the report.\n");
        jr_buffer_free(&report);
        jr_node_free(root);
        return EXIT_INPUT;
    }

    fwrite(report.data, 1, report.length, stdout);

    jr_buffer_free(&report);
    jr_node_free(root);
    return EXIT_OK;
}
