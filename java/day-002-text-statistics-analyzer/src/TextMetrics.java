/**
 * Day 2 — the five numbers reported for one input.
 *
 * <p>A record rather than five getters on a mutable object: the metrics of a
 * document never change, and the compiler writes the accessors, the equality
 * and the {@code toString} that the tests rely on.
 *
 * @param lines      lines, counted by line feeds (see {@link TextAnalyzer})
 * @param words      words, as {@link TextAnalyzer#tokenize(String)} splits them
 * @param characters Unicode code points, not {@code char} units
 * @param bytes      bytes of the UTF-8 encoding of the text
 * @param sentences  sentences, by the rule in {@link TextAnalyzer}
 */
public record TextMetrics(long lines, long words, long characters, long bytes, long sentences) {
}
