/**
 * Day 3 — what one column of a document contains.
 *
 * <p>{@code minimum}, {@code maximum} and {@code total} are in the column's own
 * units — plain integers for an integer column, units of 1e-6 for a decimal one
 * — and are null for a text or empty column.
 */
public record ColumnProfile(
        String name,
        String kind,
        long count,
        long empty,
        long distinct,
        Long minimum,
        Long maximum,
        Long total,
        Long meanHundredths) {

    /** True for the two kinds that carry aggregates. */
    public boolean isNumeric() {
        return Profiler.INTEGER.equals(kind) || Profiler.DECIMAL.equals(kind);
    }

    public String renderMinimum() {
        return Numbers.formatValue(require(minimum), isDecimal());
    }

    public String renderMaximum() {
        return Numbers.formatValue(require(maximum), isDecimal());
    }

    public String renderTotal() {
        return Numbers.formatValue(require(total), isDecimal());
    }

    public String renderMean() {
        return Numbers.formatHundredths(require(meanHundredths));
    }

    private boolean isDecimal() {
        return Profiler.DECIMAL.equals(kind);
    }

    private static long require(Long value) {
        if (value == null) {
            throw new IllegalStateException("column has no numeric aggregate");
        }
        return value;
    }
}
