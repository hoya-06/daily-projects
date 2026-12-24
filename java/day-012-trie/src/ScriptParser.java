import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 12 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 *
 * <p>Every unary command takes exactly one non-blank word token. {@code build}
 * is variadic: it takes one or more words and replaces the trie's contents
 * with them.
 */
public final class ScriptParser {

    private static final Map<String, Integer> ARITY = Map.ofEntries(
            Map.entry("insert", 1),
            Map.entry("contains", 1),
            Map.entry("startsWith", 1),
            Map.entry("count", 1),
            Map.entry("delete", 1),
            Map.entry("keys", 1),
            Map.entry("longestPrefix", 1),
            Map.entry("build", -1),
            Map.entry("size", 0),
            Map.entry("nodes", 0),
            Map.entry("height", 0),
            Map.entry("empty", 0),
            Map.entry("clear", 0),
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
            if (arguments.isEmpty()) {
                throw new ScriptException(line, commandColumn + commandWidth,
                        "build requires at least one argument.");
            }
            List<String> words = new ArrayList<>();
            for (Token token : arguments) {
                words.add(token.text());
            }
            return Op.build(line, commandColumn, words);
        }
        if (arguments.size() < arity) {
            int column = commandColumn + commandWidth;
            throw new ScriptException(line, column, command + " requires an argument.");
        }
        if (arguments.size() > arity) {
            Token extra = arguments.get(arity);
            throw new ScriptException(line, extra.column(),
                    "unexpected argument '" + extra.text() + "'.");
        }
        if (arity == 0) {
            return Op.plain(command, line, commandColumn);
        }
        return Op.withWord(command, line, commandColumn, arguments.get(0).text());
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
