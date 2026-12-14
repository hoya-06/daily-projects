import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Day 2 — one word and how often it occurs, plus the ranking rules.
 *
 * <p>The order is fully determined, which is what makes the three language
 * versions produce identical reports:
 *
 * <ol>
 *   <li>higher count first;</li>
 *   <li>equal counts ordered by the word itself, compared by Unicode code
 *       point — not by {@link String#compareTo}, which compares UTF-16 units
 *       and would order astral characters differently from the Python and C
 *       versions.</li>
 * </ol>
 */
public record WordFrequency(String word, long count) implements Comparable<WordFrequency> {

    @Override
    public int compareTo(WordFrequency other) {
        int byCount = Long.compare(other.count, this.count);
        if (byCount != 0) {
            return byCount;
        }
        return compareCodePoints(this.word, other.word);
    }

    /** Compares two strings by Unicode code point, the way Python and C do. */
    public static int compareCodePoints(String left, String right) {
        int leftIndex = 0;
        int rightIndex = 0;
        while (leftIndex < left.length() && rightIndex < right.length()) {
            int leftPoint = left.codePointAt(leftIndex);
            int rightPoint = right.codePointAt(rightIndex);
            if (leftPoint != rightPoint) {
                return Integer.compare(leftPoint, rightPoint);
            }
            leftIndex += Character.charCount(leftPoint);
            rightIndex += Character.charCount(rightPoint);
        }
        return Integer.compare(left.length() - leftIndex, right.length() - rightIndex);
    }

    /** Lower-cases a word for case-insensitive counting. */
    public static String caseFold(String word) {
        return word.toLowerCase(Locale.ROOT);
    }

    /**
     * Counts {@code tokens} and returns every distinct word, best ranked first.
     *
     * @param tokens     the words, as produced by {@code TextAnalyzer.tokenize}
     * @param ignoreCase merge forms that differ only in case
     */
    public static List<WordFrequency> count(List<String> tokens, boolean ignoreCase) {
        Map<String, Long> counts = new HashMap<>();
        for (String token : tokens) {
            String key = ignoreCase ? caseFold(token) : token;
            counts.merge(key, 1L, Long::sum);
        }

        List<WordFrequency> frequencies = new ArrayList<>(counts.size());
        for (Map.Entry<String, Long> entry : counts.entrySet()) {
            frequencies.add(new WordFrequency(entry.getKey(), entry.getValue()));
        }
        frequencies.sort(null);
        return frequencies;
    }

    /** The first {@code top} entries of an already ranked list. */
    public static List<WordFrequency> limit(List<WordFrequency> frequencies, int top) {
        return new ArrayList<>(frequencies.subList(0, Math.min(top, frequencies.size())));
    }
}
