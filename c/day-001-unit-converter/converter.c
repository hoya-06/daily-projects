#include "converter.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_NAME_LEN 64

/* ------------------------------------------------------------------------- */
/* Tables                                                                    */
/* ------------------------------------------------------------------------- */

static const conv_unit UNIT_TABLE[] = {
    /* Length — base unit: metre */
    {"mm", "length", 0.001, 0.0},
    {"cm", "length", 0.01, 0.0},
    {"m", "length", 1.0, 0.0},
    {"km", "length", 1000.0, 0.0},
    {"in", "length", 0.0254, 0.0},
    {"ft", "length", 0.3048, 0.0},
    {"yd", "length", 0.9144, 0.0},
    {"mi", "length", 1609.344, 0.0},

    /* Mass — base unit: kilogram */
    {"mg", "mass", 1e-6, 0.0},
    {"g", "mass", 1e-3, 0.0},
    {"kg", "mass", 1.0, 0.0},
    {"t", "mass", 1000.0, 0.0},
    {"oz", "mass", 0.028349523125, 0.0},
    {"lb", "mass", 0.45359237, 0.0},

    /* Temperature — base unit: kelvin */
    {"k", "temperature", 1.0, 0.0},
    {"c", "temperature", 1.0, 273.15},
    {"f", "temperature", 5.0 / 9.0, 255.37222222222223},

    /* Volume — base unit: litre */
    {"ml", "volume", 0.001, 0.0},
    {"l", "volume", 1.0, 0.0},
    {"gal", "volume", 3.785411784, 0.0},
    {"cup", "volume", 0.2365882365, 0.0},
};

#define UNIT_COUNT (sizeof(UNIT_TABLE) / sizeof(UNIT_TABLE[0]))

static const char *const CATEGORIES[] = {"length", "mass", "temperature", "volume"};

#define CATEGORY_COUNT (sizeof(CATEGORIES) / sizeof(CATEGORIES[0]))

/* Friendly spellings accepted in addition to the symbols above. */
static const struct {
    const char *alias;
    const char *symbol;
} ALIAS_TABLE[] = {
    {"millimeter", "mm"},  {"millimetre", "mm"}, {"centimeter", "cm"},
    {"centimetre", "cm"},  {"meter", "m"},       {"metre", "m"},
    {"kilometer", "km"},   {"kilometre", "km"},  {"inch", "in"},
    {"foot", "ft"},        {"feet", "ft"},       {"yard", "yd"},
    {"mile", "mi"},        {"milligram", "mg"},  {"gram", "g"},
    {"kilogram", "kg"},    {"tonne", "t"},       {"ton", "t"},
    {"ounce", "oz"},       {"pound", "lb"},      {"kelvin", "k"},
    {"celsius", "c"},      {"centigrade", "c"},  {"fahrenheit", "f"},
    {"milliliter", "ml"},  {"millilitre", "ml"}, {"liter", "l"},
    {"litre", "l"},        {"gallon", "gal"},
};

#define ALIAS_COUNT (sizeof(ALIAS_TABLE) / sizeof(ALIAS_TABLE[0]))

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static void set_error(char *err, size_t err_len, const char *format, ...)
{
    va_list args;

    if (err == NULL || err_len == 0) {
        return;
    }
    va_start(args, format);
    vsnprintf(err, err_len, format, args);
    va_end(args);
}

static void trim_copy(const char *src, char *dst, size_t dst_len)
{
    size_t begin = 0;
    size_t end;
    size_t length;

    while (src[begin] != '\0' && isspace((unsigned char)src[begin])) {
        begin++;
    }
    end = strlen(src);
    while (end > begin && isspace((unsigned char)src[end - 1])) {
        end--;
    }
    length = end - begin;
    if (length >= dst_len) {
        length = dst_len - 1;
    }
    memcpy(dst, src + begin, length);
    dst[length] = '\0';
}

static void lower_copy(const char *src, char *dst, size_t dst_len)
{
    size_t i;

    for (i = 0; src[i] != '\0' && i + 1 < dst_len; i++) {
        dst[i] = (char)tolower((unsigned char)src[i]);
    }
    dst[i] = '\0';
}

static const char *lookup_alias(const char *name)
{
    size_t i;

    for (i = 0; i < ALIAS_COUNT; i++) {
        if (strcmp(ALIAS_TABLE[i].alias, name) == 0) {
            return ALIAS_TABLE[i].symbol;
        }
    }
    return NULL;
}

/* Accepts: [+-]? ( digits [. digits?] | . digits ) ( [eE][+-]? digits )? */
static int is_decimal_number(const char *text)
{
    size_t i = 0;
    int digits = 0;

    if (text[i] == '+' || text[i] == '-') {
        i++;
    }
    while (isdigit((unsigned char)text[i])) {
        i++;
        digits++;
    }
    if (text[i] == '.') {
        i++;
        while (isdigit((unsigned char)text[i])) {
            i++;
            digits++;
        }
    }
    if (digits == 0) {
        return 0;
    }
    if (text[i] == 'e' || text[i] == 'E') {
        int exponent_digits = 0;

        i++;
        if (text[i] == '+' || text[i] == '-') {
            i++;
        }
        while (isdigit((unsigned char)text[i])) {
            i++;
            exponent_digits++;
        }
        if (exponent_digits == 0) {
            return 0;
        }
    }
    return text[i] == '\0';
}

static const conv_unit *find_symbol(const char *symbol)
{
    size_t i;

    for (i = 0; i < UNIT_COUNT; i++) {
        if (strcmp(UNIT_TABLE[i].symbol, symbol) == 0) {
            return &UNIT_TABLE[i];
        }
    }
    return NULL;
}

static void describe_known_units(char *buf, size_t len)
{
    const char *symbols[UNIT_COUNT];
    size_t sorted[UNIT_COUNT];
    size_t i;
    size_t written = 0;

    for (i = 0; i < UNIT_COUNT; i++) {
        symbols[i] = UNIT_TABLE[i].symbol;
    }
    /* Selection sort: the table is tiny, and this keeps the code obvious. */
    for (i = 0; i < UNIT_COUNT; i++) {
        sorted[i] = i;
    }
    for (i = 0; i < UNIT_COUNT; i++) {
        size_t best = i;
        size_t j;

        for (j = i + 1; j < UNIT_COUNT; j++) {
            if (strcmp(symbols[sorted[j]], symbols[sorted[best]]) < 0) {
                best = j;
            }
        }
        if (best != i) {
            size_t swap = sorted[i];
            sorted[i] = sorted[best];
            sorted[best] = swap;
        }
    }

    if (len == 0) {
        return;
    }
    buf[0] = '\0';
    for (i = 0; i < UNIT_COUNT && written + 1 < len; i++) {
        int n = snprintf(buf + written, len - written, "%s%s",
                         (i == 0) ? "" : ", ", symbols[sorted[i]]);
        if (n < 0) {
            break;
        }
        written += (size_t)n;
    }
}

/* ------------------------------------------------------------------------- */
/* Public API                                                                */
/* ------------------------------------------------------------------------- */

size_t conv_unit_total(void)
{
    return UNIT_COUNT;
}

const conv_unit *conv_unit_at(size_t index)
{
    return (index < UNIT_COUNT) ? &UNIT_TABLE[index] : NULL;
}

const char *const *conv_categories(size_t *count)
{
    if (count != NULL) {
        *count = CATEGORY_COUNT;
    }
    return CATEGORIES;
}

conv_status conv_normalize_unit(const char *name, char *out, size_t out_len,
                                char *err, size_t err_len)
{
    char trimmed[MAX_NAME_LEN];
    char lowered[MAX_NAME_LEN];
    const char *symbol;
    size_t length;

    if (name == NULL) {
        set_error(err, err_len, "Unit must be given as text.");
        return CONV_ERR_ARGUMENT;
    }
    if (out == NULL || out_len == 0) {
        set_error(err, err_len, "No buffer for the normalized unit.");
        return CONV_ERR_ARGUMENT;
    }
    if (strlen(name) >= MAX_NAME_LEN) {
        set_error(err, err_len, "Unit name is too long.");
        return CONV_ERR_ARGUMENT;
    }

    trim_copy(name, trimmed, sizeof trimmed);
    if (trimmed[0] == '\0') {
        set_error(err, err_len, "Unit name is empty.");
        return CONV_ERR_ARGUMENT;
    }
    lower_copy(trimmed, lowered, sizeof lowered);

    symbol = lookup_alias(lowered);
    length = strlen(lowered);
    if (symbol == NULL && length > 1 && lowered[length - 1] == 's') {
        lowered[length - 1] = '\0';
        symbol = lookup_alias(lowered);
        length--;
    }
    if (symbol == NULL) {
        symbol = lowered;
    }
    if (strlen(symbol) + 1 > out_len) {
        set_error(err, err_len, "Unit symbol is too long for the buffer.");
        return CONV_ERR_BUFFER;
    }
    memcpy(out, symbol, strlen(symbol) + 1);
    return CONV_OK;
}

const conv_unit *conv_find_unit(const char *name)
{
    char symbol[CONV_SYMBOL_LEN];

    if (name == NULL) {
        return NULL;
    }
    if (conv_normalize_unit(name, symbol, sizeof symbol, NULL, 0) != CONV_OK) {
        return NULL;
    }
    return find_symbol(symbol);
}

size_t conv_units_for_category(const char *category, const conv_unit **out, size_t max)
{
    size_t i;
    size_t count = 0;

    if (category == NULL || out == NULL) {
        return 0;
    }
    for (i = 0; i < UNIT_COUNT && count < max; i++) {
        if (strcmp(UNIT_TABLE[i].category, category) == 0) {
            size_t insert = count;

            while (insert > 0 && strcmp(out[insert - 1]->symbol, UNIT_TABLE[i].symbol) > 0) {
                out[insert] = out[insert - 1];
                insert--;
            }
            out[insert] = &UNIT_TABLE[i];
            count++;
        }
    }
    return count;
}

conv_status conv_parse_value(const char *text, double *out, char *err, size_t err_len)
{
    char trimmed[MAX_NAME_LEN];
    char *end = NULL;
    double value;

    if (text == NULL || out == NULL) {
        set_error(err, err_len, "Value must be given as text.");
        return CONV_ERR_ARGUMENT;
    }
    trim_copy(text, trimmed, sizeof trimmed);
    if (trimmed[0] == '\0') {
        set_error(err, err_len, "Value is empty.");
        return CONV_ERR_VALUE;
    }
    if (!is_decimal_number(trimmed)) {
        set_error(err, err_len, "'%s' is not a number.", trimmed);
        return CONV_ERR_VALUE;
    }

    value = strtod(trimmed, &end);
    if (end == trimmed || *end != '\0') {
        set_error(err, err_len, "'%s' is not a number.", trimmed);
        return CONV_ERR_VALUE;
    }
    if (!isfinite(value)) {
        set_error(err, err_len, "Value must be a finite number.");
        return CONV_ERR_VALUE;
    }
    *out = value;
    return CONV_OK;
}

conv_status conv_convert(double value, const char *from_unit, const char *to_unit,
                         double *out, char *err, size_t err_len)
{
    const conv_unit *from;
    const conv_unit *to;
    double base;

    if (out == NULL) {
        set_error(err, err_len, "No place to put the result.");
        return CONV_ERR_ARGUMENT;
    }
    if (!isfinite(value)) {
        set_error(err, err_len, "Value must be a finite number.");
        return CONV_ERR_VALUE;
    }

    from = conv_find_unit(from_unit);
    if (from == NULL) {
        char known[CONV_ERROR_LEN];

        describe_known_units(known, sizeof known);
        set_error(err, err_len, "Unknown unit '%s'. Known units: %s.",
                  (from_unit == NULL) ? "" : from_unit, known);
        return CONV_ERR_UNKNOWN_UNIT;
    }
    to = conv_find_unit(to_unit);
    if (to == NULL) {
        char known[CONV_ERROR_LEN];

        describe_known_units(known, sizeof known);
        set_error(err, err_len, "Unknown unit '%s'. Known units: %s.",
                  (to_unit == NULL) ? "" : to_unit, known);
        return CONV_ERR_UNKNOWN_UNIT;
    }
    if (strcmp(from->category, to->category) != 0) {
        set_error(err, err_len, "Cannot convert %s (%s) to %s (%s).",
                  from->symbol, from->category, to->symbol, to->category);
        return CONV_ERR_CATEGORY;
    }

    base = value * from->factor + from->offset;
    if (strcmp(from->category, "temperature") == 0 && base < 0.0) {
        set_error(err, err_len, "Temperature is below absolute zero.");
        return CONV_ERR_ABSOLUTE_ZERO;
    }
    *out = (base - to->offset) / to->factor;
    return CONV_OK;
}

conv_status conv_format_value(double value, int precision, char *out, size_t out_len)
{
    int written;

    if (out == NULL || out_len == 0) {
        return CONV_ERR_ARGUMENT;
    }
    if (precision < 1) {
        return CONV_ERR_ARGUMENT;
    }
    written = snprintf(out, out_len, "%.*g", precision, value);
    if (written < 0) {
        return CONV_ERR_BUFFER;
    }
    if ((size_t)written >= out_len) {
        return CONV_ERR_BUFFER;
    }
    if (strcmp(out, "-0") == 0) {
        snprintf(out, out_len, "0");
    }
    return CONV_OK;
}

conv_status conv_convert_text(const char *value_text, const char *from_unit,
                              const char *to_unit, int precision, char *out,
                              size_t out_len, char *err, size_t err_len)
{
    char from[CONV_SYMBOL_LEN];
    char to[CONV_SYMBOL_LEN];
    char value_text_out[64];
    char result_text[64];
    double value;
    double result;
    conv_status status;
    int written;

    status = conv_parse_value(value_text, &value, err, err_len);
    if (status != CONV_OK) {
        return status;
    }
    status = conv_convert(value, from_unit, to_unit, &result, err, err_len);
    if (status != CONV_OK) {
        return status;
    }
    status = conv_normalize_unit(from_unit, from, sizeof from, err, err_len);
    if (status != CONV_OK) {
        return status;
    }
    status = conv_normalize_unit(to_unit, to, sizeof to, err, err_len);
    if (status != CONV_OK) {
        return status;
    }
    if (conv_format_value(value, precision, value_text_out, sizeof value_text_out) != CONV_OK ||
        conv_format_value(result, precision, result_text, sizeof result_text) != CONV_OK) {
        set_error(err, err_len, "Precision must be at least 1.");
        return CONV_ERR_ARGUMENT;
    }

    written = snprintf(out, out_len, "%s %s = %s %s", value_text_out, from,
                       result_text, to);
    if (written < 0 || (size_t)written >= out_len) {
        set_error(err, err_len, "Result does not fit in the output buffer.");
        return CONV_ERR_BUFFER;
    }
    return CONV_OK;
}
