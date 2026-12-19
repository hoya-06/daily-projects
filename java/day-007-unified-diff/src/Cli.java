import java.io.InputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 7 — command-line front end.
 *
 * <p>The parser is hand-written to match the Python and C versions option for
 * option: options may appear before or after the files, "--" ends option
 * parsing, and a file of "-" means standard input (at most one of them).
 *
 * <p>Exit status: 0 no differences, 1 differences found, 2 usage error,
 * 3 unreadable input, invalid UTF-8, or inputs too large to compare.
 */
public final class Cli {

    public static final int EXIT_SAME = 0;
    public static final int EXIT_DIFF = 1;
    public static final int EXIT_USAGE = 2;
    public static final int EXIT_INPUT = 3;

    /** Largest accepted {@code --context} value. */
    public static final int MAX_CONTEXT = 1_000_000;

    public static final String USAGE = """
            Usage: unidiff [options] OLD NEW

            Compare OLD and NEW line by line and print a unified diff, a summary
            (--stats) or a JSON report (--json). A file may be '-' for standard input;
            at most one of OLD and NEW may be '-'.

            Options:
              -U, --context N    show N lines of context around each change
                                 (default 3; N is a non-negative integer)
                  --json         print the report as JSON instead of a diff
                  --stats        print a difference summary instead of a diff
              -h, --help         show this help and exit

            Exit status: 0 no differences, 1 differences found, 2 usage error,
            3 unreadable or invalid input.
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
    public record Options(List<String> files, int context, boolean asJson,
            boolean asStats, boolean wantHelp) {
    }

    /** Turns a command line into {@link Options}, or throws {@link UsageException}. */
    public static Options parseArgs(String[] argv) throws UsageException {
        int context = 3;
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
            } else if (argument.equals("-U") || argument.equals("--context")) {
                if (index >= argv.length) {
                    throw new UsageException("option '" + argument + "' requires a value.");
                }
                context = parseContext(argv[index]);
                index++;
            } else if (argument.startsWith("--context=")) {
                context = parseContext(argument.substring("--context=".length()));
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
            return new Options(List.copyOf(positional), context, asJson, asStats, true);
        }
        if (positional.size() != 2) {
            throw new UsageException("expected two input files, got "
                    + positional.size() + ".");
        }
        if (positional.get(0).equals("-") && positional.get(1).equals("-")) {
            throw new UsageException("only one input may be read from standard input.");
        }
        if (asJson && asStats) {
            throw new UsageException("options '--json' and '--stats' cannot be used together.");
        }
        return new Options(List.copyOf(positional), context, asJson, asStats, false);
    }

    private static int parseContext(String value) throws UsageException {
        boolean digitsOnly = !value.isEmpty();
        long number = 0;
        for (int index = 0; index < value.length() && digitsOnly; index++) {
            char c = value.charAt(index);
            if (c < '0' || c > '9') {
                digitsOnly = false;
            } else {
                number = number * 10 + (c - '0');
                if (number > MAX_CONTEXT) {
                    number = MAX_CONTEXT + 1L;
                }
            }
        }
        if (!digitsOnly || number > MAX_CONTEXT) {
            throw new UsageException("invalid context length '" + value
                    + "': expected a non-negative integer.");
        }
        return (int) number;
    }

    /** Runs the CLI and returns the process exit status. */
    public static int run(String[] args, PrintStream out, PrintStream err, InputStream stdin) {
        Options options;
        try {
            options = parseArgs(args);
        } catch (UsageException e) {
            err.println("Error: " + e.getMessage());
            err.println("Try 'unidiff --help' for more information.");
            return EXIT_USAGE;
        }

        if (options.wantHelp()) {
            out.print(USAGE);
            return EXIT_SAME;
        }

        DiffSummary summary;
        List<Op> ops;
        try {
            TextFile old = SourceReader.read(options.files().get(0), stdin);
            TextFile newFile = SourceReader.read(options.files().get(1), stdin);
            ops = LcsDiff.buildScript(old.lines(), newFile.lines());
            summary = DiffAnalyzer.buildSummary(old, newFile, ops, options.context());
        } catch (InputException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_INPUT;
        }

        if (options.asJson()) {
            out.print(Renderer.renderJson(summary));
        } else if (options.asStats()) {
            out.print(Renderer.renderStats(summary));
        } else {
            out.print(Renderer.renderDiff(summary, ops));
        }
        return summary.identical() ? EXIT_SAME : EXIT_DIFF;
    }
}
