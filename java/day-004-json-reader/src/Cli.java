import java.io.InputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 4 — command-line front end.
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

    public static final String USAGE = """
            Usage: jsonread [options] [FILE]

            Read a JSON document and report a summary of its tree, or print one value
            selected with --path.

            Reads standard input when FILE is omitted or is '-'.

            Options:
              -p, --path QUERY   print the value at a dotted path such as user.name,
                                 items[0].price or [2] instead of the summary
                  --json         print the summary as JSON; with --path, print the selected
                                 value as compact JSON
              -h, --help         show this help and exit

            Exit status: 0 success, 2 usage or path error, 3 unreadable or invalid input.
            """;

    private Cli() {
        // entry point only
    }

    /** A parsed command line. */
    public record Options(String source, String pathText, List<PathQuery.Segment> pathSegments,
                          boolean asJson, boolean wantHelp) {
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
            err.println("Try 'jsonread --help' for more information.");
            return EXIT_USAGE;
        }

        if (options.wantHelp()) {
            out.print(USAGE);
            return EXIT_OK;
        }

        JsonNode root;
        SourceReader.Source source;
        try {
            source = SourceReader.read(options.source(), in);
            root = JsonParser.parse(source.text());
        } catch (SourceReader.InputException | JsonException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_INPUT;
        }

        if (options.pathSegments() != null && options.pathText() != null) {
            try {
                JsonNode selected = PathQuery.lookup(root, options.pathSegments(), options.pathText());
                out.print(Report.renderSelected(selected, options.asJson()));
            } catch (PathQuery.LookupException e) {
                err.println("Error: " + e.getMessage());
                return EXIT_USAGE;
            }
        } else {
            TreeSummary.Summary summary = TreeSummary.compute(root, source.name());
            out.print(options.asJson() ? Report.renderSummaryJson(summary)
                    : Report.renderSummaryText(summary));
        }
        return EXIT_OK;
    }

    /** Turns a command line into {@link Options}. */
    public static Options parse(String[] args) throws UsageException {
        String pathText = null;
        List<PathQuery.Segment> pathSegments = null;
        boolean asJson = false;
        boolean wantHelp = false;
        List<String> positional = new ArrayList<>();

        int index = 0;
        while (index < args.length) {
            String argument = args[index++];
            switch (argument) {
                case "-h", "--help" -> wantHelp = true;
                case "--json" -> asJson = true;
                case "-p", "--path" -> {
                    if (index >= args.length) {
                        throw new UsageException("option '" + argument + "' requires a value.");
                    }
                    pathText = args[index++];
                    pathSegments = parsePath(pathText);
                }
                case "--" -> {
                    while (index < args.length) {
                        positional.add(args[index++]);
                    }
                }
                default -> {
                    if (argument.startsWith("--path=")) {
                        pathText = argument.substring("--path=".length());
                        pathSegments = parsePath(pathText);
                    } else if (argument.equals("-") || !argument.startsWith("-")) {
                        positional.add(argument);
                    } else {
                        throw new UsageException("unknown option '" + argument + "'.");
                    }
                }
            }
        }

        if (positional.size() > 1) {
            throw new UsageException("expected at most one input file, got " + positional.size() + ".");
        }

        return new Options(
                positional.isEmpty() ? "-" : positional.get(0), pathText, pathSegments, asJson, wantHelp);
    }

    private static List<PathQuery.Segment> parsePath(String text) throws UsageException {
        try {
            return PathQuery.parse(text);
        } catch (PathQuery.SyntaxException e) {
            throw new UsageException(e.getMessage());
        }
    }
}
