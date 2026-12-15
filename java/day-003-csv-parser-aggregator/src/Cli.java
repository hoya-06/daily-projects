import java.io.InputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Day 3 — command-line front end.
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

    public static final String DEFAULT_DELIMITER = ",";

    public static final String USAGE = """
            Usage: csvagg [options] [FILE]

            Parse a CSV file or standard input and profile its columns: the type of each
            column, how many values it has, how many are empty and how many are distinct —
            and with --stats its minimum, maximum, sum and mean.

            Reads standard input when FILE is omitted or is '-'. The first record is the
            header, and every other record must have the same number of fields.

            Options:
              -d, --delimiter C  field delimiter: one character, or one of tab, comma,
                                 semicolon, pipe (default: ,)
              -s, --stats        add numeric aggregates (min, max, sum, mean)
                  --json         print the report as JSON
              -h, --help         show this help and exit

            Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.
            """;

    private Cli() {
        // entry point only
    }

    /** A parsed command line. */
    public record Options(String source, String delimiter, boolean includeStats, boolean asJson, boolean wantHelp) {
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
            err.println("Try 'csvagg --help' for more information.");
            return EXIT_USAGE;
        }

        if (options.wantHelp()) {
            out.print(USAGE);
            return EXIT_OK;
        }

        try {
            SourceReader.Source source = SourceReader.read(options.source(), in);
            Table table = CsvParser.parse(source.text(), options.delimiter().codePointAt(0));
            TableProfile profile = Profiler.profile(table, source.name(), options.delimiter(), options.includeStats());
            out.print(options.asJson() ? Report.renderJson(profile) : Report.renderText(profile));
            return EXIT_OK;
        } catch (SourceReader.InputException | CsvException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_INPUT;
        }
    }

    /** Turns a command line into {@link Options}. */
    public static Options parse(String[] args) throws UsageException {
        String delimiter = DEFAULT_DELIMITER;
        boolean includeStats = false;
        boolean asJson = false;
        boolean wantHelp = false;
        List<String> positional = new ArrayList<>();

        int index = 0;
        while (index < args.length) {
            String argument = args[index++];
            switch (argument) {
                case "-h", "--help" -> wantHelp = true;
                case "-s", "--stats" -> includeStats = true;
                case "--json" -> asJson = true;
                case "-d", "--delimiter" -> {
                    if (index >= args.length) {
                        throw new UsageException("option '" + argument + "' requires a value.");
                    }
                    delimiter = parseDelimiter(args[index++]);
                }
                case "--" -> {
                    while (index < args.length) {
                        positional.add(args[index++]);
                    }
                }
                default -> {
                    if (argument.startsWith("--delimiter=")) {
                        delimiter = parseDelimiter(argument.substring("--delimiter=".length()));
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
                positional.isEmpty() ? "-" : positional.get(0), delimiter, includeStats, asJson, wantHelp);
    }

    /** Turns the value of {@code --delimiter} into one character. */
    public static String parseDelimiter(String raw) throws UsageException {
        switch (raw.toLowerCase(Locale.ROOT)) {
            case "tab", "\\t" -> {
                return "\t";
            }
            case "comma" -> {
                return ",";
            }
            case "semicolon" -> {
                return ";";
            }
            case "pipe" -> {
                return "|";
            }
            default -> {
                // fall through to the checks below
            }
        }

        if (raw.codePointCount(0, raw.length()) != 1) {
            throw new UsageException("delimiter must be exactly one character, got '" + raw + "'.");
        }
        int point = raw.codePointAt(0);
        if (point < 0x20 || point > 0x7E) {
            throw new UsageException("delimiter must be a printable ASCII character.");
        }
        if (point == '"') {
            throw new UsageException("the delimiter cannot be a double quote.");
        }
        return raw;
    }
}
