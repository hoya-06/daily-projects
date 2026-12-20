import java.io.InputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 8 — command-line front end.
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

    public static final String USAGE = """
            Usage: dequeops [options] [FILE]

            Run a deque operation script against a double-ended queue built from
            scratch, with a circular-array or doubly-linked-list backend. FILE may be
            '-' or omitted for standard input.

            Options:
              -b, --backend NAME   backend to use: array (default) or list
              -c, --capacity N     maximum number of elements (positive integer)
                  --stats          print a statistics summary instead of operation output
                  --json           print the statistics as JSON instead of operation output
              -h, --help           show this help and exit

            Commands: push_front V, push_back V, pop_front, pop_back, peek_front,
            peek_back, get I, size, empty, clear, dump. Lines whose first non-blank
            character is '#' are comments.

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
    public record Options(String file, String backend, Integer limit, boolean asJson,
            boolean asStats, boolean wantHelp) {
    }

    /** Parses a positive capacity up to 1,000,000. */
    public static int parseCapacity(String value) throws UsageException {
        boolean valid = !value.isEmpty();
        long number = 0;
        for (int i = 0; i < value.length() && valid; i++) {
            char c = value.charAt(i);
            if (c < '0' || c > '9') {
                valid = false;
            } else {
                number = number * 10 + (c - '0');
                if (number > ScriptParser.MAX_INDEX) {
                    valid = false;
                }
            }
        }
        if (!valid || number < 1) {
            throw new UsageException("invalid capacity '" + value
                    + "': expected a positive integer.");
        }
        return (int) number;
    }

    /** Turns a command line into {@link Options}, or throws {@link UsageException}. */
    public static Options parseArgs(String[] argv) throws UsageException {
        String backend = "array";
        Integer limit = null;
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
            } else if (argument.equals("-b") || argument.equals("--backend")) {
                if (index >= argv.length) {
                    throw new UsageException("option '" + argument + "' requires a value.");
                }
                backend = argv[index];
                index++;
            } else if (argument.startsWith("--backend=")) {
                backend = argument.substring("--backend=".length());
            } else if (argument.equals("-c") || argument.equals("--capacity")) {
                if (index >= argv.length) {
                    throw new UsageException("option '" + argument + "' requires a value.");
                }
                limit = parseCapacity(argv[index]);
                index++;
            } else if (argument.startsWith("--capacity=")) {
                limit = parseCapacity(argument.substring("--capacity=".length()));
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
            return new Options("-", backend, limit, asJson, asStats, true);
        }
        if (!backend.equals("array") && !backend.equals("list")) {
            throw new UsageException("invalid backend '" + backend
                    + "': expected 'array' or 'list'.");
        }
        if (positional.size() > 1) {
            throw new UsageException("expected at most one input file, got "
                    + positional.size() + ".");
        }
        if (asJson && asStats) {
            throw new UsageException("options '--json' and '--stats' cannot be used together.");
        }
        String file = positional.isEmpty() ? "-" : positional.get(0);
        return new Options(file, backend, limit, asJson, asStats, false);
    }

    /** Runs the CLI and returns the process exit status. */
    public static int run(String[] args, PrintStream out, PrintStream err, InputStream stdin) {
        Options options;
        try {
            options = parseArgs(args);
        } catch (UsageException e) {
            err.println("Error: " + e.getMessage());
            err.println("Try 'dequeops --help' for more information.");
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
            result = Engine.execute(ops, options.backend(), options.limit());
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
