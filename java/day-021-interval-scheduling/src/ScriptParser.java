import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 021 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 *
 * <p>Line grammar:
 *
 * <pre>
 *   add NAME START END [WEIGHT]
 *   remove NAME
 *   schedule
 *   weighted
 *   merge
 *   dump
 *   clear
 * </pre>
 *
 * <p>Every interval name is a single non-blank token. START and END are
 * non-negative decimal integers of at most 9223372036854775807 (2^63 - 1) and
 * {@code START < END} is validated at parse time at the END token's column.
 * WEIGHT is a non-negative decimal integer of at most 2^63 - 1, default 1.
 * Leading zeros are allowed; any other character is a syntax error at the
 * column of the token.
 */
public final class ScriptParser {

    /** Largest endpoint or weight accepted: 2^63 - 1. */
    public static final long MAX_VALUE = 9223372036854775807L;

    /** Weight of an interval added without one. */
    public static final long DEFAULT_WEIGHT = 1L;

    /** Command name → {minimum arguments, maximum arguments}. */
    private static final Map<String, int[]> ARITY = Map.of(
            "add", new int[] {3, 4},
            "remove", new int[] {1, 1},
            "schedule", new int[] {0, 0},
            "weighted", new int[] {0, 0},
            "merge", new int[] {0, 0},
            "dump", new int[] {0, 0},
            "clear", new int[] {0, 0});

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

    /** Parses START: a non-negative int64 (0..9223372036854775807). */
    public static long parseStart(String token, int line, int column) throws ScriptException {
        return parseNonNegative(token, "start", MAX_VALUE, line, column);
    }

    /** Parses END: a non-negative int64 (0..9223372036854775807). */
    public static long parseEnd(String token, int line, int column) throws ScriptException {
        return parseNonNegative(token, "end", MAX_VALUE, line, column);
    }

    /** Parses WEIGHT: a non-negative int64 (0..9223372036854775807). */
    public static long parseWeight(String token, int line, int column) throws ScriptException {
        return parseNonNegative(token, "weight", MAX_VALUE, line, column);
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

        int[] arity = ARITY.get(command);
        if (arity == null) {
            throw new ScriptException(line, commandColumn, "unknown command '" + command + "'.");
        }

        int minimum = arity[0];
        int maximum = arity[1];
        List<Token> arguments = tokens(text, index);
        if (arguments.size() < minimum) {
            int column = commandColumn + commandWidth;
            String message = minimum == 1
                    ? command + " requires an argument."
                    : command + " requires " + minimum + " arguments.";
            throw new ScriptException(line, column, message);
        }
        if (arguments.size() > maximum) {
            Token extra = arguments.get(maximum);
            throw new ScriptException(line, extra.column(),
                    "unexpected argument '" + extra.text() + "'.");
        }

        if (command.equals("add")) {
            Token nameToken = arguments.get(0);
            Token startToken = arguments.get(1);
            Token endToken = arguments.get(2);
            long start = parseStart(startToken.text(), line, startToken.column());
            long end = parseEnd(endToken.text(), line, endToken.column());
            long weight = DEFAULT_WEIGHT;
            if (arguments.size() == 4) {
                Token weightToken = arguments.get(3);
                weight = parseWeight(weightToken.text(), line, weightToken.column());
            }
            if (start >= end) {
                throw new ScriptException(line, endToken.column(),
                        "invalid interval: start " + start + " must be less than end " + end
                                + ".");
            }
            return Op.interval(command, line, commandColumn, nameToken.text(), start, end,
                    weight);
        }
        if (command.equals("remove")) {
            return Op.named(command, line, commandColumn, arguments.get(0).text());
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
