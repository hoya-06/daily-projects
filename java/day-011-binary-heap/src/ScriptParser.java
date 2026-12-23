import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 11 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 *
 * <p>{@code build} is variadic: it takes one or more {@code KEY=VALUE} tokens,
 * split at the first {@code =}. The key must not be empty; the value may be
 * empty ({@code a=}).
 */
public final class ScriptParser {

    private static final Map<String, Integer> ARITY = Map.ofEntries(
            Map.entry("push", 2),
            Map.entry("pop", 0),
            Map.entry("peek", 0),
            Map.entry("size", 0),
            Map.entry("empty", 0),
            Map.entry("clear", 0),
            Map.entry("contains", 1),
            Map.entry("delete", 1),
            Map.entry("build", -1),
            Map.entry("sort", 0),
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

    private static Op parseBuild(int line, int column, List<Token> arguments)
            throws ScriptException {
        if (arguments.isEmpty()) {
            throw new ScriptException(line, column, "build requires at least one argument.");
        }
        List<Pair> pairs = new ArrayList<>();
        for (Token token : arguments) {
            int equals = token.text().indexOf('=');
            if (equals <= 0) {
                throw new ScriptException(line, token.column(),
                        "invalid build entry '" + token.text() + "': expected KEY=VALUE.");
            }
            pairs.add(new Pair(token.text().substring(0, equals),
                    token.text().substring(equals + 1)));
        }
        return Op.build(line, column, pairs);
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
        if (arity == -1) {
            int column = commandColumn + command.codePointCount(0, command.length());
            return parseBuild(line, column, arguments);
        }
        if (arguments.size() < arity) {
            int column = commandColumn + command.codePointCount(0, command.length());
            String message = arity == 2
                    ? command + " requires two arguments."
                    : command + " requires an argument.";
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
        Token first = arguments.get(0);
        if (arity == 1) {
            return Op.withKey(command, line, commandColumn, first.text());
        }
        Token second = arguments.get(1);
        return Op.withPair(command, line, commandColumn, first.text(), second.text());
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
