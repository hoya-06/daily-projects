import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * Day 5 — a strict line-by-line parser for the INI dialect of the day.
 *
 * <p>One file is parsed into a {@link Document}: the assignments it makes, in the
 * order they were written, each carrying the section it lands in. Nothing is
 * merged and nothing is overridden here — that is {@link Config}'s job — but
 * everything one file must get right is decided here:
 *
 * <ul>
 *   <li>lines are split on {@code \r\n}, bare {@code \r} or {@code \n}, and a
 *       position is reported as {@code line N, column M} counting code points;
 *   <li>blank lines and whole-line comments ({@code #} or {@code ;} as the first
 *       non-blank character) are ignored, and a comment is never stripped from
 *       the end of another line, so a {@code #} inside a value belongs to it;
 *   <li>a key before the first section header belongs to the global section,
 *       whose name is the empty string;
 *   <li>sections and keys must not be defined twice in one file;
 *   <li>a quoted value is a string and may be followed only by blanks.
 * </ul>
 */
public final class IniParser {

    /** The blank characters a line may be indented with. */
    private static final String BLANKS = " \t";

    /** Characters that start a whole-line comment. */
    private static final String COMMENT_STARTS = "#;";

    private static final String HEX_DIGITS = "0123456789abcdefABCDEF";

    private IniParser() {
        // utility class
    }

    /** One {@code key = value} line: where it was, and what it sets. */
    public record Assignment(String section, String key, Value value, int line, int column) {
    }

    /** One parsed file: its display name and its assignments in file order. */
    public record Document(String source, List<Assignment> assignments) {
    }

    /**
     * Splits {@code text} into lines on {@code \r\n}, bare {@code \r} or {@code \n}.
     *
     * <p>The terminators are not part of the lines and a final terminator does not
     * start an empty last line, so {@code "a\n"} has one line and {@code "a"} has
     * one line too.
     */
    public static List<String> splitLines(String text) {
        List<String> lines = new ArrayList<>();
        int start = 0;
        int index = 0;
        int length = text.length();

        while (index < length) {
            char character = text.charAt(index);
            if (character == '\r') {
                lines.add(text.substring(start, index));
                index++;
                if (index < length && text.charAt(index) == '\n') {
                    index++;
                }
                start = index;
            } else if (character == '\n') {
                lines.add(text.substring(start, index));
                index++;
                start = index;
            } else {
                index++;
            }
        }

        if (start < length) {
            lines.add(text.substring(start));
        }
        return lines;
    }

    /** How a character is shown inside an error message. */
    static String charLabel(char character) {
        if (isControl(character)) {
            return String.format("U+%04X", (int) character);
        }
        return "'" + character + "'";
    }

    private static boolean isControl(char character) {
        return character < 0x20 || character == 0x7F;
    }

    private static boolean isBlank(char character) {
        return character == ' ' || character == '\t';
    }

    private static String trimBlanks(String text) {
        int start = 0;
        int end = text.length();
        while (start < end && isBlank(text.charAt(start))) {
            start++;
        }
        while (end > start && isBlank(text.charAt(end - 1))) {
            end--;
        }
        return text.substring(start, end);
    }

    /**
     * Parses one decoded file into a {@link Document}.
     *
     * @throws IniException for the first line that breaks a rule
     */
    public static Document parse(String text, String source) throws IniException {
        List<Assignment> assignments = new ArrayList<>();
        String section = "";
        Set<String> seenSections = new HashSet<>();
        Set<String> seenKeys = new HashSet<>();

        List<String> lines = splitLines(text);
        for (int number = 1; number <= lines.size(); number++) {
            String line = lines.get(number - 1);
            LineParser parser = new LineParser(source, number, line);
            int start = parser.skipBlanks(0);

            if (start >= line.length() || COMMENT_STARTS.indexOf(line.charAt(start)) >= 0) {
                continue;
            }

            if (line.charAt(start) == '[') {
                String name = parser.parseSection(start);
                if (!seenSections.add(name)) {
                    throw parser.fail(start, "section \"" + name + "\" is already defined.");
                }
                section = name;
                continue;
            }

            Assignment assignment = parser.parsePair(start, section);
            if (!seenKeys.add(section + "\u0000" + assignment.key())) {
                String where = section.isEmpty()
                        ? "the global section"
                        : "section \"" + section + "\"";
                throw parser.fail(start,
                        "duplicate key \"" + assignment.key() + "\" in " + where + ".");
            }
            assignments.add(assignment);
        }

        return new Document(source, assignments);
    }

    /** The rules for one line, with the position needed to report an error. */
    private static final class LineParser {

        private final String source;
        private final int number;
        private final String line;

        LineParser(String source, int number, String line) {
            this.source = source;
            this.number = number;
            this.line = line;
        }

        /** An error at a UTF-16 index of this line, reported as a code-point column. */
        IniException fail(int index, String message) {
            return IniException.at(source, number, line.codePointCount(0, index) + 1, message);
        }

        int skipBlanks(int index) {
            while (index < line.length() && isBlank(line.charAt(index))) {
                index++;
            }
            return index;
        }

        /** Parses {@code [name]}; returns the section name. */
        String parseSection(int start) throws IniException {
            int close = line.indexOf(']', start + 1);
            if (close < 0) {
                throw fail(start, "section header is missing its closing ']'.");
            }

            String raw = line.substring(start + 1, close);
            for (int step = 0; step < raw.length(); step++) {
                char character = raw.charAt(step);
                if (isControl(character)) {
                    throw fail(start + 1 + step,
                            "invalid control character " + charLabel(character)
                                    + " in a section name.");
                }
            }

            String name = trimBlanks(raw);
            if (name.isEmpty()) {
                throw fail(start, "section header has an empty name.");
            }

            int after = skipBlanks(close + 1);
            if (after < line.length()) {
                throw fail(after, "unexpected text after a section header.");
            }
            return name;
        }

        /** Parses {@code key = value} starting at {@code start}. */
        Assignment parsePair(int start, String section) throws IniException {
            int equals = line.indexOf('=', start);
            if (equals < 0) {
                throw fail(start, "a key/value line needs an '='.");
            }

            int keyEnd = equals;
            while (keyEnd > start && isBlank(line.charAt(keyEnd - 1))) {
                keyEnd--;
            }
            if (keyEnd == start) {
                throw fail(equals, "missing key before '='.");
            }

            for (int index = start; index < keyEnd; index++) {
                char character = line.charAt(index);
                if (isBlank(character)) {
                    throw fail(index, "whitespace is not allowed inside a key.");
                }
                if (character == '[' || character == ']' || character == '.') {
                    throw fail(index, "a key must not contain " + charLabel(character) + ".");
                }
                if (isControl(character)) {
                    throw fail(index,
                            "invalid control character " + charLabel(character) + " in a key.");
                }
            }

            String key = line.substring(start, keyEnd);
            Value value = parseValue(skipBlanks(equals + 1));
            return new Assignment(section, key, value, number, line.codePointCount(0, start) + 1);
        }

        /** Parses the value part of a key/value line, blanks already skipped. */
        private Value parseValue(int start) throws IniException {
            if (start >= line.length()) {
                return Value.string("");
            }

            char first = line.charAt(start);
            if (first == '"' || first == '\'') {
                return Value.string(parseString(start));
            }

            int end = line.length();
            while (end > start && isBlank(line.charAt(end - 1))) {
                end--;
            }
            for (int index = start; index < end; index++) {
                char character = line.charAt(index);
                if (isControl(character) && character != '\t') {
                    throw fail(index,
                            "invalid control character " + charLabel(character)
                                    + " inside a value.");
                }
            }
            return Value.infer(line.substring(start, end));
        }

        /**
         * Parses a quoted value starting at {@code start}.
         *
         * <p>A double-quoted value honours backslash escapes; a single-quoted one
         * is literal, which is the place for a Windows path or other text that
         * should not be escaped.
         */
        private String parseString(int start) throws IniException {
            char quote = line.charAt(start);
            StringBuilder pieces = new StringBuilder();
            int index = start + 1;

            while (index < line.length()) {
                char character = line.charAt(index);

                if (character == quote) {
                    index++;
                    checkAfterQuote(index);
                    return pieces.toString();
                }

                if (quote == '"' && character == '\\') {
                    index = parseEscape(index, pieces);
                    continue;
                }

                if (isControl(character)) {
                    throw fail(index,
                            "invalid control character " + charLabel(character)
                                    + " inside a string.");
                }
                pieces.append(character);
                index++;
            }

            throw fail(start, "unterminated string.");
        }

        /** Nothing but blanks may follow the closing quote. */
        private void checkAfterQuote(int index) throws IniException {
            int after = skipBlanks(index);
            if (after < line.length()) {
                throw fail(after, "unexpected text after a closing quote.");
            }
        }

        /** Parses one {@code \...} escape and returns the index after it. */
        private int parseEscape(int index, StringBuilder pieces) throws IniException {
            if (index + 1 >= line.length()) {
                throw fail(index, "unterminated string.");
            }

            char kind = line.charAt(index + 1);
            switch (kind) {
                case '\\' -> pieces.append('\\');
                case '"' -> pieces.append('"');
                case '\'' -> pieces.append('\'');
                case 'n' -> pieces.append('\n');
                case 'r' -> pieces.append('\r');
                case 't' -> pieces.append('\t');
                case '0' -> pieces.append('\0');
                case 'u' -> {
                    return parseUnicodeEscape(index, pieces);
                }
                default -> throw fail(index, "unknown escape '\\" + kind + "'.");
            }
            return index + 2;
        }

        /** Parses a backslash-u escape of four hex digits, combining a surrogate pair. */
        private int parseUnicodeEscape(int index, StringBuilder pieces) throws IniException {
            int high = readHex(index, index + 2);
            if (high >= 0xD800 && high <= 0xDBFF) {
                if (!line.startsWith("\\u", index + 6)) {
                    throw fail(index, "a high surrogate escape must be followed by a low "
                            + "surrogate escape.");
                }
                int low = readHex(index, index + 8);
                if (low < 0xDC00 || low > 0xDFFF) {
                    throw fail(index, "a high surrogate escape must be followed by a low "
                            + "surrogate escape.");
                }
                pieces.appendCodePoint(0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00));
                return index + 12;
            }
            if (high >= 0xDC00 && high <= 0xDFFF) {
                throw fail(index, "a low surrogate escape must follow a high surrogate escape.");
            }
            pieces.append((char) high);
            return index + 6;
        }

        /** Reads the four hex digits of a backslash-u escape that start at {@code digits}. */
        private int readHex(int escapeIndex, int digits) throws IniException {
            if (digits + 4 > line.length()) {
                throw fail(escapeIndex, "an escape needs four hexadecimal digits: '\\uXXXX'.");
            }
            int value = 0;
            for (int offset = 0; offset < 4; offset++) {
                char character = line.charAt(digits + offset);
                int digit = HEX_DIGITS.indexOf(character);
                if (digit < 0) {
                    throw fail(escapeIndex,
                            "an escape needs four hexadecimal digits: '\\uXXXX'.");
                }
                value = value * 16 + (digit < 16 ? digit : digit - 6);
            }
            return value;
        }
    }
}
