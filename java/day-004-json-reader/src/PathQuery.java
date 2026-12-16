import java.util.ArrayList;
import java.util.List;

/**
 * Day 4 — the {@code --path} query language: parsing a path and walking the tree.
 *
 * <p>A path is a non-empty sequence of segments: a key is one or more code
 * points other than {@code .}, {@code [} and {@code ]}; an index is
 * {@code [} digits {@code ]}, at most 2147483647. Segments are joined with
 * {@code .} or by adjacency: {@code user.name}, {@code items[0].price},
 * {@code [2]}, {@code a[0][1]}. Path positions in error messages count code
 * points from 1, like the parser's positions.
 */
public final class PathQuery {

    /** Largest index a path may name. */
    public static final int MAX_INDEX = 2147483647;

    /** One step of a path. */
    public interface Segment {
    }

    /** One object member name. */
    public record Key(String name) implements Segment {
    }

    /** One array position. */
    public record Index(int position) implements Segment {
    }

    private PathQuery() {
        // utility class
    }

    /** The path does not follow the path grammar. */
    public static final class SyntaxException extends Exception {
        private static final long serialVersionUID = 1L;

        public SyntaxException(String message) {
            super(message);
        }
    }

    /** A well-formed path does not lead to a value in the document. */
    public static final class LookupException extends Exception {
        private static final long serialVersionUID = 1L;

        public LookupException(String message) {
            super(message);
        }
    }

    private static boolean isDigit(int cp) {
        return cp >= '0' && cp <= '9';
    }

    private static boolean isDelimiter(int cp) {
        return cp == '.' || cp == '[' || cp == ']';
    }

    private static SyntaxException syntaxError(String path, String detail) {
        return new SyntaxException("invalid path '" + path + "': " + detail);
    }

    private static String charText(int cp) {
        return new String(Character.toChars(cp));
    }

    /** Turns a path string into segments. */
    public static List<Segment> parse(String path) throws SyntaxException {
        if (path.isEmpty()) {
            throw syntaxError(path, "the path must not be empty.");
        }
        int[] code = path.codePoints().toArray();
        int length = code.length;
        List<Segment> segments = new ArrayList<>();
        int position;

        if (code[0] == '[') {
            position = parseIndex(code, 0, path, segments);
        } else if (code[0] == '.') {
            throw syntaxError(path, "empty key at position 1.");
        } else if (code[0] == ']') {
            throw syntaxError(path, "unexpected ']' at position 1.");
        } else {
            position = parseKey(code, 0, path, segments);
        }

        while (position < length) {
            int cp = code[position];
            if (cp == '.') {
                int keyStart = position + 1;
                if (keyStart >= length || isDelimiter(code[keyStart])) {
                    throw syntaxError(path, "empty key at position " + (keyStart + 1) + ".");
                }
                position = parseKey(code, keyStart, path, segments);
            } else if (cp == '[') {
                position = parseIndex(code, position, path, segments);
            } else {
                throw syntaxError(path,
                        "unexpected '" + charText(cp) + "' at position " + (position + 1) + ".");
            }
        }
        return segments;
    }

    private static int parseKey(int[] code, int start, String path, List<Segment> segments)
            throws SyntaxException {
        int position = start;
        while (position < code.length && !isDelimiter(code[position])) {
            position++;
        }
        segments.add(new Key(new String(code, start, position - start)));
        return position;
    }

    private static int parseIndex(int[] code, int openPosition, String path, List<Segment> segments)
            throws SyntaxException {
        int position = openPosition + 1;
        if (position >= code.length) {
            throw syntaxError(path, "unterminated index at position " + (openPosition + 1) + ".");
        }
        if (!isDigit(code[position])) {
            throw syntaxError(path, "expected a digit at position " + (position + 1) + ".");
        }
        int digitsStart = position;
        long value = 0;
        while (position < code.length && isDigit(code[position])) {
            value = value * 10 + (code[position] - '0');
            if (value > MAX_INDEX) {
                throw syntaxError(path, "index is too large at position " + (digitsStart + 1) + ".");
            }
            position++;
        }
        if (position >= code.length) {
            throw syntaxError(path, "unterminated index at position " + (openPosition + 1) + ".");
        }
        if (code[position] != ']') {
            throw syntaxError(path,
                    "unexpected '" + charText(code[position]) + "' in index at position "
                            + (position + 1) + ".");
        }
        segments.add(new Index((int) value));
        return position + 1;
    }

    /** Walks {@code root} along {@code segments}. */
    public static JsonNode lookup(JsonNode root, List<Segment> segments, String pathText)
            throws LookupException {
        JsonNode node = root;
        for (Segment segment : segments) {
            if (segment instanceof Key key) {
                if (!(node instanceof JsonNode.ObjectNode object)) {
                    throw new LookupException("path '" + pathText + "': cannot look up key "
                            + Report.jsonQuote(key.name()) + " on a value of type " + node.kind() + ".");
                }
                JsonNode found = null;
                for (JsonNode.Member member : object.members()) {
                    if (member.key().equals(key.name())) {
                        found = member.value();
                        break;
                    }
                }
                if (found == null) {
                    throw new LookupException("path '" + pathText + "': key "
                            + Report.jsonQuote(key.name()) + " was not found.");
                }
                node = found;
            } else if (segment instanceof Index index) {
                if (!(node instanceof JsonNode.ArrayNode array)) {
                    throw new LookupException("path '" + pathText + "': cannot look up index ["
                            + index.position() + "] on a value of type " + node.kind() + ".");
                }
                if (index.position() >= array.elements().size()) {
                    throw new LookupException("path '" + pathText + "': index " + index.position()
                            + " is out of range (array length " + array.elements().size() + ").");
                }
                node = array.elements().get(index.position());
            }
        }
        return node;
    }

    /** Rebuilds a path from its segments; used by tests and error messages. */
    public static String formatSegments(List<Segment> segments) {
        StringBuilder out = new StringBuilder();
        for (int index = 0; index < segments.size(); index++) {
            Segment segment = segments.get(index);
            if (segment instanceof Key key) {
                if (index > 0) {
                    out.append('.');
                }
                out.append(key.name());
            } else if (segment instanceof Index position) {
                out.append('[').append(position.position()).append(']');
            }
        }
        return out.toString();
    }
}
