import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * Day 4 — a strict recursive-descent parser for RFC 8259 JSON.
 *
 * <p>The parser works on an {@code int[]} of Unicode code points, so a column
 * counts one for a Hangul syllable or an emoji — the same arithmetic the
 * Python version gets from {@code str} and the C version from
 * {@code uint32_t[]}. Recursion follows the grammar: a value is a container
 * (which parses nested values) or a scalar.
 *
 * <p>Rules beyond the RFC's minimum, documented in the README: one leading
 * U+FEFF byte-order mark is ignored; duplicate member names in one object are
 * an error; a unicode escape that spells a surrogate must be a complete
 * surrogate pair; and nesting is limited to 256 levels.
 */
public final class JsonParser {

    /** Maximum nesting of containers, root included. */
    public static final int MAX_DEPTH = 256;

    private static final Set<Integer> HEX_DIGITS = Set.of(
            (int) '0', (int) '1', (int) '2', (int) '3', (int) '4',
            (int) '5', (int) '6', (int) '7', (int) '8', (int) '9',
            (int) 'a', (int) 'b', (int) 'c', (int) 'd', (int) 'e', (int) 'f',
            (int) 'A', (int) 'B', (int) 'C', (int) 'D', (int) 'E', (int) 'F');

    private final int[] code;
    private final int length;
    private int pos;
    private int line = 1;
    private int column = 1;

    private JsonParser(int[] code) {
        this.code = code;
        this.length = code.length;
    }

    /**
     * Parses a complete JSON document and returns its root node.
     *
     * <p>A single leading U+FEFF is ignored.
     *
     * @throws JsonException for any document that does not follow the grammar
     */
    public static JsonNode parse(String text) throws JsonException {
        if (text.startsWith("\uFEFF")) {
            text = text.substring(1);
        }
        return new JsonParser(text.codePoints().toArray()).parseDocument();
    }

    private static boolean isDigit(int cp) {
        return cp >= '0' && cp <= '9';
    }

    private static String charLabel(int cp) {
        if (cp < 0x20 || cp == 0x7F) {
            return String.format(Locale.ROOT, "U+%04X", cp);
        }
        return "'" + new String(Character.toChars(cp)) + "'";
    }

    // -- cursor -------------------------------------------------------------

    private boolean atEnd() {
        return pos >= length;
    }

    private int peek() {
        return code[pos];
    }

    private int advance() {
        int cp = code[pos++];
        if (cp == '\r') {
            if (pos < length && code[pos] == '\n') {
                pos++;
            }
            line++;
            column = 1;
        } else if (cp == '\n') {
            line++;
            column = 1;
        } else {
            column++;
        }
        return cp;
    }

    private void skipWhitespace() {
        while (!atEnd()) {
            int cp = peek();
            if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n') {
                advance();
            } else {
                break;
            }
        }
    }

    private JsonException fail(String message) {
        return JsonException.at(line, column, message);
    }

    private JsonException failAt(int errorLine, int errorColumn, String message) {
        return JsonException.at(errorLine, errorColumn, message);
    }

    // -- grammar ------------------------------------------------------------

    private JsonNode parseDocument() throws JsonException {
        skipWhitespace();
        if (atEnd()) {
            throw fail("unexpected end of input where a value was expected.");
        }
        JsonNode value = parseValue(1);
        skipWhitespace();
        if (!atEnd()) {
            throw fail("unexpected character " + charLabel(peek()) + " after the root value.");
        }
        return value;
    }

    private JsonNode parseValue(int depth) throws JsonException {
        if (atEnd()) {
            throw fail("unexpected end of input where a value was expected.");
        }
        int cp = peek();
        if (cp == '{') {
            if (depth > MAX_DEPTH) {
                throw fail("nesting is too deep (limit " + MAX_DEPTH + ").");
            }
            return parseObject(depth);
        }
        if (cp == '[') {
            if (depth > MAX_DEPTH) {
                throw fail("nesting is too deep (limit " + MAX_DEPTH + ").");
            }
            return parseArray(depth);
        }
        if (cp == '"') {
            return new JsonNode.StringNode(parseString());
        }
        if (cp == '-' || isDigit(cp)) {
            return new JsonNode.NumberNode(parseNumber());
        }
        if (cp == 't') {
            parseLiteral("true");
            return new JsonNode.BooleanNode(true);
        }
        if (cp == 'f') {
            parseLiteral("false");
            return new JsonNode.BooleanNode(false);
        }
        if (cp == 'n') {
            parseLiteral("null");
            return new JsonNode.NullNode();
        }
        if (cp == '.') {
            throw fail("invalid number: a number cannot start with '.'.");
        }
        if (cp == '+') {
            throw fail("invalid number: a leading '+' is not allowed.");
        }
        throw fail("expected a value, found " + charLabel(cp) + ".");
    }

    private JsonNode parseObject(int depth) throws JsonException {
        advance(); // {
        List<JsonNode.Member> members = new ArrayList<>();
        Set<String> seen = new HashSet<>();
        boolean afterComma = false;

        skipWhitespace();
        if (atEnd()) {
            throw fail("unexpected end of input in an object.");
        }
        if (peek() == '}') {
            advance();
            return new JsonNode.ObjectNode(members);
        }

        while (true) {
            if (peek() != '"') {
                if (afterComma && peek() == '}') {
                    throw fail("trailing comma in an object is not allowed.");
                }
                if (afterComma) {
                    throw fail("expected a member name in the object, found " + charLabel(peek()) + ".");
                }
                throw fail("expected a member name or '}' in the object, found " + charLabel(peek()) + ".");
            }

            int keyLine = line;
            int keyColumn = column;
            String key = parseString();
            if (seen.contains(key)) {
                throw failAt(keyLine, keyColumn,
                        "duplicate key " + Report.jsonQuote(key) + " in the object.");
            }
            seen.add(key);

            skipWhitespace();
            if (atEnd()) {
                throw fail("unexpected end of input, expected ':'.");
            }
            if (peek() != ':') {
                throw fail("expected ':', found " + charLabel(peek()) + ".");
            }
            advance();

            skipWhitespace();
            JsonNode value = parseValue(depth + 1);
            members.add(new JsonNode.Member(key, value));

            skipWhitespace();
            if (atEnd()) {
                throw fail("unexpected end of input, expected ',' or '}'.");
            }
            int cp = peek();
            if (cp == ',') {
                advance();
                skipWhitespace();
                if (atEnd()) {
                    throw fail("unexpected end of input in an object.");
                }
                afterComma = true;
                continue;
            }
            if (cp == '}') {
                advance();
                return new JsonNode.ObjectNode(members);
            }
            throw fail("expected ',' or '}', found " + charLabel(cp) + ".");
        }
    }

    private JsonNode parseArray(int depth) throws JsonException {
        advance(); // [
        List<JsonNode> elements = new ArrayList<>();
        boolean afterComma = false;

        skipWhitespace();
        if (atEnd()) {
            throw fail("unexpected end of input in an array.");
        }
        if (peek() == ']') {
            advance();
            return new JsonNode.ArrayNode(elements);
        }

        while (true) {
            if (afterComma && peek() == ']') {
                throw fail("trailing comma in an array is not allowed.");
            }
            elements.add(parseValue(depth + 1));

            skipWhitespace();
            if (atEnd()) {
                throw fail("unexpected end of input, expected ',' or ']'.");
            }
            int cp = peek();
            if (cp == ',') {
                advance();
                skipWhitespace();
                if (atEnd()) {
                    throw fail("unexpected end of input in an array.");
                }
                afterComma = true;
                continue;
            }
            if (cp == ']') {
                advance();
                return new JsonNode.ArrayNode(elements);
            }
            throw fail("expected ',' or ']', found " + charLabel(cp) + ".");
        }
    }

    private String parseString() throws JsonException {
        advance(); // opening quote
        StringBuilder out = new StringBuilder();

        while (true) {
            if (atEnd()) {
                throw fail("unterminated string.");
            }
            int cp = peek();
            if (cp == '"') {
                advance();
                return out.toString();
            }
            if (cp == '\\') {
                int escapeLine = line;
                int escapeColumn = column;
                advance();
                if (atEnd()) {
                    throw fail("unterminated string.");
                }
                int escape = peek();
                switch (escape) {
                    case '"' -> {
                        out.append('"');
                        advance();
                    }
                    case '\\' -> {
                        out.append('\\');
                        advance();
                    }
                    case '/' -> {
                        out.append('/');
                        advance();
                    }
                    case 'b' -> {
                        out.append('\b');
                        advance();
                    }
                    case 'f' -> {
                        out.append('\f');
                        advance();
                    }
                    case 'n' -> {
                        out.append('\n');
                        advance();
                    }
                    case 'r' -> {
                        out.append('\r');
                        advance();
                    }
                    case 't' -> {
                        out.append('\t');
                        advance();
                    }
                    case 'u' -> {
                        advance();
                        int value = readHex4(escapeLine, escapeColumn);
                        out.appendCodePoint(decodeUnicodeEscape(value, escapeLine, escapeColumn));
                    }
                    default -> {
                        if (escape < 0x20 || escape == 0x7F) {
                            throw failAt(escapeLine, escapeColumn,
                                    String.format(Locale.ROOT,
                                            "invalid escape sequence: backslash followed by U+%04X.",
                                            escape));
                        }
                        throw failAt(escapeLine, escapeColumn,
                                "invalid escape sequence '\\" + new String(Character.toChars(escape)) + "'.");
                    }
                }
            } else {
                if (cp < 0x20) {
                    throw fail(String.format(Locale.ROOT,
                            "control character U+%04X must be escaped in a string.", cp));
                }
                out.appendCodePoint(cp);
                advance();
            }
        }
    }

    private int readHex4(int escapeLine, int escapeColumn) throws JsonException {
        int value = 0;
        for (int i = 0; i < 4; i++) {
            if (atEnd() || !HEX_DIGITS.contains(peek())) {
                throw failAt(escapeLine, escapeColumn, "invalid Unicode escape sequence.");
            }
            int cp = advance();
            int digit;
            if (cp >= '0' && cp <= '9') {
                digit = cp - '0';
            } else if (cp >= 'a' && cp <= 'f') {
                digit = cp - 'a' + 10;
            } else {
                digit = cp - 'A' + 10;
            }
            value = value * 16 + digit;
        }
        return value;
    }

    private int decodeUnicodeEscape(int value, int escapeLine, int escapeColumn)
            throws JsonException {
        if (value >= 0xD800 && value <= 0xDBFF) {
            if (!(pos + 1 < length && code[pos] == '\\' && code[pos + 1] == 'u')) {
                throw failAt(escapeLine, escapeColumn,
                        "unpaired high surrogate in Unicode escape sequence.");
            }
            int lowLine = line;
            int lowColumn = column;
            advance(); // backslash
            advance(); // u
            int low = readHex4(lowLine, lowColumn);
            if (!(low >= 0xDC00 && low <= 0xDFFF)) {
                throw failAt(escapeLine, escapeColumn,
                        "unpaired high surrogate in Unicode escape sequence.");
            }
            return 0x10000 + ((value - 0xD800) << 10) + (low - 0xDC00);
        }
        if (value >= 0xDC00 && value <= 0xDFFF) {
            throw failAt(escapeLine, escapeColumn,
                    "unpaired low surrogate in Unicode escape sequence.");
        }
        return value;
    }

    private String parseNumber() throws JsonException {
        int start = pos;

        if (peek() == '-') {
            advance();
            if (atEnd() || !isDigit(peek())) {
                throw fail("invalid number: expected a digit after '-'.");
            }
        }
        if (atEnd() || !isDigit(peek())) {
            throw fail("invalid number: expected a digit.");
        }

        if (peek() == '0') {
            advance();
            if (!atEnd() && isDigit(peek())) {
                throw fail("invalid number: leading zeros are not allowed.");
            }
        } else {
            while (!atEnd() && isDigit(peek())) {
                advance();
            }
        }

        if (!atEnd() && peek() == '.') {
            advance();
            if (atEnd() || !isDigit(peek())) {
                throw fail("invalid number: expected a digit after the decimal point.");
            }
            while (!atEnd() && isDigit(peek())) {
                advance();
            }
        }

        if (!atEnd() && (peek() == 'e' || peek() == 'E')) {
            advance();
            if (!atEnd() && (peek() == '+' || peek() == '-')) {
                advance();
            }
            if (atEnd() || !isDigit(peek())) {
                throw fail("invalid number: expected a digit in the exponent.");
            }
            while (!atEnd() && isDigit(peek())) {
                advance();
            }
        }

        return new String(code, start, pos - start);
    }

    private void parseLiteral(String word) throws JsonException {
        int startLine = line;
        int startColumn = column;
        for (int i = 0; i < word.length(); i++) {
            if (atEnd() || peek() != word.charAt(i)) {
                throw failAt(startLine, startColumn, "invalid literal: expected '" + word + "'.");
            }
            advance();
        }
    }
}
