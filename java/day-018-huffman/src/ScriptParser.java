import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 18 — parsing script lines into operations.
 *
 * <p>Spaces and tabs separate tokens; only a line whose first non-blank
 * character is {@code #} is a comment. Columns are 1-based and counted in
 * code points. The whole script is parsed before anything runs, so a syntax
 * error anywhere wins over an earlier runtime failure.
 *
 * <p>{@code text [STR]}, {@code encode [STR]} and {@code decode [BITS]} take
 * zero or one token whose Unicode code points are used verbatim (no quote or
 * escape processing). {@code freq SYM COUNT} requires SYM to be exactly one
 * code point and COUNT a non-negative decimal integer of at most
 * 9223372036854775807, both validated at their token columns. Every other
 * command takes no argument.
 */
public final class ScriptParser {

    /** Largest frequency accepted by {@code freq} (signed 64-bit maximum). */
    public static final long MAX_FREQUENCY = 9223372036854775807L;

    /** Command name → exact number of arguments, or -1 for 0..1 optional. */
    private static final Map<String, Integer> ARITY = Map.ofEntries(
            Map.entry("text", -1),
            Map.entry("clearText", 0),
            Map.entry("freq", 2),
            Map.entry("build", 0),
            Map.entry("codes", 0),
            Map.entry("encode", -1),
            Map.entry("decode", -1),
            Map.entry("tree", 0),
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

    /** Parses a non-negative frequency up to 9223372036854775807. */
    public static long parseFrequency(String token, int line, int column) throws ScriptException {
        return parseNonNegative(token, "frequency", MAX_FREQUENCY, line, column);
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
            // text [STR], encode [STR], decode [BITS]: zero or one token.
            if (arguments.size() > 1) {
                Token extra = arguments.get(1);
                throw new ScriptException(line, extra.column(),
                        "unexpected argument '" + extra.text() + "'.");
            }
            if (arguments.isEmpty()) {
                return Op.plain(command, line, commandColumn);
            }
            return Op.optional(command, line, commandColumn, arguments.get(0).text());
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
        if (command.equals("freq")) {
            Token symbolToken = arguments.get(0);
            Token freqToken = arguments.get(1);
            if (symbolToken.text().codePointCount(0, symbolToken.text().length()) != 1) {
                throw new ScriptException(line, symbolToken.column(),
                        "invalid symbol '" + symbolToken.text()
                                + "': expected a single code point.");
            }
            int symbol = symbolToken.text().codePointAt(0);
            long frequency = parseFrequency(freqToken.text(), line, freqToken.column());
            return Op.freq(line, commandColumn, symbol, frequency);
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
