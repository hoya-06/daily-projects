import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 2 — the counting core: words, lines, characters, bytes and sentences.
 *
 * <p>The rules are the specification the Python and C versions implement too,
 * so each one is written out here instead of being delegated to a library:
 *
 * <ul>
 *   <li><b>Line</b> — text ends a line at {@code \n}. A trailing newline does
 *       not open an extra empty line, and text without a final newline still
 *       has a last line.</li>
 *   <li><b>Word</b> — a maximal run of letters, digits and underscores. An
 *       apostrophe ({@code '} or {@code ’}) belongs to the word only between
 *       two of those characters, so {@code don't} stays one word while
 *       {@code 'quoted'} loses its quotes.</li>
 *   <li><b>Sentence</b> — ends at a run of {@code .}, {@code !} or {@code ?}
 *       followed by whitespace or the end of the text, and only when a word
 *       character has appeared since the previous sentence ended. That keeps
 *       {@code 3.14} intact and stops a leading {@code ...} from counting.</li>
 *   <li><b>Character</b> — one Unicode code point, so an emoji counts once and
 *       Korean text counts per syllable rather than per UTF-16 unit.</li>
 *   <li><b>Whitespace</b> — exactly the six ASCII whitespace characters. A
 *       fixed set keeps the three language versions comparable, since
 *       {@code Character.isWhitespace} and C's {@code isspace} disagree.</li>
 * </ul>
 *
 * <p>Every method works on code points via
 * {@link String#codePoints()}, never on {@code char} values, which is what
 * makes the character count match the Python version.
 */
public final class TextAnalyzer {

    /** Allowed sentence terminators. */
    private static final String TERMINATORS = ".!?";

    /** Apostrophes that may join two halves of a word. */
    private static final String APOSTROPHES = "'\u2019";

    /** The six ASCII whitespace characters. */
    private static final String WHITESPACE = " \t\n\r\f\u000B";

    /** Joining characters that belong to a word without being letters. */
    private static final String JOINERS = "_";

    private TextAnalyzer() {
        // utility class
    }

    /** True for letters, decimal digits and {@code _} — the characters of a word. */
    public static boolean isWordChar(int codePoint) {
        return Character.isLetter(codePoint)
                || Character.isDigit(codePoint)
                || JOINERS.indexOf(codePoint) >= 0;
    }

    /** True for the apostrophes that may sit inside a word. */
    public static boolean isApostrophe(int codePoint) {
        return APOSTROPHES.indexOf(codePoint) >= 0;
    }

    /** True for {@code .}, {@code !} and {@code ?}. */
    public static boolean isTerminator(int codePoint) {
        return TERMINATORS.indexOf(codePoint) >= 0;
    }

    /** True for the six ASCII whitespace characters. */
    public static boolean isSpace(int codePoint) {
        return WHITESPACE.indexOf(codePoint) >= 0;
    }

    /**
     * Splits {@code text} into words (see the class documentation for the rule).
     *
     * @return the words in order of appearance; never {@code null}
     */
    public static List<String> tokenize(String text) {
        int[] codePoints = text.codePoints().toArray();
        List<String> tokens = new ArrayList<>();
        int length = codePoints.length;
        int index = 0;

        while (index < length) {
            if (!isWordChar(codePoints[index])) {
                index++;
                continue;
            }
            int start = index;
            index++;
            while (index < length) {
                if (isWordChar(codePoints[index])) {
                    index++;
                } else if (isApostrophe(codePoints[index])
                        && index + 1 < length
                        && isWordChar(codePoints[index + 1])) {
                    // "don't": the apostrophe sits inside the word, so keep it.
                    index++;
                } else {
                    break;
                }
            }
            tokens.add(new String(codePoints, start, index - start));
        }
        return tokens;
    }

    /** Number of lines in {@code text}. */
    public static long countLines(String text) {
        if (text.isEmpty()) {
            return 0;
        }
        long newlines = text.codePoints().filter(codePoint -> codePoint == '\n').count();
        return text.endsWith("\n") ? newlines : newlines + 1;
    }

    /** Number of sentences in {@code text}, by the rule in the class documentation. */
    public static long countSentences(String text) {
        int[] codePoints = text.codePoints().toArray();
        int length = codePoints.length;
        long sentences = 0;
        boolean hasContent = false;
        int index = 0;

        while (index < length) {
            int codePoint = codePoints[index];
            if (isWordChar(codePoint)) {
                hasContent = true;
                index++;
                continue;
            }
            if (!isTerminator(codePoint)) {
                index++;
                continue;
            }

            int end = index;
            while (end < length && isTerminator(codePoints[end])) {
                end++;
            }
            if (hasContent && (end == length || isSpace(codePoints[end]))) {
                sentences++;
                hasContent = false;
            }
            index = end;
        }

        if (hasContent) {
            sentences++;
        }
        return sentences;
    }

    /** Number of Unicode code points in {@code text}. */
    public static long countCharacters(String text) {
        return text.codePointCount(0, text.length());
    }

    /** Number of bytes in the UTF-8 encoding of {@code text}. */
    public static long countBytes(String text) {
        return text.getBytes(StandardCharsets.UTF_8).length;
    }

    /** Collects every metric of {@code text}. */
    public static TextMetrics measure(String text) {
        return measure(text, tokenize(text));
    }

    /**
     * Collects every metric, reusing tokens the caller already produced so the
     * text is walked once instead of twice.
     */
    public static TextMetrics measure(String text, List<String> tokens) {
        return new TextMetrics(
                countLines(text),
                tokens.size(),
                countCharacters(text),
                countBytes(text),
                countSentences(text));
    }
}
