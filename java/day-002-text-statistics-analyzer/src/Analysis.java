import java.util.List;

/**
 * Day 2 — one analysis result: the metrics, the ranked words and the options.
 *
 * <p>Building this is the single place where the text is walked, so the report
 * renderers are pure functions of an immutable value.
 *
 * @param source      the file name shown in the report, or {@code <stdin>}
 * @param metrics     lines, words, characters, bytes and sentences
 * @param frequencies every distinct word, best ranked first
 * @param top         how many words the report may list
 * @param ignoreCase  whether words were counted case-insensitively
 */
public record Analysis(
        String source,
        TextMetrics metrics,
        List<WordFrequency> frequencies,
        int top,
        boolean ignoreCase) {

    /** How many different words the input contains. */
    public int distinct() {
        return frequencies.size();
    }

    /** The entries the report lists: the best {@code top} of them. */
    public List<WordFrequency> shown() {
        return frequencies.subList(0, Math.min(top, frequencies.size()));
    }

    /** {@code case-sensitive} or {@code case-insensitive}, as printed. */
    public String mode() {
        return ignoreCase ? "case-insensitive" : "case-sensitive";
    }

    /** Analyses {@code text} in one pass over its tokens. */
    public static Analysis of(String source, String text, int top, boolean ignoreCase) {
        if (top < 1) {
            throw new IllegalArgumentException("top must be at least 1");
        }
        List<String> tokens = TextAnalyzer.tokenize(text);
        return new Analysis(
                source,
                TextAnalyzer.measure(text, tokens),
                WordFrequency.count(tokens, ignoreCase),
                top,
                ignoreCase);
    }
}
