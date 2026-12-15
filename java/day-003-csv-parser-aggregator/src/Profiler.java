import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;

/**
 * Day 3 — turning a parsed table into one profile per column.
 *
 * <p>A profile answers four questions about a column: what kind of value it
 * holds, how many values it has, how many are empty, and how many distinct
 * values there are. With {@code --stats} it also answers the numeric ones —
 * minimum, maximum, sum and mean — and it answers them exactly, because the
 * values are scaled integers.
 *
 * <p>The type of a column is inferred from all of its non-empty values at once:
 * {@code integer} when every value is an integer, {@code decimal} when every
 * value is a number but not all of them are integers, {@code text} when at least
 * one value is not a number, and {@code empty} when there is no value at all.
 *
 * <p>Inference is all-or-nothing on purpose. A column of numbers with one
 * {@code n/a} in it is text: the report can then say "text, 199 values, 1 empty,
 * 42 distinct" without pretending that the one unreadable cell was a number.
 */
public final class Profiler {

    public static final String INTEGER = "integer";
    public static final String DECIMAL = "decimal";
    public static final String TEXT = "text";
    public static final String EMPTY = "empty";

    private Profiler() {
        // utility class
    }

    /** Profiles every column of {@code table}, in header order. */
    public static TableProfile profile(Table table, String source, String delimiter, boolean includeStats)
            throws CsvException {
        List<ColumnProfile> columns = new ArrayList<>(table.width());
        for (int index = 0; index < table.width(); index++) {
            List<String> values = new ArrayList<>(table.rows().size());
            for (List<String> row : table.rows()) {
                values.add(row.get(index));
            }
            columns.add(profileColumn(table.header().get(index), values));
        }
        return new TableProfile(source, delimiter, table.rows().size(), includeStats, columns);
    }

    private static ColumnProfile profileColumn(String name, List<String> values) throws CsvException {
        List<String> nonEmpty = new ArrayList<>(values.size());
        for (String value : values) {
            if (!value.isEmpty()) {
                nonEmpty.add(value);
            }
        }
        int empty = values.size() - nonEmpty.size();

        if (nonEmpty.isEmpty()) {
            return new ColumnProfile(name, EMPTY, 0, empty, 0, null, null, null, null);
        }

        List<Long> integers = new ArrayList<>(nonEmpty.size());
        boolean allIntegers = true;
        for (String value : nonEmpty) {
            Long parsed = Numbers.parseInteger(value);
            if (parsed == null) {
                allIntegers = false;
                break;
            }
            integers.add(parsed);
        }

        List<Long> numbers;
        String kind;
        if (allIntegers) {
            numbers = integers;
            kind = INTEGER;
        } else {
            numbers = new ArrayList<>(nonEmpty.size());
            for (String value : nonEmpty) {
                Long parsed = Numbers.parseDecimal(value);
                if (parsed == null) {
                    return new ColumnProfile(
                            name, TEXT, nonEmpty.size(), empty, distinct(nonEmpty), null, null, null, null);
                }
                numbers.add(parsed);
            }
            kind = DECIMAL;
        }

        long total = 0;
        long minimum = numbers.get(0);
        long maximum = numbers.get(0);
        for (long number : numbers) {
            total = addChecked(total, number, name);
            minimum = Math.min(minimum, number);
            maximum = Math.max(maximum, number);
        }

        return new ColumnProfile(
                name,
                kind,
                numbers.size(),
                empty,
                distinct(numbers),
                minimum,
                maximum,
                total,
                Numbers.meanHundredths(total, numbers.size(), DECIMAL.equals(kind)));
    }

    /**
     * Adds one value, refusing to wrap around a 64-bit integer.
     *
     * <p>An overflowing sum is a fact about the document, not a bug in the
     * reader, so it is reported with the column that caused it instead of a
     * wrong number.
     */
    private static long addChecked(long total, long value, String name) throws CsvException {
        if ((value > 0 && total > Long.MAX_VALUE - value)
                || (value < 0 && total < Long.MIN_VALUE - value)) {
            throw new CsvException("column '" + name + "': the sum does not fit in a 64-bit integer.");
        }
        return total + value;
    }

    /** How many distinct values a column has, compared by value rather than
     * by spelling: {@code 1}, {@code 01} and {@code +1} are one integer. */
    private static int distinct(List<?> values) {
        return new HashSet<>(values).size();
    }
}
