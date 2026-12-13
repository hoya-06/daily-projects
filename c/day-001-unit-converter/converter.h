/*
 * Day 1 — unit converter core.
 *
 * Every unit is described by its linear relation to the base unit of its
 * category:
 *
 *     base = value * factor + offset
 *
 * That single formula covers plain scaling (length, mass, volume) and the
 * shifted temperature scales, so the conversion path has no special cases.
 *
 * The functions here never print: results go into caller-supplied buffers and
 * failures into an error message, which keeps the core testable and lets
 * main.c own all console I/O.
 */
#ifndef UNIT_CONVERTER_H
#define UNIT_CONVERTER_H

#include <stddef.h>

/** Recommended size for caller error buffers. */
#define CONV_ERROR_LEN 256

/** Longest canonical unit symbol produced by this converter ("cup", "gal"). */
#define CONV_SYMBOL_LEN 8

/** Status codes returned by the conversion functions. */
typedef enum {
    CONV_OK = 0,
    CONV_ERR_ARGUMENT,      /* NULL or empty argument */
    CONV_ERR_VALUE,         /* the number could not be parsed */
    CONV_ERR_UNKNOWN_UNIT,  /* the unit is not in the table */
    CONV_ERR_CATEGORY,      /* the two units measure different things */
    CONV_ERR_ABSOLUTE_ZERO, /* a temperature below 0 K */
    CONV_ERR_BUFFER         /* the caller's output buffer is too small */
} conv_status;

/** One unit: its canonical symbol, category and relation to the base unit. */
typedef struct {
    const char *symbol;
    const char *category;
    double factor;
    double offset;
} conv_unit;

/** Number of units in the table. */
size_t conv_unit_total(void);

/** Unit at {@code index} in table order, or NULL when out of range. */
const conv_unit *conv_unit_at(size_t index);

/**
 * Writes the canonical symbol for {@code name} into {@code out}:
 * surrounding spaces and case are ignored, friendly names and their plurals
 * are mapped to the symbol ("Kilometers" -> "km").
 *
 * @return CONV_OK, CONV_ERR_ARGUMENT or CONV_ERR_BUFFER
 */
conv_status conv_normalize_unit(const char *name, char *out, size_t out_len,
                                char *err, size_t err_len);

/** Unit described by {@code name} (symbol or friendly name), or NULL. */
const conv_unit *conv_find_unit(const char *name);

/**
 * Fills {@code out} with the units of {@code category}, sorted by symbol.
 *
 * @return the number of units written, or 0 when the category is unknown
 */
size_t conv_units_for_category(const char *category, const conv_unit **out, size_t max);

/** Known category labels, in display order. */
const char *const *conv_categories(size_t *count);

/**
 * Parses a decimal number (optionally in scientific notation) from text.
 * NaN, infinities, hex floats and type suffixes are rejected.
 */
conv_status conv_parse_value(const char *text, double *out, char *err, size_t err_len);

/**
 * Converts {@code value} from one unit to another of the same category.
 *
 * @return CONV_OK with the result in {@code *out}, or an error status with a
 *         human-readable message in {@code err}
 */
conv_status conv_convert(double value, const char *from_unit, const char *to_unit,
                         double *out, char *err, size_t err_len);

/** Formats {@code value} with {@code precision} significant digits. */
conv_status conv_format_value(double value, int precision, char *out, size_t out_len);

/**
 * Parses, converts and formats in one step, e.g. "10 km = 6.21371 mi".
 */
conv_status conv_convert_text(const char *value_text, const char *from_unit,
                              const char *to_unit, int precision, char *out,
                              size_t out_len, char *err, size_t err_len);

#endif /* UNIT_CONVERTER_H */
