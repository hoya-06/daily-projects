import java.io.InputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 2 — command-line front end.
 *
 * <p>The parser is hand-written because the C version has to be, and an
 * identical command line with identical messages is the point of shipping
 * three implementations of one specification. Options may appear before or
 * after the file, {@code --} ends option parsing, and a single {@code -} means
 * standard input.
 */
public final class Cli {

    public static final int EXIT_OK = 0;
    public static final int EXIT_USAGE = 2;
    public static final int EXIT_INPUT = 3;

    public static final int DEFAULT_TOP = 10;

    public static final String USAGE = """
            Usage: textstats [options] [FILE]

            Count lines, words, characters, bytes and sentences in a UTF-8 text file or on
            standard input, and list its most frequent words.

            Reads standard input when FILE is omitted or is '-'.

            Options:
              -n, --top N        how many words to list (default: 10)
              -i, --ignore-case  count words case-insensitively
                  --json         print the report as JSON
              -h, --help         show this help and exit

            Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.
            """;

    private Cli() {
        // entry point only
    }

    /** A parsed command line. */
    public record Options(String source, int top, boolean ignoreCase, boolean asJson, boolean wantHelp) {
    }

    /** The command line could not be understood. */
    public static final class UsageException extends Exception {
        private static final long serialVersionUID = 1L;

        public UsageException(String message) {
            super(message);
        }
    }

    /** Runs the CLI with {@code args} and returns the process exit status. */
    static int run(String[] args, PrintStream out, PrintStream err, InputStream in) {
        Options options;
        try {
            options = parse(args);
        } catch (UsageException e) {
            err.println("Error: " + e.getMessage());
            err.println("Try 'textstats --help' for more information.");
            return EXIT_USAGE;
        }

        if (options.wantHelp()) {
            out.print(USAGE);
            return EXIT_OK;
        }

        try {
            SourceReader.Source source = SourceReader.read(options.source(), in);
            Analysis analysis = Analysis.of(
                    source.name(), source.text(), options.top(), options.ignoreCase());
            out.print(options.asJson() ? Report.renderJson(analysis) : Report.renderText(analysis));
            return EXIT_OK;
        } catch (SourceReader.InputException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_INPUT;
        }
    }

    /** Turns a command line into {@link Options}. */
    public static Options parse(String[] args) throws UsageException {
        int top = DEFAULT_TOP;
        boolean ignoreCase = false;
        boolean asJson = false;
        boolean wantHelp = false;
        List<String> positional = new ArrayList<>();

        int index = 0;
        while (index < args.length) {
            String arg = args[index++];
            switch (arg) {
                case "-h", "--help" -> wantHelp = true;
                case "--json" -> asJson = true;
                case "-i", "--ignore-case" -> ignoreCase = true;
                case "-n", "--top" -> {
                    if (index >= args.length) {
                        throw new UsageException("option '" + arg + "' requires a value.");
                    }
                    top = parseTop(args[index++]);
                }
                case "--" -> {
                    while (index < args.length) {
                        positional.add(args[index++]);
                    }
                }
                default -> {
                    if (arg.startsWith("--top=")) {
                        top = parseTop(arg.substring("--top=".length()));
                    } else if (arg.equals("-") || !arg.startsWith("-")) {
                        positional.add(arg);
                    } else {
                        throw new UsageException("unknown option '" + arg + "'.");
                    }
                }
            }
        }

        if (positional.size() > 1) {
            throw new UsageException("expected at most one input file, got " + positional.size() + ".");
        }

        return new Options(
                positional.isEmpty() ? "-" : positional.get(0), top, ignoreCase, asJson, wantHelp);
    }

    /** Parses the value of {@code --top}. */
    public static int parseTop(String raw) throws UsageException {
        String text = raw == null ? "" : raw.trim();
        boolean digitsOnly = !text.isEmpty();
        for (int index = 0; index < text.length() && digitsOnly; index++) {
            char ch = text.charAt(index);
            digitsOnly = ch >= '0' && ch <= '9';
        }
        if (!digitsOnly) {
            throw new UsageException("'" + (raw == null ? "" : raw) + "' is not a positive whole number.");
        }

        long value;
        try {
            value = Long.parseLong(text);
        } catch (NumberFormatException e) {
            return Integer.MAX_VALUE; // a number too large to matter is "all of them"
        }
        if (value < 1) {
            throw new UsageException("--top must be at least 1.");
        }
        return (int) Math.min(value, Integer.MAX_VALUE);
    }
}
