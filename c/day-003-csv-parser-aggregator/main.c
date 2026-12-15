/*
 * Day 3 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a single "-" means standard input.
 *
 * Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.
 */
#include "csvagg.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_USAGE 2
#define EXIT_INPUT 3

#define STDIN_NAME "<stdin>"

static const char USAGE[] =
    "Usage: csvagg [options] [FILE]\n"
    "\n"
    "Parse a CSV file or standard input and profile its columns: the type of each\n"
    "column, how many values it has, how many are empty and how many are distinct —\n"
    "and with --stats its minimum, maximum, sum and mean.\n"
    "\n"
    "Reads standard input when FILE is omitted or is '-'. The first record is the\n"
    "header, and every other record must have the same number of fields.\n"
    "\n"
    "Options:\n"
    "  -d, --delimiter C  field delimiter: one character, or one of tab, comma,\n"
    "                     semicolon, pipe (default: ,)\n"
    "  -s, --stats        add numeric aggregates (min, max, sum, mean)\n"
    "      --json         print the report as JSON\n"
    "  -h, --help         show this help and exit\n"
    "\n"
    "Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.\n";

/* A parsed command line. */
typedef struct {
    const char *source;
    uint32_t delimiter;
    bool include_stats;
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
    options->delimiter = ',';
    options->include_stats = false;
    options->as_json = false;
    options->want_help = false;

    while (index < argc) {
        const char *argument = argv[index++];

        if (strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0) {
            options->want_help = true;
        } else if (strcmp(argument, "-s") == 0 || strcmp(argument, "--stats") == 0) {
            options->include_stats = true;
        } else if (strcmp(argument, "--json") == 0) {
            options->as_json = true;
        } else if (strcmp(argument, "-d") == 0 || strcmp(argument, "--delimiter") == 0) {
            if (index >= argc) {
                snprintf(message, message_len, "option '%s' requires a value.", argument);
                return false;
            }
            if (!ca_parse_delimiter(argv[index++], &options->delimiter, message, message_len)) {
                return false;
            }
        } else if (strncmp(argument, "--delimiter=", 12) == 0) {
            if (!ca_parse_delimiter(argument + 12, &options->delimiter, message, message_len)) {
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
    char message[CA_ERROR_LEN];
    unsigned char *data = NULL;
    size_t length = 0;
    size_t bad_offset = 0;
    const char *name = STDIN_NAME;
    ca_text text;
    ca_table table;
    ca_profile profile;
    ca_buffer report;
    ca_status status;

    if (!parse_args(argc, argv, &options, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        fprintf(stderr, "Try 'csvagg --help' for more information.\n");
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
        char label[CA_ERROR_LEN];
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

    if (ca_text_decode(data, length, &text, &bad_offset) != CA_OK) {
        fprintf(stderr, "Error: '%s' is not valid UTF-8 (byte offset %zu).\n", name, bad_offset);
        free(data);
        return EXIT_INPUT;
    }
    free(data);

    status = ca_csv_parse(&text, options.delimiter, &table, message, sizeof message);
    if (status != CA_OK) {
        if (status == CA_ERR_NO_MEMORY) {
            fprintf(stderr, "Error: out of memory while parsing '%s'.\n", name);
        } else {
            fprintf(stderr, "Error: %s\n", message);
        }
        ca_text_free(&text);
        return EXIT_INPUT;
    }
    ca_text_free(&text);

    status = ca_profile_table(&table, name, options.delimiter, options.include_stats, &profile,
                              message, sizeof message);
    if (status != CA_OK) {
        if (status == CA_ERR_NO_MEMORY) {
            fprintf(stderr, "Error: out of memory while profiling '%s'.\n", name);
        } else {
            fprintf(stderr, "Error: %s\n", message);
        }
        ca_table_free(&table);
        return EXIT_INPUT;
    }

    ca_buffer_init(&report);
    status = options.as_json ? ca_render_json(&profile, &report)
                             : ca_render_text(&profile, &report);
    if (status != CA_OK) {
        fprintf(stderr, "Error: out of memory while rendering the report.\n");
        ca_buffer_free(&report);
        ca_profile_free(&profile);
        ca_table_free(&table);
        return EXIT_INPUT;
    }

    fwrite(report.data, 1, report.length, stdout);

    ca_buffer_free(&report);
    ca_profile_free(&profile);
    ca_table_free(&table);
    return EXIT_OK;
}
