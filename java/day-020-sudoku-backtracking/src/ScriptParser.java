import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 20 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 *
 * <p>Numbers are validated at parse time, at their token column:
 * {@code ROW} and {@code COL} are 0-based cell indices 0..8, {@code VALUE} is
 * a digit 1..9, and {@code count [LIMIT]} takes an integer 1..10000 (omitted
 * means 1000). Every number must be decimal digits only (leading zeros are
 * allowed).
 *
 * <p>{@code puzzle STR} takes one token, exactly 81 characters of {@code 1}-
 * {@code 9} and {@code 0} or {@code .} for an empty cell (no quotes or
 * escapes). Its length and characters are validated at parse time, at the
 * token column; whether the givens conflict is checked when the command runs.
 */
public final class ScriptParser {

    /** Current grid side. */
    public static final int GRID = 9;

    /** Number of cells on the board. */
    public static final int CELL_COUNT = 81;

    /** Largest 0-based row/column index accepted at parse time. */
    public static final long MAX_INDEX = GRID - 1;

    /** Largest VALUE accepted by {@code set}. */
    public static final long MAX_VALUE = 9;

    /** Largest LIMIT accepted by {@code count}. */
    public static final long MAX_COUNT_LIMIT = 10000;

    /** LIMIT of {@code count} when omitted. */
    public static final int DEFAULT_COUNT_LIMIT = 1000;

    /** Command name → exact number of arguments, or -1 for 0..1 optional. */
    private static final Map<String, Integer> ARITY = Map.ofEntries(
            Map.entry("set", 3),
            Map.entry("unset", 2),
            Map.entry("puzzle", 1),
            Map.entry("candidates", 2),
            Map.entry("solve", 0),
            Map.entry("count", -1),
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
            if (value > limit / 10 || (value == limit / 10 && digit > limit % 10)) {
                throw new ScriptException(line, column,
                        "invalid " + what + " '" + token + "': exceeds " + limit + ".");
            }
            value = value * 10 + digit;
        }
        return value;
    }

    /** Parses a 0-based row or column index 0..8 at parse time. */
    public static int parseIndex(String token, String what, int line, int column)
            throws ScriptException {
        return (int) parseNonNegative(token, what, MAX_INDEX, line, column);
    }

    /** Parses the VALUE of {@code set ROW COL VALUE}: an integer 1..9. */
    public static int parseValue(String token, int line, int column) throws ScriptException {
        long value = parseNonNegative(token, "value", MAX_VALUE, line, column);
        if (value < 1) {
            throw new ScriptException(line, column,
                    "invalid value '" + token + "': must be at least 1.");
        }
        return (int) value;
    }

    /** Parses the LIMIT of {@code count [LIMIT]}: an integer 1..10000. */
    public static int parseLimit(String token, int line, int column) throws ScriptException {
        long value = parseNonNegative(token, "limit", MAX_COUNT_LIMIT, line, column);
        if (value < 1) {
            throw new ScriptException(line, column,
                    "invalid limit '" + token + "': must be at least 1.");
        }
        return (int) value;
    }

    /** Parses the 81-character puzzle string into 81 cell digits. */
    public static int[] parsePuzzle(String token, int line, int column) throws ScriptException {
        int count = token.codePointCount(0, token.length());
        if (count != CELL_COUNT) {
            throw new ScriptException(line, column,
                    "invalid puzzle: expected " + CELL_COUNT + " characters, got " + count + ".");
        }
        int[] digits = new int[CELL_COUNT];
        int offset = 0;
        for (int position = 1; position <= CELL_COUNT; position++) {
            int codePoint = token.codePointAt(offset);
            offset += Character.charCount(codePoint);
            if (codePoint == '0' || codePoint == '.') {
                digits[position - 1] = 0;
            } else if (codePoint >= '1' && codePoint <= '9') {
                digits[position - 1] = codePoint - '0';
            } else {
                String shown = new String(Character.toChars(codePoint));
                throw new ScriptException(line, column,
                        "invalid puzzle: unexpected character '" + shown
                                + "' at position " + position + ".");
            }
        }
        return digits;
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
            // count [LIMIT]: zero or one token.
            if (arguments.size() > 1) {
                Token extra = arguments.get(1);
                throw new ScriptException(line, extra.column(),
                        "unexpected argument '" + extra.text() + "'.");
            }
            if (arguments.isEmpty()) {
                return Op.number(command, line, commandColumn, DEFAULT_COUNT_LIMIT);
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
        if (command.equals("set")) {
            Token rowToken = arguments.get(0);
            Token colToken = arguments.get(1);
            Token valueToken = arguments.get(2);
            int row = parseIndex(rowToken.text(), "row", line, rowToken.column());
            int col = parseIndex(colToken.text(), "column", line, colToken.column());
            int value = parseValue(valueToken.text(), line, valueToken.column());
            return Op.set(command, line, commandColumn, row, col, value);
        }
        if (command.equals("unset") || command.equals("candidates")) {
            Token rowToken = arguments.get(0);
            Token colToken = arguments.get(1);
            int row = parseIndex(rowToken.text(), "row", line, rowToken.column());
            int col = parseIndex(colToken.text(), "column", line, colToken.column());
            return Op.cell(command, line, commandColumn, row, col);
        }
        if (command.equals("puzzle")) {
            Token token = arguments.get(0);
            int[] digits = parsePuzzle(token.text(), line, token.column());
            return Op.puzzle(command, line, commandColumn, digits);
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
