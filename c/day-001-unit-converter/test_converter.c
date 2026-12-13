/*
 * Day 1 — tests for the unit converter.
 *
 * Dependency-free on purpose: a tiny assertion harness keeps the project
 * buildable with nothing but a C compiler. Build and run with `make test`;
 * the process exits with status 1 if any check fails.
 */
#include "converter.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int checks_run = 0;
static int checks_failed = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        checks_run++;                                                          \
        if (!(condition)) {                                                    \
            checks_failed++;                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                      \
    } while (0)

#define CHECK_NEAR(expected, actual, epsilon)                                  \
    do {                                                                       \
        double want_ = (expected);                                             \
        double got_ = (actual);                                                \
        checks_run++;                                                          \
        if (!(fabs(want_ - got_) <= (epsilon))) {                              \
            checks_failed++;                                                   \
            fprintf(stderr, "FAIL %s:%d: expected %.12g, got %.12g\n",         \
                    __FILE__, __LINE__, want_, got_);                          \
        }                                                                      \
    } while (0)

#define CHECK_TEXT(expected, actual)                                           \
    do {                                                                       \
        const char *want_ = (expected);                                        \
        const char *got_ = (actual);                                           \
        checks_run++;                                                          \
        if (strcmp(want_, got_) != 0) {                                        \
            checks_failed++;                                                   \
            fprintf(stderr, "FAIL %s:%d: expected \"%s\", got \"%s\"\n",       \
                    __FILE__, __LINE__, want_, got_);                          \
        }                                                                      \
    } while (0)

#define CHECK_STATUS(expected, call)                                           \
    do {                                                                       \
        conv_status want_ = (expected);                                        \
        conv_status got_ = (call);                                             \
        checks_run++;                                                          \
        if (want_ != got_) {                                                   \
            checks_failed++;                                                   \
            fprintf(stderr, "FAIL %s:%d: expected status %d, got %d\n",        \
                    __FILE__, __LINE__, (int)want_, (int)got_);                \
        }                                                                      \
    } while (0)

static void test_normalize_unit(void)
{
    char symbol[CONV_SYMBOL_LEN];
    char err[CONV_ERROR_LEN];

    CHECK_STATUS(CONV_OK, conv_normalize_unit("km", symbol, sizeof symbol, err, sizeof err));
    CHECK_TEXT("km", symbol);

    CHECK_STATUS(CONV_OK, conv_normalize_unit("  KM ", symbol, sizeof symbol, err, sizeof err));
    CHECK_TEXT("km", symbol);

    CHECK_STATUS(CONV_OK, conv_normalize_unit("Kilometers", symbol, sizeof symbol, err, sizeof err));
    CHECK_TEXT("km", symbol);

    CHECK_STATUS(CONV_OK, conv_normalize_unit("pound", symbol, sizeof symbol, err, sizeof err));
    CHECK_TEXT("lb", symbol);

    CHECK_STATUS(CONV_OK, conv_normalize_unit("pounds", symbol, sizeof symbol, err, sizeof err));
    CHECK_TEXT("lb", symbol);

    CHECK_STATUS(CONV_OK, conv_normalize_unit("celsius", symbol, sizeof symbol, err, sizeof err));
    CHECK_TEXT("c", symbol);

    CHECK_STATUS(CONV_ERR_ARGUMENT,
                 conv_normalize_unit("   ", symbol, sizeof symbol, err, sizeof err));
    CHECK(strstr(err, "empty") != NULL);

    CHECK(conv_find_unit("parsec") == NULL);
    CHECK(conv_find_unit("kg") != NULL);
    CHECK_TEXT("mass", conv_find_unit("kg")->category);
}

static void test_unit_table(void)
{
    const conv_unit *units[32];
    size_t count;
    size_t categories = 0;
    const char *const *labels = conv_categories(&categories);

    CHECK(categories == 4);
    CHECK_TEXT("length", labels[0]);
    CHECK_TEXT("volume", labels[3]);
    CHECK(conv_unit_total() == 21);

    count = conv_units_for_category("temperature", units, 32);
    CHECK(count == 3);
    CHECK_TEXT("c", units[0]->symbol);
    CHECK_TEXT("f", units[1]->symbol);
    CHECK_TEXT("k", units[2]->symbol);

    count = conv_units_for_category("length", units, 32);
    CHECK(count == 8);
    CHECK_TEXT("cm", units[0]->symbol);
    CHECK_TEXT("yd", units[7]->symbol);

    CHECK(conv_units_for_category("speed", units, 32) == 0);
}

static void test_parse_value(void)
{
    double value = 0.0;
    char err[CONV_ERROR_LEN];

    CHECK_STATUS(CONV_OK, conv_parse_value("10", &value, err, sizeof err));
    CHECK_NEAR(10.0, value, 0.0);

    CHECK_STATUS(CONV_OK, conv_parse_value(" -3.5 ", &value, err, sizeof err));
    CHECK_NEAR(-3.5, value, 0.0);

    CHECK_STATUS(CONV_OK, conv_parse_value("1e3", &value, err, sizeof err));
    CHECK_NEAR(1000.0, value, 0.0);

    CHECK_STATUS(CONV_OK, conv_parse_value(".5", &value, err, sizeof err));
    CHECK_NEAR(0.5, value, 0.0);

    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("ten", &value, err, sizeof err));
    CHECK(strstr(err, "not a number") != NULL);

    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("", &value, err, sizeof err));
    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("inf", &value, err, sizeof err));
    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("nan", &value, err, sizeof err));
    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("10d", &value, err, sizeof err));
    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("0x10", &value, err, sizeof err));
    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("1e", &value, err, sizeof err));
    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("1_000", &value, err, sizeof err));

    CHECK_STATUS(CONV_ERR_VALUE, conv_parse_value("1e999", &value, err, sizeof err));
    CHECK(strstr(err, "finite") != NULL);
}

static void test_conversions(void)
{
    double result = 0.0;
    char err[CONV_ERROR_LEN];

    CHECK_STATUS(CONV_OK, conv_convert(1, "km", "m", &result, err, sizeof err));
    CHECK_NEAR(1000.0, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(250, "cm", "m", &result, err, sizeof err));
    CHECK_NEAR(2.5, result, 1e-12);

    CHECK_STATUS(CONV_OK, conv_convert(1, "mi", "ft", &result, err, sizeof err));
    CHECK_NEAR(5280.0, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(12, "in", "ft", &result, err, sizeof err));
    CHECK_NEAR(1.0, result, 1e-12);

    CHECK_STATUS(CONV_OK, conv_convert(1, "kg", "lb", &result, err, sizeof err));
    CHECK_NEAR(2.2046226218, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(1000, "g", "kg", &result, err, sizeof err));
    CHECK_NEAR(1.0, result, 1e-12);

    CHECK_STATUS(CONV_OK, conv_convert(100, "c", "f", &result, err, sizeof err));
    CHECK_NEAR(212.0, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(-40, "c", "f", &result, err, sizeof err));
    CHECK_NEAR(-40.0, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(32, "f", "c", &result, err, sizeof err));
    CHECK_NEAR(0.0, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(0, "c", "k", &result, err, sizeof err));
    CHECK_NEAR(273.15, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(300, "k", "c", &result, err, sizeof err));
    CHECK_NEAR(26.85, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(1, "l", "ml", &result, err, sizeof err));
    CHECK_NEAR(1000.0, result, 1e-9);

    CHECK_STATUS(CONV_OK, conv_convert(2, "cup", "ml", &result, err, sizeof err));
    CHECK_NEAR(473.176473, result, 1e-6);

    CHECK_STATUS(CONV_OK, conv_convert(1, "kilometer", "meter", &result, err, sizeof err));
    CHECK_NEAR(1000.0, result, 1e-9);

    CHECK_STATUS(CONV_ERR_CATEGORY, conv_convert(1, "km", "kg", &result, err, sizeof err));
    CHECK(strstr(err, "Cannot convert km (length) to kg (mass)") != NULL);

    CHECK_STATUS(CONV_ERR_UNKNOWN_UNIT, conv_convert(1, "parsec", "km", &result, err, sizeof err));
    CHECK(strstr(err, "Known units") != NULL);

    CHECK_STATUS(CONV_ERR_ABSOLUTE_ZERO, conv_convert(-300, "c", "k", &result, err, sizeof err));
    CHECK(strstr(err, "absolute zero") != NULL);

    CHECK_STATUS(CONV_ERR_VALUE, conv_convert(NAN, "m", "km", &result, err, sizeof err));
    CHECK_STATUS(CONV_ERR_VALUE, conv_convert(INFINITY, "m", "km", &result, err, sizeof err));
}

static void test_round_trip(void)
{
    size_t category_count = 0;
    const char *const *categories = conv_categories(&category_count);
    size_t c;

    for (c = 0; c < category_count; c++) {
        const conv_unit *units[32];
        size_t count = conv_units_for_category(categories[c], units, 32);
        size_t i;
        size_t j;

        for (i = 0; i < count; i++) {
            for (j = 0; j < count; j++) {
                double converted = 0.0;
                double back = 0.0;
                char err[CONV_ERROR_LEN];

                if (conv_convert(42.5, units[i]->symbol, units[j]->symbol, &converted,
                                 err, sizeof err) != CONV_OK ||
                    conv_convert(converted, units[j]->symbol, units[i]->symbol, &back,
                                 err, sizeof err) != CONV_OK) {
                    checks_run++;
                    checks_failed++;
                    fprintf(stderr, "FAIL round trip %s -> %s: %s\n",
                            units[i]->symbol, units[j]->symbol, err);
                    continue;
                }
                CHECK_NEAR(42.5, back, 1e-9);
            }
        }
    }
}

static void test_formatting(void)
{
    char text[64];

    CHECK_STATUS(CONV_OK, conv_format_value(6.213711922, 6, text, sizeof text));
    CHECK_TEXT("6.21371", text);

    CHECK_STATUS(CONV_OK, conv_format_value(212.0, 6, text, sizeof text));
    CHECK_TEXT("212", text);

    CHECK_STATUS(CONV_OK, conv_format_value(6.213711922, 3, text, sizeof text));
    CHECK_TEXT("6.21", text);

    CHECK_STATUS(CONV_OK, conv_format_value(-0.0, 3, text, sizeof text));
    CHECK_TEXT("0", text);

    CHECK_STATUS(CONV_OK, conv_format_value(0.0, 6, text, sizeof text));
    CHECK_TEXT("0", text);

    CHECK_STATUS(CONV_ERR_ARGUMENT, conv_format_value(1.0, 0, text, sizeof text));
}

static void test_convert_text(void)
{
    char out[CONV_ERROR_LEN];
    char err[CONV_ERROR_LEN];

    CHECK_STATUS(CONV_OK, conv_convert_text("100", "c", "f", 6, out, sizeof out, err, sizeof err));
    CHECK_TEXT("100 c = 212 f", out);

    CHECK_STATUS(CONV_OK, conv_convert_text("10", "km", "mi", 6, out, sizeof out, err, sizeof err));
    CHECK_TEXT("10 km = 6.21371 mi", out);

    CHECK_STATUS(CONV_OK, conv_convert_text("10", "km", "mi", 3, out, sizeof out, err, sizeof err));
    CHECK_TEXT("10 km = 6.21 mi", out);

    CHECK_STATUS(CONV_OK,
                 conv_convert_text("2.5", "kg", "lb", 4, out, sizeof out, err, sizeof err));
    CHECK_TEXT("2.5 kg = 5.512 lb", out);

    CHECK_STATUS(CONV_ERR_VALUE,
                 conv_convert_text("abc", "m", "km", 6, out, sizeof out, err, sizeof err));
    CHECK_STATUS(CONV_ERR_CATEGORY,
                 conv_convert_text("5", "kg", "km", 6, out, sizeof out, err, sizeof err));
    CHECK_STATUS(CONV_ERR_ARGUMENT,
                 conv_convert_text("5", "kg", "lb", 0, out, sizeof out, err, sizeof err));

    CHECK_STATUS(CONV_ERR_BUFFER,
                 conv_convert_text("10", "km", "mi", 6, out, 4, err, sizeof err));
}

int main(void)
{
    test_normalize_unit();
    test_unit_table();
    test_parse_value();
    test_conversions();
    test_round_trip();
    test_formatting();
    test_convert_text();

    if (checks_failed == 0) {
        printf("OK - %d/%d checks passed\n", checks_run, checks_run);
        return 0;
    }
    printf("FAILED - %d/%d checks failed\n", checks_failed, checks_run);
    return 1;
}
