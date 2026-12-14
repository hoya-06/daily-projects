/*
 * Day 2 — command-line front end.
 *
 * The parser is hand-written to match the Python and Java versions token for
 * token: options may appear before or after the file, "--" ends option parsing,
 * and a single "-" means standard input.
 *
 * Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.
 */
#include "textstats.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_OK 0
#define EXIT_USAGE 2
#define EXIT_INPUT 3

#define DEFAULT_TOP 10

#define STDIN_NAME "<stdin>"

static const char USAGE[] =
    "Usage: textstats [options] [FILE]\n"
    "\n"
    "Count lines, words, characters, bytes and sentences in a UTF-8 text file or on\n"
    "standard input, and list its most frequent words.\n"
    "\n"
    "Reads standard input when FILE is omitted or is '-'.\n"
    "\n"
    "Options:\n"
    "  -n, --top N        how many words to list (default: 10)\n"
    "  -i, --ignore-case  count words case-insensitively\n"
    "      --json         print the report as JSON\n"
    "  -h, --help         show this help and exit\n"
    "\n"
    "Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.\n";

/* A parsed command line. */
typedef struct {
    const char *source;
    size_t top;
    bool ignore_case;
    bool as_json;
    bool want_help;
} cli_options;

static void set_message(char *message, size_t message_len, const char *text)
{
    if (message_len > 0) {
        snprintf(message, message_len, "%s", text);
    }
}

static bool is_digits(const char *text)
{
    if (*text == '\0') {
        return false;
    }
    for (; *text != '\0'; text++) {
        if (*text < '0' || *text > '9') {
            return false;
        }
    }
    return true;
}

/* Parses the value of --top. A number too large to matter means "all of them". */
static bool parse_top(const char *raw, size_t *top, char *message, size_t message_len)
{
    char *end = NULL;
    unsigned long long value;

    if (!is_digits(raw)) {
        snprintf(message, message_len, "'%s' is not a positive whole number.", raw);
        return false;
    }

    errno = 0;
    value = strtoull(raw, &end, 10);
    if (errno == ERANGE || end == raw) {
        *top = SIZE_MAX;
        return true;
    }
    if (value < 1) {
        set_message(message, message_len, "--top must be at least 1.");
        return false;
    }
    *top = value > (unsigned long long)SIZE_MAX ? SIZE_MAX : (size_t)value;
    return true;
}

static bool parse_args(int argc, char **argv, cli_options *options, char *message,
                       size_t message_len)
{
    options->source = "-";
    options->top = DEFAULT_TOP;
    options->ignore_case = false;
    options->as_json = false;
    options->want_help = false;

    {
        const char *positional[2] = {NULL, NULL};
        size_t positional_count = 0;
        int index = 1;

        while (index < argc) {
            const char *argument = argv[index++];

            if (strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0) {
                options->want_help = true;
            } else if (strcmp(argument, "--json") == 0) {
                options->as_json = true;
            } else if (strcmp(argument, "-i") == 0 || strcmp(argument, "--ignore-case") == 0) {
                options->ignore_case = true;
            } else if (strcmp(argument, "-n") == 0 || strcmp(argument, "--top") == 0) {
                if (index >= argc) {
                    snprintf(message, message_len, "option '%s' requires a value.", argument);
                    return false;
                }
                if (!parse_top(argv[index++], &options->top, message, message_len)) {
                    return false;
                }
            } else if (strncmp(argument, "--top=", 6) == 0) {
                if (!parse_top(argument + 6, &options->top, message, message_len)) {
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
    }

    return true;
}

/* Reads all of @p stream into a freshly allocated buffer. @p label is how the
 * input is named in an error message, quotes included. */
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
    char message[TS_ERROR_LEN];
    unsigned char *data = NULL;
    size_t length = 0;
    size_t bad_offset = 0;
    const char *name = STDIN_NAME;
    ts_text text;
    ts_analysis analysis;
    ts_buffer report;

    if (!parse_args(argc, argv, &options, message, sizeof message)) {
        fprintf(stderr, "Error: %s\n", message);
        fprintf(stderr, "Try 'textstats --help' for more information.\n");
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
        char label[TS_ERROR_LEN];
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

    if (ts_text_decode(data, length, &text, &bad_offset) != TS_OK) {
        fprintf(stderr, "Error: '%s' is not valid UTF-8 (byte offset %zu).\n", name,
                bad_offset);
        free(data);
        return EXIT_INPUT;
    }
    free(data);

    if (ts_analyze(name, &text, options.top, options.ignore_case, &analysis) != TS_OK) {
        fprintf(stderr, "Error: out of memory while analysing '%s'.\n", name);
        ts_text_free(&text);
        return EXIT_INPUT;
    }

    ts_buffer_init(&report);
    {
        ts_status status = options.as_json ? ts_render_json(&analysis, &report)
                                           : ts_render_text(&analysis, &report);
        if (status != TS_OK) {
            fprintf(stderr, "Error: out of memory while rendering the report.\n");
            ts_buffer_free(&report);
            ts_analysis_free(&analysis);
            ts_text_free(&text);
            return EXIT_INPUT;
        }
    }

    fwrite(report.data, 1, report.length, stdout);

    ts_buffer_free(&report);
    ts_analysis_free(&analysis);
    ts_text_free(&text);
    return EXIT_OK;
}
