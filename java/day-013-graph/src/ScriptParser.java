import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 13 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 *
 * <p>Every command takes an exact number of arguments. The third argument of
 * {@code addEdge} is a weight: a non-negative decimal integer of at most
 * 9223372036854775807 (2^63 - 1), validated here so an invalid weight is a
 * syntax error at the weight token's column.
 */
public final class ScriptParser {

    private static final Map<String, Integer> ARITY = Map.ofEntries(
            Map.entry("addVertex", 1),
            Map.entry("addEdge", 3),
            Map.entry("removeEdge", 2),
            Map.entry("hasEdge", 2),
            Map.entry("neighbors", 1),
            Map.entry("degree", 1),
            Map.entry("vertices", 0),
            Map.entry("edges", 0),
            Map.entry("empty", 0),
            Map.entry("clear", 0),
            Map.entry("bfs", 1),
            Map.entry("dfs", 1),
            Map.entry("connected", 2),
            Map.entry("components", 0),
            Map.entry("distances", 1),
            Map.entry("shortestPath", 2),
            Map.entry("dump", 0));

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

    /** Parses a non-negative int64 weight, or throws {@link ScriptException}. */
    public static long parseWeight(String token, int line, int column) throws ScriptException {
        for (int index = 0; index < token.length(); index++) {
            char c = token.charAt(index);
            if (c < '0' || c > '9') {
                throw new ScriptException(line, column,
                        "invalid weight '" + token + "': expected a non-negative integer.");
            }
        }
        long value = 0;
        for (int index = 0; index < token.length(); index++) {
            int digit = token.charAt(index) - '0';
            if (value > (Long.MAX_VALUE - digit) / 10) {
                throw new ScriptException(line, column,
                        "invalid weight '" + token + "': exceeds " + Long.MAX_VALUE + ".");
            }
            value = value * 10 + digit;
        }
        return value;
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
        if (command.equals("addEdge")) {
            Token weightToken = arguments.get(2);
            long weight = parseWeight(weightToken.text(), line, weightToken.column());
            return Op.addEdge(line, commandColumn, arguments.get(0).text(),
                    arguments.get(1).text(), weight);
        }
        List<String> args = new ArrayList<>();
        for (Token token : arguments) {
            args.add(token.text());
        }
        return Op.withArgs(command, line, commandColumn, args);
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
