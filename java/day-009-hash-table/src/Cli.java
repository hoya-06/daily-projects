import java.io.InputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 9 — command-line front end.
 *
 * <p>The parser is hand-written to match the Python and C versions option for
 * option: options may appear before or after the file, "--" ends option
 * parsing, and a file of "-" (or no file) means standard input.
 *
 * <p>Exit status: 0 success, 2 usage error or script error, 3 unreadable
 * script or invalid UTF-8.
 */
public final class Cli {

    public static final int EXIT_OK = 0;
    public static final int EXIT_ERROR = 2;
    public static final int EXIT_INPUT = 3;

    /** Smallest accepted initial capacity. */
    public static final int MIN_CAPACITY = 4;

    /** Largest accepted capacity: buckets stop doubling here. */
    public static final int MAX_CAPACITY = 1_048_576;

    public static final String USAGE = """
            Usage: hashops [options] [FILE]

            Run a hash table operation script against a hash table built from scratch,
            with separate-chaining or open-addressing (linear probing) collision
            resolution. FILE may be '-' or omitted for standard input.

            Options:
              -s, --strategy NAME  collision strategy: chaining (default) or probing
              -c, --capacity N     initial bucket count: a power of two from 4 to 1048576
                  --stats          print a statistics summary instead of operation output
                  --json           print the statistics as JSON instead of operation output
              -h, --help           show this help and exit

            Commands: put K V, get K, delete K, has K, hash K, size, empty, clear,
            keys, load, dump. Lines whose first non-blank character is '#' are comments.

            Exit status: 0 success, 2 usage or script error, 3 unreadable or invalid input.
            """;

    private Cli() {
        // utility class
    }

    /** The command line cannot be understood (exit status 2). */
    public static final class UsageException extends Exception {
        private static final long serialVersionUID = 1L;

        UsageException(String message) {
            super(message);
        }
    }

    /** A parsed command line. */
    public record Options(String file, String strategy, Integer capacity, boolean asJson,
            boolean asStats, boolean wantHelp) {
    }

    /** Parses a power-of-two capacity from 4 to 1,048,576. */
    public static int parseCapacity(String value) throws UsageException {
        boolean valid = !value.isEmpty();
        long number = 0;
        for (int i = 0; i < value.length() && valid; i++) {
            char c = value.charAt(i);
            if (c < '0' || c > '9') {
                valid = false;
            } else {
                number = number * 10 + (c - '0');
                if (number > MAX_CAPACITY) {
                    valid = false;
                }
            }
        }
        if (!valid || number < MIN_CAPACITY || number > MAX_CAPACITY
                || (number & (number - 1)) != 0) {
            throw new UsageException("invalid capacity '" + value
                    + "': expected a power of two between " + MIN_CAPACITY + " and "
                    + MAX_CAPACITY + ".");
        }
        return (int) number;
    }

    /** Turns a command line into {@link Options}, or throws {@link UsageException}. */
    public static Options parseArgs(String[] argv) throws UsageException {
        String strategy = "chaining";
        Integer capacity = null;
        boolean asJson = false;
        boolean asStats = false;
        boolean wantHelp = false;
        List<String> positional = new ArrayList<>();

        int index = 0;
        while (index < argv.length) {
            String argument = argv[index];
            index++;

            if (argument.equals("-h") || argument.equals("--help")) {
                wantHelp = true;
            } else if (argument.equals("--json")) {
                asJson = true;
            } else if (argument.equals("--stats")) {
                asStats = true;
            } else if (argument.equals("-s") || argument.equals("--strategy")) {
                if (index >= argv.length) {
                    throw new UsageException("option '" + argument + "' requires a value.");
                }
                strategy = argv[index];
                index++;
            } else if (argument.startsWith("--strategy=")) {
                strategy = argument.substring("--strategy=".length());
            } else if (argument.equals("-c") || argument.equals("--capacity")) {
                if (index >= argv.length) {
                    throw new UsageException("option '" + argument + "' requires a value.");
                }
                capacity = parseCapacity(argv[index]);
                index++;
            } else if (argument.startsWith("--capacity=")) {
                capacity = parseCapacity(argument.substring("--capacity=".length()));
            } else if (argument.equals("--")) {
                while (index < argv.length) {
                    positional.add(argv[index]);
                    index++;
                }
            } else if (argument.equals("-") || !argument.startsWith("-")) {
                positional.add(argument);
            } else {
                throw new UsageException("unknown option '" + argument + "'.");
            }
        }

        if (wantHelp) {
            return new Options("-", strategy, capacity, asJson, asStats, true);
        }
        if (!strategy.equals("chaining") && !strategy.equals("probing")) {
            throw new UsageException("invalid strategy '" + strategy
                    + "': expected 'chaining' or 'probing'.");
        }
        if (positional.size() > 1) {
            throw new UsageException("expected at most one input file, got "
                    + positional.size() + ".");
        }
        if (asJson && asStats) {
            throw new UsageException("options '--json' and '--stats' cannot be used together.");
        }
        String file = positional.isEmpty() ? "-" : positional.get(0);
        return new Options(file, strategy, capacity, asJson, asStats, false);
    }

    /** Runs the CLI and returns the process exit status. */
    public static int run(String[] args, PrintStream out, PrintStream err, InputStream stdin) {
        Options options;
        try {
            options = parseArgs(args);
        } catch (UsageException e) {
            err.println("Error: " + e.getMessage());
            err.println("Try 'hashops --help' for more information.");
            return EXIT_ERROR;
        }

        if (options.wantHelp()) {
            out.print(USAGE);
            return EXIT_OK;
        }

        SourceReader.Source source;
        RunResult result;
        try {
            source = SourceReader.read(options.file(), stdin);
            List<Op> ops = ScriptParser.parse(source.lines());
            result = Engine.execute(ops, options.strategy(), options.capacity());
        } catch (InputException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_INPUT;
        } catch (ScriptException e) {
            err.println("Error: " + sourceName(options.file()) + ": line " + e.line()
                    + ", column " + e.column() + ": " + e.getMessage());
            return EXIT_ERROR;
        }

        if (options.asJson()) {
            out.print(Report.renderJson(result));
        } else if (options.asStats()) {
            out.print(Report.renderStats(result));
        } else {
            out.print(result.output());
        }
        return EXIT_OK;
    }

    private static String sourceName(String file) {
        return file.equals("-") ? SourceReader.STDIN_NAME : file;
    }
}
