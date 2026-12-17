/*
 * Day 5 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a single "-" means standard input.
 *
 * Exit status: 0 success, 2 usage or query error, 3 unreadable or invalid input.
 */
#include "iniconf.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_USAGE 2
#define EXIT_INPUT 3

#define STDIN_NAME "<stdin>"

static const char USAGE[] =
    "Usage: iniconf [options] [FILE]\n"
    "\n"
    "Read one or more INI configuration files and report a summary of the sections\n"
    "and keys they define, or print one value selected with --get.\n"
    "\n"
    "Reads standard input when FILE is omitted or is '-'.\n"
    "\n"
    "Options:\n"
    "  -g, --get QUERY    print the value of a key instead of the summary; QUERY is\n"
    "                     'key' for the global section or 'section.key'\n"
    "  -o, --override FILE\n"
    "                     read FILE after the main file; a key it defines replaces\n"
    "                     the earlier value (repeatable)\n"
    "      --json         print the summary as JSON; with --get, print the value as\n"
    "                     JSON\n"
    "  -h, --help         show this help and exit\n"
    "\n"
    "Exit status: 0 success, 2 usage or query error, 3 unreadable or invalid input.\n";

/* A parsed command line. */
typedef struct {
    const char *source;
    const char **overrides;
    size_t override_count;
    const char *query;
    bool as_json;
    bool want_help;
} cli_options;

static bool add_override(cli_options *options, const char *name, char *message,
                         size_t message_len)
{
    if (strcmp(name, "-") == 0) {
        snprintf(message, message_len, "standard input cannot be used as an override file.");
        return false;
    }
    options->overrides[options->override_count++] = name;
    return true;
}

static bool check_query(const char *text, char *message, size_t message_len)
{
    return ic_query_check(text, message, message_len) == IC_OK;
}

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    const char *positional[2] = {NULL, NULL};
    size_t positional_count = 0;
    int index = 1;

    options->source = "-";
    options->override_count = 0;
    options->query = NULL;
    options->as_json = false;
    options->want_help = false;
    options->overrides = calloc((size_t)argc + 1, sizeof *options->overrides);
    if (options->overrides == NULL) {
        snprintf(message, message_len, "out of memory while reading the command line.");
        return false;
    }

    while (index < argc) {
        const char *argument = argv[index++];

        if (strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0) {
            options->want_help = true;
        } else if (strcmp(argument, "--json") == 0) {
            options->as_json = true;
        } else if (strcmp(argument, "-g") == 0 || strcmp(argument, "--get") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            options->query = argv[index++];
            if (!check_query(options->query, message, message_len)) {
                return false;
            }
        } else if (strncmp(argument, "--get=", 6) == 0) {
            options->query = argument + 6;
            if (!check_query(options->query, message, message_len)) {
                return false;
            }
        } else if (strcmp(argument, "-o") == 0 || strcmp(argument, "--override") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            if (!add_override(options, argv[index++], message, message_len)) {
                return false;
            }
        } else if (strncmp(argument, "--override=", 11) == 0) {
            if (!add_override(options, argument + 11, message, message_len)) {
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

/* Reads, decodes and parses one layer into @p config. */
static int read_layer(ic_config *config, const char *source, char *message,
                      size_t message_len)
{
    unsigned char *data = NULL;
    size_t length = 0;
    size_t bad_offset = 0;
    const char *name = STDIN_NAME;
    ic_chars text;
    ic_status status;

    if (strcmp(source, "-") == 0) {
        if (!read_stream(stdin, STDIN_NAME, &data, &length, message, message_len)) {
            fprintf(stderr, "Error: %s\n", message);
            return EXIT_INPUT;
        }
    } else {
        char label[IC_ERROR_LEN];
        FILE *stream;
        name = source;
        stream = fopen(source, "rb");
        if (stream == NULL) {
            fprintf(stderr, "Error: cannot read '%s': %s\n", source, strerror(errno));
            return EXIT_INPUT;
        }
        snprintf(label, sizeof label, "'%s'", source);
        if (!read_stream(stream, label, &data, &length, message, message_len)) {
            fclose(stream);
            fprintf(stderr, "Error: %s\n", message);
            return EXIT_INPUT;
        }
        fclose(stream);
    }

    status = ic_chars_decode(data, length, &text, &bad_offset);
    if (status != IC_OK) {
        if (status == IC_ERR_NO_MEMORY) {
            fprintf(stderr, "Error: out of memory while reading '%s'.\n", name);
        } else {
            fprintf(stderr, "Error: '%s' is not valid UTF-8 (byte offset %zu).\n", name,
                    bad_offset);
        }
        free(data);
        return EXIT_INPUT;
    }
    free(data);

    status = ic_config_read(config, name, &text, message, message_len);
    ic_chars_free(&text);
    if (status != IC_OK) {
        if (status == IC_ERR_NO_MEMORY) {
            fprintf(stderr, "Error: out of memory while parsing '%s'.\n", name);
        } else {
            fprintf(stderr, "Error: %s\n", message);
        }
        return EXIT_INPUT;
    }
    return EXIT_OK;
}

int main(int argc, char **argv)
{
    cli_options options;
    char message[IC_ERROR_LEN];
    ic_config config;
    ic_summary summary;
    ic_buffer report;
    ic_status status;
    size_t index;
    int result;

    if (!parse_args(argc, argv, &options, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        fprintf(stderr, "Try 'iniconf --help' for more information.\n");
        free(options.overrides);
        return EXIT_USAGE;
    }

    if (options.want_help) {
        fputs(USAGE, stdout);
        free(options.overrides);
        return EXIT_OK;
    }

    ic_config_init(&config);
    ic_buffer_init(&report);

    result = read_layer(&config, options.source, message, sizeof message);
    for (index = 0; result == EXIT_OK && index < options.override_count; index++) {
        result = read_layer(&config, options.overrides[index], message, sizeof message);
    }
    if (result != EXIT_OK) {
        ic_config_free(&config);
        free(options.overrides);
        return result;
    }

    if (options.query != NULL) {
        const ic_value *value = NULL;

        status = ic_query_resolve(&config, options.query, &value, message, sizeof message);
        if (status == IC_ERR_QUERY_LOOKUP) {
            fprintf(stderr, "Error: %s\n", message);
            ic_config_free(&config);
            free(options.overrides);
            return EXIT_USAGE;
        }
        if (status != IC_OK) {
            fprintf(stderr, "Error: out of memory while evaluating the query.\n");
            ic_config_free(&config);
            free(options.overrides);
            return EXIT_INPUT;
        }
        status = ic_render_value(value, options.as_json, &report);
    } else {
        status = ic_summarize(&config, &summary);
        if (status == IC_OK) {
            status = options.as_json ? ic_render_summary_json(&config, &summary, &report)
                                     : ic_render_summary_text(&config, &summary, &report);
            ic_summary_free(&summary);
        }
    }

    if (status != IC_OK) {
        fprintf(stderr, "Error: out of memory while rendering the report.\n");
        ic_buffer_free(&report);
        ic_config_free(&config);
        free(options.overrides);
        return EXIT_INPUT;
    }

    if (report.length > 0) {
        fwrite(report.data, 1, report.length, stdout);
    }

    ic_buffer_free(&report);
    ic_config_free(&config);
    free(options.overrides);
    return EXIT_OK;
}
