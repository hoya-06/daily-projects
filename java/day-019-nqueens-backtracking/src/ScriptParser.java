import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 19 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 *
 * <p>Numbers are validated at parse time, at their token column:
 * {@code size N} is an integer 1..16; {@code place ROW COL} and
 * {@code remove ROW COL} take 0-based row and column indices 0..15 (whether
 * they fit the current board is checked when the command runs); and
 * {@code list [LIMIT]} takes an integer 1..1000 (omitted means 10). Every
 * number must be decimal digits only (leading zeros are allowed).
 */
public final class ScriptParser {

    /** Largest board size accepted by {@code size}. */
    public static final long MAX_SIZE = 16;

    /** Largest 0-based row/column index accepted at parse time. */
    public static final long MAX_INDEX = MAX_SIZE - 1;

    /** Largest LIMIT accepted by {@code list}. */
    public static final long MAX_LIST_LIMIT = 1000;

    /** LIMIT of {@code list} when omitted. */
    public static final int DEFAULT_LIST_LIMIT = 10;

    /** Command name → exact number of arguments, or -1 for 0..1 optional. */
    private static final Map<String, Integer> ARITY = Map.ofEntries(
            Map.entry("size", 1),
            Map.entry("place", 2),
            Map.entry("remove", 2),
            Map.entry("solve", 0),
            Map.entry("count", 0),
            Map.entry("list", -1),
            Map.entry("dump", 0),
            Map.entry("clear", 0));

    private ScriptParser() {
        // utility class
    }

    private record Token(String text, int column) {
    }

    private static List<Token> tokens(String text, int start) {
        List<Token> result = new ArrayList<>();
        int index = start;
        int length = text.length();
        while (true) {
            while (index < length && isBlank(text.charAt(index))) {
                index++;
            }
            if (index >= length) {
                return result;
            }
            int tokenStart = index;
            while (index < length && !isBlank(text.charAt(index))) {
                index++;
            }
            int column = text.codePointCount(0, tokenStart) + 1;
            result.add(new Token(text.substring(tokenStart, index), column));
        }
    }

    private static boolean isBlank(char c) {
        return c == ' ' || c == '\t';
    }

    /**
     * Parses a non-negative decimal integer no larger than {@code limit}, or
     * throws {@link ScriptException}.
     */
    public static long parseNonNegative(String token, String what, long limit, int line,
            int column) throws ScriptException {
        if (token.isEmpty()) {
            throw new ScriptException(line, column,
                    "invalid " + what + " '" + token + "': expected a non-negative integer.");
        }
        for (int index = 0; index < token.length(); index++) {
            char c = token.charAt(index);
            if (c < '0' || c > '9') {
                throw new ScriptException(line, column, "invalid " + what + " '" + token
                        + "': expected a non-negative integer.");
            }
        }
        long value = 0;
        for (int index = 0; index < token.length(); index++) {
            int digit = token.charAt(index) - '0';
            if (value > (limit - digit) / 10) {
                throw new ScriptException(line, column,
                        "invalid " + what + " '" + token + "': exceeds " + limit + ".");
            }
            value = value * 10 + digit;
        }
        return value;
    }

    /** Parses the board size of {@code size N}: an integer 1..16. */
    public static int parseSize(String token, int line, int column) throws ScriptException {
        long value = parseNonNegative(token, "size", MAX_SIZE, line, column);
        if (value < 1) {
            throw new ScriptException(line, column,
                    "invalid size '" + token + "': must be at least 1.");
        }
        return (int) value;
    }

    /** Parses a 0-based row or column index 0..15 at parse time. */
    public static int parseIndex(String token, String what, int line, int column)
            throws ScriptException {
        return (int) parseNonNegative(token, what, MAX_INDEX, line, column);
    }

    /** Parses the LIMIT of {@code list [LIMIT]}: an integer 1..1000. */
    public static int parseLimit(String token, int line, int column) throws ScriptException {
        long value = parseNonNegative(token, "limit", MAX_LIST_LIMIT, line, column);
        if (value < 1) {
            throw new ScriptException(line, column,
                    "invalid limit '" + token + "': must be at least 1.");
        }
        return (int) value;
    }

    /**
     * Parses one line, returning {@code null} for a blank or comment line.
     *
     * @throws ScriptException when the line is malformed
     */
    public static Op parseLine(String text, int line) throws ScriptException {
        int index = 0;
        int length = text.length();
        while (index < length && isBlank(text.charAt(index))) {
            index++;
        }
        if (index >= length || text.charAt(index) == '#') {
            return null;
        }

        int commandStart = index;
        while (index < length && !isBlank(text.charAt(index))) {
            index++;
        }
        String command = text.substring(commandStart, index);
        int commandColumn = text.codePointCount(0, commandStart) + 1;
        int commandWidth = command.codePointCount(0, command.length());

        Integer arity = ARITY.get(command);
        if (arity == null) {
            throw new ScriptException(line, commandColumn, "unknown command '" + command + "'.");
        }

        List<Token> arguments = tokens(text, index);
        if (arity == -1) {
            // list [LIMIT]: zero or one token.
            if (arguments.size() > 1) {
                Token extra = arguments.get(1);
                throw new ScriptException(line, extra.column(),
                        "unexpected argument '" + extra.text() + "'.");
            }
            if (arguments.isEmpty()) {
                return Op.number(command, line, commandColumn, DEFAULT_LIST_LIMIT);
            }
            Token token = arguments.get(0);
            int limit = parseLimit(token.text(), line, token.column());
            return Op.number(command, line, commandColumn, limit);
        }
        if (arguments.size() < arity) {
            int column = commandColumn + commandWidth;
            String message = arity == 1
                    ? command + " requires an argument."
                    : command + " requires " + arity + " arguments.";
            throw new ScriptException(line, column, message);
        }
        if (arguments.size() > arity) {
            Token extra = arguments.get(arity);
            throw new ScriptException(line, extra.column(),
                    "unexpected argument '" + extra.text() + "'.");
        }
        if (command.equals("size")) {
            Token token = arguments.get(0);
            int size = parseSize(token.text(), line, token.column());
            return Op.number(command, line, commandColumn, size);
        }
        if (command.equals("place") || command.equals("remove")) {
            Token rowToken = arguments.get(0);
            Token colToken = arguments.get(1);
            int row = parseIndex(rowToken.text(), "row", line, rowToken.column());
            int col = parseIndex(colToken.text(), "column", line, colToken.column());
            return Op.position(command, line, commandColumn, row, col);
        }
        return Op.plain(command, line, commandColumn);
    }

    /** Parses every line; the first problem stops the parse. */
    public static List<Op> parse(List<String> lines) throws ScriptException {
        List<Op> ops = new ArrayList<>();
        for (int index = 0; index < lines.size(); index++) {
            Op op = parseLine(lines.get(index), index + 1);
            if (op != null) {
                ops.add(op);
            }
        }
        return ops;
    }
}
