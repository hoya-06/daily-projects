import java.io.InputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 15 — command-line front end.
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
            Usage: dagops [options] [FILE]

            Run a DAG topological ordering and critical path operation script. The graph
            is a directed weighted graph with sorted vertex names; Kahn's algorithm uses
            a hand-written binary min-heap keyed by Unicode code-point order, and a
            forward and a backward pass over the topological order compute earliest and
            latest times, slack and the critical path. FILE may be '-' or omitted for
            standard input.

            Options:
                  --stats         print a statistics summary instead of operation output
                  --json          print the statistics as JSON instead of operation output
              -h, --help          show this help and exit

            Commands: addVertex V, addEdge U V W, vertices, edges, empty, clear,
            toposort, schedule, criticalPath, dump.
            Lines whose first non-blank character is '#' are comments.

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
    public record Options(String file, boolean asJson, boolean asStats, boolean wantHelp) {
    }

    /** Turns a command line into {@link Options}, or throws {@link UsageException}. */
    public static Options parseArgs(String[] argv) throws UsageException {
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
            return new Options("-", asJson, asStats, true);
        }
        if (positional.size() > 1) {
            throw new UsageException("expected at most one input file, got "
                    + positional.size() + ".");
        }
        if (asJson && asStats) {
            throw new UsageException("options '--json' and '--stats' cannot be used together.");
        }
        String file = positional.isEmpty() ? "-" : positional.get(0);
        return new Options(file, asJson, asStats, false);
    }

    /** Runs the CLI and returns the process exit status. */
    public static int run(String[] args, PrintStream out, PrintStream err, InputStream stdin) {
        Options options;
        try {
            options = parseArgs(args);
        } catch (UsageException e) {
            err.println("Error: " + e.getMessage());
            err.println("Try 'dagops --help' for more information.");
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
            result = Engine.execute(ops);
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
