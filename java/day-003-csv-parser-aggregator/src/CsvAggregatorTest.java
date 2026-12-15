import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 3 — tests for the parser, the numbers, the profiler, the reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so the
 * project builds with nothing but a JDK. Run with
 * {@code java -cp out CsvAggregatorTest}; the process exits with status 1 if
 * anything fails.
 */
public final class CsvAggregatorTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();

    private CsvAggregatorTest() {
        // test runner only
    }

    /** A single assertion block. */
    private interface Check {
        void run() throws Exception;
    }

    public static void main(String[] args) {
        parserChecks();
        numberChecks();
        profileChecks();
        reportChecks();
        cliChecks();
        report();
    }

    /* ------------------------------------------------------------------ */
    /* Parser                                                             */
    /* ------------------------------------------------------------------ */

    private static void parserChecks() {
        check("empty text is an error", () ->
                assertCsvError("input is empty: no header row.", "", ","));
        check("header only without a newline", () ->
                assertEquals(List.of("a", "b", "c"), parse("a,b,c").header()));
        check("header only with a newline", () ->
                assertEquals(List.of("a", "b", "c"), parse("a,b,c\n").header()));
        check("header only has no rows", () ->
                assertEquals(0, parse("a,b,c\n").rows().size()));
        check("one row", () ->
                assertEquals(List.of(List.of("1", "2")), parse("a,b\n1,2\n").rows()));
        check("many rows", () ->
                assertEquals(List.of(List.of("1"), List.of("2"), List.of("3")), parse("a\n1\n2\n3\n").rows()));
        check("table width", () ->
                assertEquals(2, parse("a,b\n1,2\n").width()));
        check("spaces are content", () ->
                assertEquals(List.of(List.of(" x ", " y ")), parse("a,b\n x , y \n").rows()));
        check("crlf records", () ->
                assertEquals(List.of(List.of("1", "2")), parse("a,b\r\n1,2\r\n").rows()));
        check("bare cr records", () ->
                assertEquals(List.of(List.of("1", "2")), parse("a,b\r1,2\r").rows()));
        check("mixed endings", () ->
                assertEquals(List.of(List.of("1"), List.of("2"), List.of("3")), parse("a\r\n1\r2\n3\n").rows()));
        check("trailing newline opens no record", () ->
                assertEquals(1, parse("a\n1\n").rows().size()));
        check("blank line is a record with one empty field", () ->
                assertEquals(List.of(List.of("1"), List.of(""), List.of("2")), parse("a\n1\n\n2\n").rows()));
        check("two final newlines do not fit the header", () ->
                assertCsvError("line 3: this record has 1 field, but the header has 2.", "a,b\n1,2\n\n", ","));
        check("quoted field with a delimiter", () ->
                assertEquals(List.of(List.of("x,y", "2")), parse("a,b\n\"x,y\",2\n").rows()));
        check("escaped quote", () ->
                assertEquals(List.of(List.of("x\"y")), parse("a\n\"x\"\"y\"\n").rows()));
        check("a field that is only an escaped quote", () ->
                assertEquals(List.of(List.of("\"")), parse("a\n\"\"\"\"\n").rows()));
        check("escaped quotes at both ends", () ->
                assertEquals(List.of(List.of("\"x\"")), parse("a\n\"\"\"x\"\"\"\n").rows()));
        check("empty quoted field", () ->
                assertEquals(List.of(List.of("", "2")), parse("a,b\n\"\",2\n").rows()));
        check("quoted field with a newline", () ->
                assertEquals(List.of(List.of("one\ntwo", "2"), List.of("3", "4")), parse("a,b\n\"one\ntwo\",2\n3,4\n").rows()));
        check("quoted field keeps crlf", () ->
                assertEquals(List.of(List.of("one\r\ntwo")), parse("a\n\"one\r\ntwo\"\n").rows()));
        check("quoted field keeps a bare cr", () ->
                assertEquals(List.of(List.of("one\rtwo")), parse("a\n\"one\rtwo\"\n").rows()));
        check("quoted field at end of file", () ->
                assertEquals(List.of(List.of("x")), parse("a\n\"x\"").rows()));
        check("quoted header", () ->
                assertEquals(List.of("a,b", "c"), parse("\"a,b\",c\n1,2\n").header()));
        check("spaces inside quotes are kept", () ->
                assertEquals(List.of(List.of("  x  ")), parse("a\n\"  x  \"\n").rows()));
        check("quoted field then crlf", () ->
                assertEquals(List.of(List.of("x")), parse("a\r\n\"x\"\r\n").rows()));
        check("quote in an unquoted field", () ->
                assertCsvError("line 2, column 4: quote in unquoted field.", "a,b\n1,x\"y\n", ","));
        check("character after a closing quote", () ->
                assertCsvError("line 2, column 6: unexpected character after closing quote.", "a,b\n1,\"x\"y\n", ","));
        check("character after a closing quote in the header", () ->
                assertCsvError("line 1, column 4: unexpected character after closing quote.", "\"a\"b,c\n1,2\n", ","));
        check("unterminated quoted field", () ->
                assertCsvError("line 2, column 3: unterminated quoted field.", "a,b\n1,\"x\n", ","));
        check("unterminated quoted field after a line break", () ->
                assertCsvError("line 2, column 1: unterminated quoted field.", "a\n\"x\ny", ","));
        check("columns count code points", () ->
                assertCsvError("line 2, column 4: quote in unquoted field.", "가,나\n1,x\"y\n", ","));
        check("line numbers follow quoted line breaks", () ->
                assertCsvError("line 4, column 2: quote in unquoted field.", "a\n\"x\ny\"\n1\"2\n", ","));
        check("empty column name", ()->
                assertCsvError("empty column name in header (column 2).", "a,,c\n1,2,3\n", ","));
        check("duplicate column name", () ->
                assertCsvError("duplicate column name 'id' (columns 1 and 3).", "id,name,id\n1,2,3\n", ","));
        check("duplicate quoted column name", () ->
                assertCsvError("duplicate column name 'a' (columns 1 and 2).", "\"a\",a\n1,2\n", ","));
        check("too many fields", () ->
                assertCsvError("line 2: this record has 3 fields, but the header has 2.", "a,b\n1,2,3\n", ","));
        check("too few fields", () ->
                assertCsvError("line 2: this record has 1 field, but the header has 2.", "a,b\n1\n", ","));
        check("line of the offending record", () ->
                assertCsvError("line 4: this record has 2 fields, but the header has 1.", "a\n1\n2\n3,4\n", ","));
        check("semicolon delimiter", () ->
                assertEquals(List.of(List.of("1", "2")), parse("a;b\n1;2\n", ';').rows()));
        check("tab delimiter", () ->
                assertEquals(List.of(List.of("1", "2")), parse("a\tb\n1\t2\n", '\t').rows()));
        check("pipe delimiter", () ->
                assertEquals(List.of(List.of("1", "2")), parse("a|b\n1|2\n", '|').rows()));
        check("comma is content when the delimiter is a semicolon", () ->
                assertEquals(List.of(List.of("1,5", "2")), parse("a;b\n1,5;2\n", ';').rows()));
        check("delimiter inside quotes", () ->
                assertEquals(List.of(List.of("1;5", "2")), parse("a;b\n\"1;5\";2\n", ';').rows()));
        check("leading bom is dropped", () ->
                assertEquals(List.of("id", "name"), parse("\uFEFFid,name\n1,Ada\n").header()));
        check("bom alone is empty input", () ->
                assertCsvError("input is empty: no header row.", "\uFEFF", ","));
        check("bom inside the document is content", () ->
                assertEquals(List.of(List.of("\uFEFFx")), parse("a\n\uFEFFx\n").rows()));
        check("korean content", () ->
                assertEquals(List.of(List.of("성호", "대구")), parse("이름,도시\n성호,대구\n").rows()));
        check("row order is preserved", () ->
                assertEquals(List.of(List.of("b"), List.of("a")), parse("x\nb\na\n").rows()));
        check("a field may end the document unquoted", () ->
                assertEquals(List.of(List.of("x")), parse("a\nx").rows()));
    }

    /* ------------------------------------------------------------------ */
    /* Numbers                                                            */
    /* ------------------------------------------------------------------ */

    private static void numberChecks() {
        check("integer zero", () -> assertEquals(0L, Numbers.parseInteger("0")));
        check("integer plus sign", () -> assertEquals(42L, Numbers.parseInteger("+42")));
        check("integer negative", () -> assertEquals(-42L, Numbers.parseInteger("-42")));
        check("integer leading zeros", () -> assertEquals(7L, Numbers.parseInteger("007")));
        check("integer negative zero", () -> assertEquals(0L, Numbers.parseInteger("-0")));
        check("integer at the limit", () ->
                assertEquals(Numbers.MAX_MAGNITUDE, Numbers.parseInteger("1000000000000")));
        check("integer beyond the limit", () ->
                assertEquals(null, Numbers.parseInteger("1000000000001")));
        check("integer with leading zeros at the limit", () ->
                assertEquals(Numbers.MAX_MAGNITUDE, Numbers.parseInteger("0001000000000000")));
        check("decimal is not an integer", () -> assertEquals(null, Numbers.parseInteger("1.0")));
        check("exponent is not an integer", () -> assertEquals(null, Numbers.parseInteger("1e3")));
        check("spaces are not numbers", () -> assertEquals(null, Numbers.parseInteger(" 5")));
        check("trailing space is not a number", () -> assertEquals(null, Numbers.parseInteger("5 ")));
        check("thousands separator is not a number", () -> assertEquals(null, Numbers.parseInteger("1,000")));
        check("sign only is not a number", () -> assertEquals(null, Numbers.parseInteger("-")));
        check("empty is not a number", () -> assertEquals(null, Numbers.parseInteger("")));
        check("arabic-indic digits are not numbers", () -> assertEquals(null, Numbers.parseInteger("١٢٣")));
        check("fullwidth digits are not numbers", () -> assertEquals(null, Numbers.parseInteger("１２３")));
        check("letters are not numbers", () -> assertEquals(null, Numbers.parseInteger("12a")));

        check("decimal value", () -> assertEquals(1_500_000L, Numbers.parseDecimal("1.5")));
        check("negative decimal", () -> assertEquals(-125_000L, Numbers.parseDecimal("-0.125")));
        check("leading point", () -> assertEquals(500_000L, Numbers.parseDecimal(".5")));
        check("plus sign decimal", () -> assertEquals(3_250_000L, Numbers.parseDecimal("+3.25")));
        check("integer form as a decimal", () -> assertEquals(12_000_000L, Numbers.parseDecimal("12")));
        check("six fraction digits", () -> assertEquals(123_456L, Numbers.parseDecimal("0.123456")));
        check("seven fraction digits are rejected", () -> assertEquals(null, Numbers.parseDecimal("0.1234567")));
        check("trailing point is rejected", () -> assertEquals(null, Numbers.parseDecimal("1.")));
        check("two points are rejected", () -> assertEquals(null, Numbers.parseDecimal("1.2.3")));
        check("point only is rejected", () -> assertEquals(null, Numbers.parseDecimal(".")));
        check("exponent is rejected", () -> assertEquals(null, Numbers.parseDecimal("1e3")));
        check("surrounding spaces are rejected", () -> assertEquals(null, Numbers.parseDecimal(" 1.5")));
        check("comma decimal is rejected", () -> assertEquals(null, Numbers.parseDecimal("1,5")));
        check("decimal at the limit", () ->
                assertEquals(Numbers.MAX_UNITS, Numbers.parseDecimal("1000000000000")));
        check("decimal beyond the limit", () ->
                assertEquals(null, Numbers.parseDecimal("1000000000000.000001")));
        check("empty decimal", () -> assertEquals(null, Numbers.parseDecimal("")));

        check("scaled whole number", () -> assertEquals("2", Numbers.formatScaled(2_000_000L)));
        check("scaled one and a half", () -> assertEquals("1.5", Numbers.formatScaled(1_500_000L)));
        check("scaled trailing zeros dropped", () -> assertEquals("1.25", Numbers.formatScaled(1_250_000L)));
        check("scaled negative", () -> assertEquals("-0.25", Numbers.formatScaled(-250_000L)));
        check("scaled zero", () -> assertEquals("0", Numbers.formatScaled(0L)));
        check("scaled smallest unit", () -> assertEquals("0.000001", Numbers.formatScaled(1L)));
        check("scaled negative smallest unit", () -> assertEquals("-0.000001", Numbers.formatScaled(-1L)));
        check("integer column value", () -> assertEquals("-7", Numbers.formatValue(-7L, false)));
        check("decimal column value", () -> assertEquals("1.5", Numbers.formatValue(1_500_000L, true)));

        check("hundredths whole", () -> assertEquals("1.00", Numbers.formatHundredths(100L)));
        check("hundredths padded", () -> assertEquals("0.05", Numbers.formatHundredths(5L)));
        check("hundredths negative", () -> assertEquals("-4.50", Numbers.formatHundredths(-450L)));
        check("hundredths zero", () -> assertEquals("0.00", Numbers.formatHundredths(0L)));
        check("hundredths large", () -> assertEquals("1234.56", Numbers.formatHundredths(123_456L)));

        check("halves round away from zero", () -> {
            assertEquals(1L, Numbers.roundHalfAway(1, 2));
            assertEquals(2L, Numbers.roundHalfAway(3, 2));
            assertEquals(-1L, Numbers.roundHalfAway(-1, 2));
            assertEquals(-2L, Numbers.roundHalfAway(-3, 2));
        });
        check("rounding below half goes to zero", () -> {
            assertEquals(0L, Numbers.roundHalfAway(1, 3));
            assertEquals(0L, Numbers.roundHalfAway(-1, 3));
        });
        check("rounding above half goes away from zero", () -> {
            assertEquals(1L, Numbers.roundHalfAway(2, 3));
            assertEquals(-1L, Numbers.roundHalfAway(-2, 3));
        });

        check("integer mean", () -> assertEquals(450L, Numbers.meanHundredths(36, 8, false)));
        check("integer mean half rounds up", () -> assertEquals(113L, Numbers.meanHundredths(9, 8, false)));
        check("integer mean negative", () -> assertEquals(-113L, Numbers.meanHundredths(-9, 8, false)));
        check("integer mean zero", () -> assertEquals(0L, Numbers.meanHundredths(0, 3, false)));
        check("decimal mean", () -> assertEquals(8239L, Numbers.meanHundredths(576_750_000L, 7, true)));
        check("decimal mean negative", () -> assertEquals(-450L, Numbers.meanHundredths(-4_500_000L, 1, true)));
        check("decimal mean of tiny values", () -> assertEquals(0L, Numbers.meanHundredths(1L, 3, true)));
        check("integer mean of one value", () -> assertEquals(700L, Numbers.meanHundredths(7, 1, false)));

        check("ascii digits", () -> {
            assertTrue(Numbers.isAsciiDigits("0123456789"), "digits are digits");
            assertTrue(!Numbers.isAsciiDigits(""), "empty is not digits");
            assertTrue(!Numbers.isAsciiDigits("1a"), "letters are not digits");
            assertTrue(!Numbers.isAsciiDigits("٣"), "arabic-indic digit is not an ascii digit");
        });
    }

    /* ------------------------------------------------------------------ */
    /* Profiler                                                           */
    /* ------------------------------------------------------------------ */

    private static void profileChecks() {
        check("integer column", () -> assertEquals(Profiler.INTEGER, profile("n\n1\n-2\n+3\n").columns().get(0).kind()));
        check("mixed integer and decimal is decimal", () ->
                assertEquals(Profiler.DECIMAL, profile("n\n1\n2.5\n").columns().get(0).kind()));
        check("decimal column keeps integer values", () ->
                assertEquals("5.5", profile("n\n2.5\n3\n").columns().get(0).renderTotal()));
        check("one unreadable value makes text", () ->
                assertEquals(Profiler.TEXT, profile("n\n1\nn/a\n2\n").columns().get(0).kind()));
        check("an exponent makes text", () ->
                assertEquals(Profiler.TEXT, profile("n\n1e3\n").columns().get(0).kind()));
        check("no values is an empty column", () ->
                assertEquals(Profiler.EMPTY, profile("n\n\n").columns().get(0).kind()));
        check("all empty in a wider table", () -> {
            ColumnProfile column = profile("a,b\n1,\n2,\n").columns().get(1);
            assertEquals(Profiler.EMPTY, column.kind());
            assertEquals(0L, column.count());
            assertEquals(2L, column.empty());
        });
        check("counts and empties", () -> {
            ColumnProfile column = profile("n\n1\n\n3\n").columns().get(0);
            assertEquals(2L, column.count());
            assertEquals(1L, column.empty());
        });
        check("distinct integers", () -> assertEquals(2L, profile("n\n1\n2\n2\n").columns().get(0).distinct()));
        check("distinct compares values", () -> assertEquals(1L, profile("n\n1\n01\n+1\n").columns().get(0).distinct()));
        check("distinct decimals", () -> assertEquals(1L, profile("n\n1.0\n1\n1.00\n").columns().get(0).distinct()));
        check("distinct text is exact", () ->
                assertEquals(3L, profile("n\nSeoul\nseoul\nSeoul \n").columns().get(0).distinct()));
        check("empty values are not distinct", () ->
                assertEquals(0L, profile("n\n\n\n").columns().get(0).distinct()));
        check("minimum and maximum", () -> {
            ColumnProfile column = profile("n\n3\n1\n2\n").columns().get(0);
            assertEquals("1", column.renderMinimum());
            assertEquals("3", column.renderMaximum());
        });
        check("sum", () -> assertEquals("6", profile("n\n3\n1\n2\n").columns().get(0).renderTotal()));
        check("mean is two places", () -> assertEquals("1.50", profile("n\n1\n2\n").columns().get(0).renderMean()));
        check("mean rounds half away", () ->
                assertEquals("1.13", profile("n\n1\n1\n1\n1\n1\n1\n1\n2\n").columns().get(0).renderMean()));
        check("negative mean", () -> assertEquals("-1.50", profile("n\n-1\n-2\n").columns().get(0).renderMean()));
        check("decimal arithmetic is exact", () -> {
            ColumnProfile column = profile("n\n0.1\n0.2\n").columns().get(0);
            assertEquals("0.3", column.renderTotal());
        });
        check("decimal minimum keeps six places", () ->
                assertEquals("0.000001", profile("n\n0.000001\n0.5\n").columns().get(0).renderMinimum()));
        check("text columns carry no aggregates", () -> {
            ColumnProfile column = profile("n\nalpha\nbeta\n").columns().get(0);
            assertEquals(null, column.minimum());
            assertTrue(!column.isNumeric(), "text is not numeric");
        });
        check("aggregates exist without the flag", () ->
                assertEquals("3", profile("n\n1\n2\n", false).columns().get(0).renderTotal()));
        check("sum overflow names the column", () -> {
            StringBuilder text = new StringBuilder("amount\n");
            for (int index = 0; index < 10; index++) {
                text.append("1000000000000.0\n");
            }
            try {
                Profiler.profile(CsvParser.parse(text.toString(), ','), "<stdin>", ",", true);
            } catch (CsvException e) {
                assertEquals("column 'amount': the sum does not fit in a 64-bit integer.", e.getMessage());
                return;
            }
            throw new AssertionError("expected an overflow error");
        });
        check("sum within range is accepted", () -> {
            StringBuilder text = new StringBuilder("amount\n");
            for (int index = 0; index < 9; index++) {
                text.append("1000000000000.0\n");
            }
            assertEquals("9000000000000", profile(text.toString()).columns().get(0).renderTotal());
        });
        check("rows and columns are carried", () -> {
            TableProfile table = profile("a,b\n1,2\n3,4\n");
            assertEquals(2L, table.rows());
            assertEquals(2, table.columns().size());
        });
        check("source and delimiter are carried", () -> {
            TableProfile table = Profiler.profile(CsvParser.parse("a;b\n1;2\n", ';'), "x.csv", ";", true);
            assertEquals("x.csv", table.source());
            assertEquals(";", table.delimiter());
        });
        check("column order follows the header", () -> {
            TableProfile table = profile("z,a,m\n1,2,3\n");
            List<String> names = new ArrayList<>();
            for (ColumnProfile column : table.columns()) {
                names.add(column.name());
            }
            assertEquals(List.of("z", "a", "m"), names);
        });
        check("header only document has empty columns", () -> {
            TableProfile table = profile("a,b\n");
            assertEquals(0L, table.rows());
            assertEquals(Profiler.EMPTY, table.columns().get(0).kind());
            assertEquals(Profiler.EMPTY, table.columns().get(1).kind());
        });
        check("korean text column", () -> {
            TableProfile table = profile("이름\n성호\n민수\n성호\n");
            assertEquals(Profiler.TEXT, table.columns().get(0).kind());
            assertEquals(2L, table.columns().get(0).distinct());
        });
    }

    /* ------------------------------------------------------------------ */
    /* Reports                                                            */
    /* ------------------------------------------------------------------ */

    private static void reportChecks() {
        check("text report without stats", () -> assertEquals("""
                input      <stdin>
                delimiter  ,
                rows       2
                columns    2

                column  type     count  empty  distinct
                a       integer      2      0         2
                b       text         1      1         1
                """, Report.renderText(profile("a,b\n1,x\n2,\n", false))));

        check("text report with stats", () -> assertEquals("""
                input      <stdin>
                delimiter  ,
                rows       2
                columns    2

                column  type     count  empty  distinct  min  max  sum  mean
                a       integer      2      0         2    1    2    3  1.50
                b       text         1      1         1    -    -    -     -
                """, Report.renderText(profile("a,b\n1,x\n2,\n", true))));

        check("empty column shows dashes", () -> {
            String report = Report.renderText(profile("a\n\n", true));
            assertTrue(report.contains("a       empty      0      1         0    -    -    -     -"), report);
        });
        check("tab delimiter is shown as an escape", () ->
                assertTrue(Report.renderText(profile("a\tb\n1\t2\n", false, '\t')).contains("delimiter  \\t\n"), "tab"));
        check("space delimiter is named", () ->
                assertTrue(Report.renderText(profile("a b\n1 2\n", false, ' ')).contains("delimiter  space\n"), "space"));
        check("korean padding counts code points", () ->
                assertTrue(Report.renderText(profile("이름,도시\n성호,대구\n민수,부산\n"))
                        .contains("이름" + " ".repeat(4) + "  text"), "korean"));
        check("every line ends without a trailing space", () -> {
            for (String line : Report.renderText(profile("a,b\n1,x\n", true)).split("\n", -1)) {
                assertEquals(line, line.stripTrailing());
            }
        });
        check("delimiter labels", () -> {
            assertEquals("\\t", Report.describeDelimiter("\t"));
            assertEquals("space", Report.describeDelimiter(" "));
            assertEquals(",", Report.describeDelimiter(","));
            assertEquals(";", Report.describeDelimiter(";"));
        });

        check("json report", () -> assertEquals("""
                {
                  "input": "<stdin>",
                  "delimiter": ",",
                  "rows": 1,
                  "columns": 2,
                  "stats": true,
                  "columnProfiles": [
                    {"name": "a", "type": "integer", "count": 1, "empty": 0, "distinct": 1, "min": 1, "max": 1, "sum": 1, "mean": 1.00},
                    {"name": "b", "type": "text", "count": 1, "empty": 0, "distinct": 1}
                  ]
                }
                """, Report.renderJson(profile("a,b\n1,x\n", true))));

        check("json without stats has no aggregate keys", () -> {
            String report = Report.renderJson(profile("a\n1\n", false));
            assertTrue(report.contains("\"stats\": false"), report);
            assertTrue(!report.contains("\"min\""), report);
        });
        check("decimal aggregates are json numbers", () ->
                assertTrue(Report.renderJson(profile("n\n1.5\n2\n", true)).contains("\"sum\": 3.5, \"mean\": 1.75"), "sum"));
        check("tab delimiter is escaped in json", () ->
                assertTrue(Report.renderJson(profile("a\tb\n1\t2\n", false, '\t')).contains("\"delimiter\": \"\\t\""), "tab"));
        check("korean is readable in json", () ->
                assertTrue(Report.renderJson(profile("이름\n성호\n")).contains("\"name\": \"이름\""), "korean"));
        check("quote and backslash are escaped", () -> {
            String report = Report.renderJson(profile("\"a\"\"b\",c\\d\n1,2\n"));
            assertTrue(report.contains("\"name\": \"a\\\"b\""), report);
            assertTrue(report.contains("\"name\": \"c\\\\d\""), report);
        });
        check("control characters are escaped", () -> {
            Table table = new Table(List.of("a\nb", "c\td", "e\u0001f"), List.of(List.of("1", "2", "3")));
            String report = Report.renderJson(Profiler.profile(table, "x.csv", ",", false));
            assertTrue(report.contains("\"name\": \"a\\nb\""), report);
            assertTrue(report.contains("\"name\": \"c\\td\""), report);
            assertTrue(report.contains("\"name\": \"e\\u0001f\""), report);
        });
        check("json string escaping", () -> {
            assertEquals("\"abc\"", Report.jsonString("abc"));
            assertEquals("\"a\\\"b\"", Report.jsonString("a\"b"));
            assertEquals("\"a\\\\b\"", Report.jsonString("a\\b"));
            assertEquals("\"a\\nb\\rc\"", Report.jsonString("a\nb\rc"));
            assertEquals("\"a\\bb\\fc\"", Report.jsonString("a\bb\fc"));
            assertEquals("\"\\u0002\"", Report.jsonString("\u0002"));
            assertEquals("\"성호\"", Report.jsonString("성호"));
            assertEquals("\"\"", Report.jsonString(""));
        });
        check("text report ends with one newline", () -> {
            String report = Report.renderText(profile("a\n1\n"));
            assertTrue(report.endsWith("\n"), "ends with newline");
            assertTrue(!report.endsWith("\n\n"), "one newline only");
        });
        check("json report ends with one newline", () -> {
            assertTrue(Report.renderJson(profile("a\n1\n")).endsWith("}\n"), "json end");
        });
    }

    /* ------------------------------------------------------------------ */
    /* CLI                                                                */
    /* ------------------------------------------------------------------ */

    private static void cliChecks() {
        check("help", () -> {
            CliResult result = cli("--help");
            assertEquals(0, result.code());
            assertEquals("", result.err());
            assertTrue(result.out().startsWith("Usage: csvagg"), result.out());
        });
        check("short help", () -> assertEquals(0, cli("-h").code()));
        check("stdin is the default source", () -> {
            CliResult result = cliWithStdin("id,name\n1,Alice\n");
            assertEquals(0, result.code());
            assertTrue(result.out().contains("input      <stdin>"), result.out());
            assertTrue(result.out().contains("rows       1"), result.out());
        });
        check("dash means stdin", () -> assertEquals(0, cliWithStdin("a\n1\n", "-").code()));
        check("empty stdin", () -> {
            CliResult result = cliWithStdin("");
            assertEquals(3, result.code());
            assertEquals("Error: input is empty: no header row.\n", result.err());
        });
        check("invalid utf-8 from stdin", () -> {
            CliResult result = cliWithBytes(new byte[] {'a', '\n', (byte) 0xFF, '\n'});
            assertEquals(3, result.code());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 2).\n", result.err());
        });
        check("stats", () -> {
            CliResult result = cliWithStdin("n\n1\n2\n", "--stats");
            assertEquals(0, result.code());
            assertTrue(result.out().contains("mean"), result.out());
            assertTrue(result.out().contains("1.50"), result.out());
        });
        check("short stats", () -> assertTrue(cliWithStdin("n\n1\n2\n", "-s").out().contains(" mean"), "mean"));
        check("json", () -> {
            CliResult result = cliWithStdin("n\n1\n2\n", "--json");
            assertEquals(0, result.code());
            assertTrue(result.out().startsWith("{\n"), result.out());
            assertTrue(result.out().endsWith("}\n"), result.out());
        });
        check("json with stats", () -> {
            String out = cliWithStdin("n\n1\n2\n", "--json", "--stats").out();
            assertTrue(out.contains("\"stats\": true"), out);
            assertTrue(out.contains("\"mean\": 1.50"), out);
        });
        check("semicolon delimiter", () -> assertTrue(cliWithStdin("a;b\n1;2\n", "-d", ";").out().contains("delimiter  ;"), ";"));
        check("delimiter with equals sign", () -> assertTrue(cliWithStdin("a;b\n1;2\n", "--delimiter=;").out().contains("delimiter  ;"), ";"));
        check("delimiter named tab", () -> assertTrue(cliWithStdin("a\tb\n1\t2\n", "-d", "tab").out().contains("delimiter  \\t"), "tab"));
        check("delimiter named tab in upper case", () -> assertTrue(cliWithStdin("a\tb\n1\t2\n", "-d", "TAB").out().contains("delimiter  \\t"), "tab"));
        check("delimiter named pipe", () -> assertTrue(cliWithStdin("a|b\n1|2\n", "--delimiter", "pipe").out().contains("delimiter  |"), "pipe"));
        check("delimiter named semicolon", () -> assertTrue(cliWithStdin("a;b\n1;2\n", "-d", "semicolon").out().contains("delimiter  ;"), ";"));
        check("delimiter named comma", () -> assertTrue(cliWithStdin("a,b\n1,2\n", "-d", "comma").out().contains("delimiter  ,"), ","));
        check("double dash ends options", () -> {
            CliResult result = cli("--", "samples/sample.csv");
            assertEquals(0, result.code());
            assertTrue(result.out().contains("input      samples/sample.csv"), result.out());
        });
        check("options may follow the file", () -> {
            CliResult result = cli("samples/sample.csv", "--stats");
            assertEquals(0, result.code());
            assertTrue(result.out().contains(" mean"), result.out());
        });
        check("malformed csv reports line and column", () -> {
            CliResult result = cliWithStdin("a,b\n1,x\"y\n");
            assertEquals(3, result.code());
            assertEquals("Error: line 2, column 4: quote in unquoted field.\n", result.err());
        });
        check("missing file", () -> {
            CliResult result = cli("does-not-exist.csv");
            assertEquals(3, result.code());
            assertTrue(result.err().startsWith("Error: cannot read 'does-not-exist.csv':"), result.err());
        });
        check("invalid utf-8 in a file", () -> {
            Path file = tempFile(new byte[] {'a', ',', 'b', '\n', (byte) 0xC3, '(', ',', '2', '\n'});
            CliResult result = cli(file.toString());
            assertEquals(3, result.code());
            assertEquals("Error: '" + file + "' is not valid UTF-8 (byte offset 4).\n", result.err());
        });
        check("unknown option", () -> assertUsage(new String[] {"--nope"}, "unknown option '--nope'."));
        check("missing delimiter value", () -> assertUsage(new String[] {"-d"}, "option '-d' requires a value."));
        check("delimiter too long", () -> assertUsage(new String[] {"--delimiter", "ab"}, "delimiter must be exactly one character, got 'ab'."));
        check("delimiter empty", () -> assertUsage(new String[] {"--delimiter", ""}, "delimiter must be exactly one character, got ''."));
        check("delimiter not printable", () -> assertUsage(new String[] {"--delimiter", "\u0001"}, "delimiter must be a printable ASCII character."));
        check("delimiter not ascii", () -> assertUsage(new String[] {"--delimiter", "·"}, "delimiter must be a printable ASCII character."));
        check("delimiter quote", () -> assertUsage(new String[] {"--delimiter", "\""}, "the delimiter cannot be a double quote."));
        check("two files", () -> assertUsage(new String[] {"a.csv", "b.csv"}, "expected at most one input file, got 2."));
        check("usage errors win over input", () -> assertEquals(2, cli("--nope", "missing.csv").code()));
        check("sample report", () -> assertEquals("""
                input      samples/sample.csv
                delimiter  ,
                rows       8
                columns    5

                column  type     count  empty  distinct  min  max     sum   mean
                id      integer      8      0         8    1    8      36   4.50
                name    text         8      0         8    -    -       -      -
                score   decimal      7      1         7   67   95  576.75  82.39
                city    text         7      1         3    -    -       -      -
                note    text         3      5         3    -    -       -      -
                """, cli("samples/sample.csv", "--stats").out()));
        check("quoted content reaches the report", () ->
                assertTrue(cliWithStdin("a\n\"x,y\"\n", "--json").out().contains("\"rows\": 1"), "rows"));
    }

    /* ------------------------------------------------------------------ */
    /* Harness                                                            */
    /* ------------------------------------------------------------------ */

    private static void check(String name, Check body) {
        try {
            body.run();
            passed++;
        } catch (Throwable failure) {
            failures.add(name + " — " + failure.getMessage());
        }
    }

    private static Table parse(String text) throws CsvException {
        return CsvParser.parse(text, ',');
    }

    private static Table parse(String text, int delimiter) throws CsvException {
        return CsvParser.parse(text, delimiter);
    }

    private static TableProfile profile(String text) {
        return profile(text, true);
    }

    private static TableProfile profile(String text, boolean includeStats) {
        return profile(text, includeStats, ',');
    }

    private static TableProfile profile(String text, boolean includeStats, int delimiter) {
        try {
            return Profiler.profile(CsvParser.parse(text, delimiter), "<stdin>", String.valueOf((char) delimiter), includeStats);
        } catch (CsvException e) {
            throw new AssertionError(e.getMessage());
        }
    }

    private static void assertCsvError(String expectedMessage, String text, String delimiter) {
        try {
            CsvParser.parse(text, delimiter.codePointAt(0));
        } catch (CsvException e) {
            assertEquals(expectedMessage, e.getMessage());
            return;
        }
        throw new AssertionError("expected a CSV error <" + expectedMessage + ">");
    }

    private static void assertUsage(String[] args, String expectedMessage) {
        try {
            Cli.parse(args);
        } catch (Cli.UsageException e) {
            assertEquals(expectedMessage, e.getMessage());
            return;
        }
        throw new AssertionError("expected a usage error <" + expectedMessage + ">");
    }

    private static void assertEquals(Object expected, Object actual) {
        if (expected == null ? actual != null : !expected.equals(actual)) {
            throw new AssertionError("expected <" + expected + "> but was <" + actual + ">");
        }
    }

    private static void assertTrue(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static void report() {
        int total = passed + failures.size();
        for (String failure : failures) {
            System.err.println("FAIL: " + failure);
        }
        if (failures.isEmpty()) {
            System.out.println("OK — " + passed + "/" + total + " checks passed");
            System.exit(0);
        }
        System.out.println("FAILED — " + failures.size() + "/" + total + " checks failed");
        System.exit(1);
    }

    /* ------------------------------------------------------------------ */
    /* CLI helpers                                                        */
    /* ------------------------------------------------------------------ */

    private record CliResult(int code, String out, String err) {
    }

    private static CliResult cli(String... args) {
        return cliWithStdin("", args);
    }

    private static CliResult cliWithBytes(byte[] stdin, String... args) {
        return runCli(stdin, args);
    }

    private static CliResult cliWithStdin(String stdin, String... args) {
        return runCli(stdin.getBytes(StandardCharsets.UTF_8), args);
    }

    private static CliResult runCli(byte[] stdin, String... args) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        InputStream in = new ByteArrayInputStream(stdin);
        int code = Cli.run(args, out, err, in);
        out.flush();
        err.flush();
        return new CliResult(code, outBytes.toString(StandardCharsets.UTF_8), errBytes.toString(StandardCharsets.UTF_8));
    }

    private static Path tempFile(byte[] content) {
        try {
            Path file = Files.createTempFile("csvagg", ".csv");
            Files.write(file, content);
            file.toFile().deleteOnExit();
            return file;
        } catch (IOException e) {
            throw new AssertionError(e.getMessage());
        }
    }
}
