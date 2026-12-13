/*
 * Day 1 — command-line front end for the unit converter.
 *
 * Two modes:
 *   converter <value> <from_unit> <to_unit>   one-shot conversion
 *   converter                                 interactive loop
 *
 * All validation lives in converter.c; this file only parses arguments,
 * prints results, and turns errors into a non-zero exit status.
 */
#include "converter.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_CONVERSION_ERROR 2
#define MAX_LINE_LEN 256
#define MAX_UNITS_PER_CATEGORY 32

static void print_usage(FILE *stream);
static int print_units(const char *category);
static int interactive(int precision);
static int parse_precision(const char *text, int *out);
static int looks_like_option(const char *arg);
static char *trim_in_place(char *text);
static int equals_ignore_case(const char *left, const char *right);

int main(int argc, char **argv)
{
    const char *positional[3] = {NULL, NULL, NULL};
    const char *list_category = NULL;
    int list_requested = 0;
    int positional_count = 0;
    int precision = 6;
    int i;

    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(stdout);
            return 0;
        } else if (strcmp(arg, "-p") == 0 || strcmp(arg, "--precision") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: option %s requires a value.\n", arg);
                return EXIT_CONVERSION_ERROR;
            }
            if (!parse_precision(argv[++i], &precision)) {
                fprintf(stderr, "Error: precision must be a whole number of at least 1.\n");
                return EXIT_CONVERSION_ERROR;
            }
        } else if (strcmp(arg, "--list") == 0) {
            list_requested = 1;
            /* An optional category may follow: --list temperature */
            if (i + 1 < argc && !looks_like_option(argv[i + 1])) {
                list_category = argv[++i];
            }
        } else if (strncmp(arg, "--list=", 7) == 0) {
            list_requested = 1;
            list_category = arg + 7;
        } else if (looks_like_option(arg)) {
            fprintf(stderr, "Error: unknown option '%s'.\n", arg);
            print_usage(stderr);
            return EXIT_CONVERSION_ERROR;
        } else {
            if (positional_count < 3) {
                positional[positional_count] = arg;
            }
            positional_count++;
        }
    }

    if (list_requested) {
        return print_units(list_category);
    }
    if (positional_count == 0) {
        return interactive(precision);
    }
    if (positional_count != 3) {
        fprintf(stderr,
                "Error: expected <value> <from_unit> <to_unit>, got %d argument(s).\n",
                positional_count);
        print_usage(stderr);
        return EXIT_CONVERSION_ERROR;
    }

    {
        char result[CONV_ERROR_LEN];
        char err[CONV_ERROR_LEN];

        if (conv_convert_text(positional[0], positional[1], positional[2], precision,
                              result, sizeof result, err, sizeof err) != CONV_OK) {
            fprintf(stderr, "Error: %s\n", err);
            return EXIT_CONVERSION_ERROR;
        }
        printf("%s\n", result);
    }
    return 0;
}

/* A negative number is a value, not an option: "-40 c f". */
static int looks_like_option(const char *arg)
{
    if (arg[0] != '-') {
        return 0;
    }
    return !(isdigit((unsigned char)arg[1]) || arg[1] == '.');
}

static int parse_precision(const char *text, int *out)
{
    char *end = NULL;
    long value;

    if (text == NULL || *text == '\0') {
        return 0;
    }
    value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < 1 || value > 17) {
        return 0;
    }
    *out = (int)value;
    return 1;
}

static char *trim_in_place(char *text)
{
    char *start = text;
    size_t length;

    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }
    length = strlen(start);
    while (length > 0 && isspace((unsigned char)start[length - 1])) {
        length--;
    }
    start[length] = '\0';
    return start;
}

static int equals_ignore_case(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        if (tolower((unsigned char)*left) != tolower((unsigned char)*right)) {
            return 0;
        }
        left++;
        right++;
    }
    return *left == '\0' && *right == '\0';
}

static void print_category(const char *category)
{
    const conv_unit *units[MAX_UNITS_PER_CATEGORY];
    size_t count = conv_units_for_category(category, units, MAX_UNITS_PER_CATEGORY);
    size_t i;

    printf("%s:", category);
    for (i = 0; i < count; i++) {
        printf("%s%s", (i == 0) ? " " : ", ", units[i]->symbol);
    }
    printf("\n");
}

static int print_units(const char *category)
{
    size_t category_count = 0;
    const char *const *categories = conv_categories(&category_count);
    char wanted[64];
    size_t i;

    if (category == NULL) {
        for (i = 0; i < category_count; i++) {
            print_category(categories[i]);
        }
        return 0;
    }

    snprintf(wanted, sizeof wanted, "%s", category);
    trim_in_place(wanted);
    for (i = 0; i < category_count; i++) {
        if (equals_ignore_case(wanted, categories[i])) {
            print_category(categories[i]);
            return 0;
        }
    }

    fprintf(stderr, "Error: Unknown category '%s'. Known categories: ", category);
    for (i = 0; i < category_count; i++) {
        fprintf(stderr, "%s%s", (i == 0) ? "" : ", ", categories[i]);
    }
    fprintf(stderr, ".\n");
    return EXIT_CONVERSION_ERROR;
}

static int interactive(int precision)
{
    char line[MAX_LINE_LEN];

    printf("Unit converter - type e.g. '10 km mi', blank line or 'quit' to exit.\n");
    printf("Type 'list' for the supported units.\n\n");

    for (;;) {
        char *text;
        char *tokens[4];
        int token_count = 0;
        char *token;

        printf("> ");
        fflush(stdout);
        if (fgets(line, sizeof line, stdin) == NULL) {
            printf("\n");
            return 0;
        }
        line[strcspn(line, "\n")] = '\0';
        text = trim_in_place(line);
        if (*text == '\0' || equals_ignore_case(text, "quit") ||
            equals_ignore_case(text, "exit") || equals_ignore_case(text, "q")) {
            return 0;
        }
        if (equals_ignore_case(text, "list")) {
            size_t category_count = 0;
            const char *const *categories = conv_categories(&category_count);
            size_t i;

            for (i = 0; i < category_count; i++) {
                print_category(categories[i]);
            }
            continue;
        }

        for (token = strtok(text, " \t"); token != NULL; token = strtok(NULL, " \t")) {
            if (token_count < 4) {
                tokens[token_count] = token;
            }
            token_count++;
        }
        if (token_count != 3) {
            fprintf(stderr, "Expected: <value> <from_unit> <to_unit>\n");
            continue;
        }

        {
            char result[CONV_ERROR_LEN];
            char err[CONV_ERROR_LEN];

            if (conv_convert_text(tokens[0], tokens[1], tokens[2], precision,
                                  result, sizeof result, err, sizeof err) != CONV_OK) {
                fprintf(stderr, "Error: %s\n", err);
                continue;
            }
            printf("%s\n", result);
        }
    }
}

static void print_usage(FILE *stream)
{
    fprintf(stream, "Usage: converter [options] <value> <from_unit> <to_unit>\n");
    fprintf(stream, "\n");
    fprintf(stream, "Convert between units of length, mass, temperature and volume.\n");
    fprintf(stream, "Start with no arguments to enter interactive mode.\n");
    fprintf(stream, "\n");
    fprintf(stream, "Options:\n");
    fprintf(stream, "  --list [category]   list supported units (all categories by default)\n");
    fprintf(stream, "  -p, --precision N   significant digits to print (default: 6)\n");
    fprintf(stream, "  -h, --help          show this help\n");
    fprintf(stream, "\n");
    fprintf(stream, "Examples:\n");
    fprintf(stream, "  converter 10 km mi\n");
    fprintf(stream, "  converter -40 c f\n");
    fprintf(stream, "  converter --list temperature\n");
    fprintf(stream, "  converter 2.5 kg lb -p 3\n");
}
