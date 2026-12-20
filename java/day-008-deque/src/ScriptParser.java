import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 8 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 */
public final class ScriptParser {

    /** Largest accepted {@code get} index and {@code --capacity} value. */
    public static final int MAX_INDEX = 1_000_000;

    private static final Map<String, Integer> ARITY = Map.ofEntries(
            Map.entry("push_front", 1),
            Map.entry("push_back", 1),
            Map.entry("pop_front", 0),
            Map.entry("pop_back", 0),
            Map.entry("peek_front", 0),
            Map.entry("peek_back", 0),
            Map.entry("get", 1),
            Map.entry("size", 0),
            Map.entry("empty", 0),
            Map.entry("clear", 0),
            Map.entry("dump", 0));

    private ScriptParser() {
        // utility class
    }

    private record Token(String text, int column) {
    }

    /** Parses a non-negative {@code get} index up to {@link #MAX_INDEX}. */
    public static int parseIndex(String token, int line, int column) throws ScriptException {
        boolean valid = !token.isEmpty();
        long number = 0;
        for (int i = 0; i < token.length() && valid; i++) {
            char c = token.charAt(i);
            if (c < '0' || c > '9') {
                valid = false;
            } else {
                number = number * 10 + (c - '0');
                if (number > MAX_INDEX) {
                    valid = false;
                }
            }
        }
        if (!valid) {
            throw new ScriptException(line, column,
                    "invalid index '" + token + "': expected a non-negative integer.");
        }
        return (int) number;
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

        Integer arity = ARITY.get(command);
        if (arity == null) {
            throw new ScriptException(line, commandColumn, "unknown command '" + command + "'.");
        }

        List<Token> arguments = tokens(text, index);
        if (arity == 0) {
            if (!arguments.isEmpty()) {
                Token extra = arguments.get(0);
                throw new ScriptException(line, extra.column(),
                        "unexpected argument '" + extra.text() + "'.");
            }
            return Op.plain(command, line, commandColumn);
        }

        if (arguments.isEmpty()) {
            int column = commandColumn + command.codePointCount(0, command.length());
            throw new ScriptException(line, column, command + " requires an argument.");
        }
        if (arguments.size() > 1) {
            Token extra = arguments.get(1);
            throw new ScriptException(line, extra.column(),
                    "unexpected argument '" + extra.text() + "'.");
        }
        Token argument = arguments.get(0);
        if (command.equals("get")) {
            int number = parseIndex(argument.text(), line, argument.column());
            return Op.withIndex(command, line, commandColumn, number);
        }
        return Op.withValue(command, line, commandColumn, argument.text());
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
