import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 16 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 *
 * <p>Every command takes an exact number of arguments. {@code add NAME WEIGHT
 * VALUE} validates WEIGHT and VALUE as non-negative int64 integers (at most
 * 9223372036854775807); {@code solve CAPACITY} and {@code table CAPACITY}
 * validate CAPACITY as a non-negative integer of at most 1000000. An invalid
 * number is a syntax error at the token's column.
 */
public final class ScriptParser {

    /** Largest weight or value accepted by {@code add}: 2^63 - 1. */
    public static final long MAX_VALUE = 9223372036854775807L;

    /** Largest capacity accepted by {@code solve} and {@code table}. */
    public static final long MAX_CAPACITY = 1000000L;

    private static final Map<String, Integer> ARITY = Map.ofEntries(
            Map.entry("add", 3),
            Map.entry("remove", 1),
            Map.entry("solve", 1),
            Map.entry("table", 1),
            Map.entry("items", 0),
            Map.entry("size", 0),
            Map.entry("empty", 0),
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

    /** Parses a non-negative int64 weight. */
    public static long parseWeight(String token, int line, int column) throws ScriptException {
        return parseNonNegative(token, "weight", MAX_VALUE, line, column);
    }

    /** Parses a non-negative int64 value. */
    public static long parseValue(String token, int line, int column) throws ScriptException {
        return parseNonNegative(token, "value", MAX_VALUE, line, column);
    }

    /** Parses a capacity up to 1000000 into an int. */
    public static int parseCapacity(String token, int line, int column) throws ScriptException {
        return (int) parseNonNegative(token, "capacity", MAX_CAPACITY, line, column);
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
        if (arity == 0) {
            return Op.plain(command, line, commandColumn);
        }
        if (command.equals("add")) {
            Token weightToken = arguments.get(1);
            Token valueToken = arguments.get(2);
            long weight = parseWeight(weightToken.text(), line, weightToken.column());
            long value = parseValue(valueToken.text(), line, valueToken.column());
            return Op.add(line, commandColumn, arguments.get(0).text(), weight, value);
        }
        if (command.equals("solve") || command.equals("table")) {
            Token capacityToken = arguments.get(0);
            int capacity = parseCapacity(capacityToken.text(), line, capacityToken.column());
            return Op.capacity(command, line, commandColumn, capacity);
        }
        return Op.named(command, line, commandColumn, arguments.get(0).text());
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
