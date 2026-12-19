/**
 * Day 7 — one line of text without its terminator, and whether it had one.
 *
 * <p>The flag is part of equality on purpose: a last line with and without a
 * newline is a change, reported with the {@code \ No newline at end of file}
 * marker.
 */
public record Line(String text, boolean newline) {
}
