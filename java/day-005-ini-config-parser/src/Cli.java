import java.io.InputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 5 — command-line front end.
 *
 * <p>The parser is hand-written because the C version has to be, and an identical
 * command line with identical messages is the point of shipping three
 * implementations of one specification. Options may appear before or after the
 * file, {@code --} ends option parsing, and a single {@code -} means standard
 * input.
 */
public final class Cli {

    public static final int EXIT_OK = 0;
    public static final int EXIT_USAGE = 2;
    public static final int EXIT_INPUT = 3;

    public static final String USAGE = """
            Usage: iniconf [options] [FILE]

            Read one or more INI configuration files and report a summary of the sections
            and keys they define, or print one value selected with --get.

            Reads standard input when FILE is omitted or is '-'.

            Options:
              -g, --get QUERY    print the value of a key instead of the summary; QUERY is
                                 'key' for the global section or 'section.key'
              -o, --override FILE
                                 read FILE after the main file; a key it defines replaces
                                 the earlier value (repeatable)
                  --json         print the summary as JSON; with --get, print the value as
                                 JSON
              -h, --help         show this help and exit

            Exit status: 0 success, 2 usage or query error, 3 unreadable or invalid input.
            """;

    private Cli() {
        // entry point only
    }

    /** A parsed command line. */
    public record Options(String source, List<String> overrides, String query, boolean asJson,
                          boolean wantHelp) {

        /** The files to read, the main one first and then the overrides. */
        public List<String> layers() {
            List<String> layers = new ArrayList<>();
            layers.add(source);
            layers.addAll(overrides);
            return layers;
        }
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
            err.println("Try 'iniconf --help' for more information.");
            return EXIT_USAGE;
        }

        if (options.wantHelp()) {
            out.print(USAGE);
            return EXIT_OK;
        }

        List<IniParser.Document> documents = new ArrayList<>();
        try {
            for (String layer : options.layers()) {
                SourceReader.Source source = SourceReader.read(layer, in);
                documents.add(IniParser.parse(source.text(), source.name()));
            }
        } catch (SourceReader.InputException | IniException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_INPUT;
        }

        Config config = Config.merge(documents);

        if (options.query() != null) {
            try {
                Value value = Query.resolve(config, options.query());
                out.print(Report.renderValue(value, options.asJson()));
            } catch (Query.LookupException e) {
                err.println("Error: " + e.getMessage());
                return EXIT_USAGE;
            }
            return EXIT_OK;
        }

        Summary summary = Summary.of(config);
        out.print(options.asJson() ? Report.renderJson(summary) : Report.renderText(summary));
        return EXIT_OK;
    }

    /** Turns a command line into {@link Options}. */
    public static Options parse(String[] args) throws UsageException {
        String source = "-";
        List<String> overrides = new ArrayList<>();
        String query = null;
        boolean asJson = false;
        boolean wantHelp = false;
        List<String> positional = new ArrayList<>();

        int index = 0;
        while (index < args.length) {
            String argument = args[index++];
            switch (argument) {
                case "-h", "--help" -> wantHelp = true;
                case "--json" -> asJson = true;
                case "-g", "--get" -> {
                    if (index >= args.length) {
                        throw new UsageException("option '" + argument + "' requires a value.");
                    }
                    query = args[index++];
                    checkQuery(query);
                }
                case "-o", "--override" -> {
                    if (index >= args.length) {
                        throw new UsageException("option '" + argument + "' requires a value.");
                    }
                    addOverride(overrides, args[index++]);
                }
                case "--" -> {
                    while (index < args.length) {
                        positional.add(args[index++]);
                    }
                }
                default -> {
                    if (argument.startsWith("--get=")) {
                        query = argument.substring("--get=".length());
                        checkQuery(query);
                    } else if (argument.startsWith("--override=")) {
                        addOverride(overrides, argument.substring("--override=".length()));
                    } else if (argument.equals("-") || !argument.startsWith("-")) {
                        positional.add(argument);
                    } else {
                        throw new UsageException("unknown option '" + argument + "'.");
                    }
                }
            }
        }

        if (positional.size() > 1) {
            throw new UsageException(
                    "expected at most one input file, got " + positional.size() + ".");
        }
        if (!positional.isEmpty()) {
            source = positional.get(0);
        }
        return new Options(source, List.copyOf(overrides), query, asJson, wantHelp);
    }

    private static void addOverride(List<String> overrides, String name) throws UsageException {
        if ("-".equals(name)) {
            throw new UsageException("standard input cannot be used as an override file.");
        }
        overrides.add(name);
    }

    private static void checkQuery(String text) throws UsageException {
        try {
            Query.check(text);
        } catch (Query.SyntaxException e) {
            throw new UsageException(e.getMessage());
        }
    }
}
