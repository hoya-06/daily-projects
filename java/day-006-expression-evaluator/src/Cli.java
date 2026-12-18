import java.io.IOException;
import java.io.InputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Day 6 — command-line front end.
 *
 * <p>The parser is hand-written because the C version has to be, and an
 * identical command line with identical messages is the point of shipping
 * three implementations of one specification. Options may appear before or
 * after the file, {@code --} ends option parsing, and a single {@code -}
 * means standard input.
 *
 * <p>Exit status: 0 success, 2 usage error, 3 unreadable input or an
 * expression error (syntax or evaluation).
 */
public final class Cli {

    public static final int EXIT_OK = 0;
    public static final int EXIT_USAGE = 2;
    public static final int EXIT_INPUT = 3;

    public static final String USAGE = """
            Usage: exprcalc [options] [FILE]

            Evaluate arithmetic expressions and print one result per expression
            statement. Statements are separated by a newline or ';', and
            'name = expr' assigns a variable.

            Reads the expression from FILE, from --eval EXPR, or from standard input
            when FILE is omitted or is '-'.

            Options:
              -e, --eval EXPR    evaluate EXPR; may be repeated, with each EXPR
                                 evaluated in order
                  --json         print the results and variables as JSON
              -h, --help         show this help and exit

            Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.
            """;

    private Cli() {
        // entry point only
    }

    /** A parsed command line. */
    public record Options(String source, List<String> evals, boolean asJson,
                          boolean wantHelp) {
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
            err.println("Try 'exprcalc --help' for more information.");
            return EXIT_USAGE;
        }

        if (options.wantHelp()) {
            out.print(USAGE);
            return EXIT_OK;
        }

        String name;
        String text;
        try {
            if (!options.evals().isEmpty()) {
                name = SourceReader.EVAL_NAME;
                String joined = String.join("\n", options.evals());
                text = SourceReader.decode(joined.getBytes(StandardCharsets.UTF_8), name);
            } else {
                SourceReader.Source source = SourceReader.read(options.source(), in);
                name = source.name();
                text = source.text();
            }
        } catch (SourceReader.InputException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_INPUT;
        }

        List<Long> results;
        Evaluator evaluator = new Evaluator();
        try {
            List<Parser.Statement> statements = Parser.parseProgram(Tokenizer.tokenize(text));
            results = evaluator.run(statements);
        } catch (ExpressionException e) {
            err.println("Error: " + e.describe(name));
            return EXIT_INPUT;
        }

        List<String> formatted = new ArrayList<>();
        for (Long value : results) {
            formatted.add(Scaled.format(value));
        }
        if (options.asJson()) {
            Map<String, String> variables = new LinkedHashMap<>();
            for (Map.Entry<String, Long> entry : evaluator.variables().entrySet()) {
                variables.put(entry.getKey(), Scaled.format(entry.getValue()));
            }
            out.print(Report.renderJson(formatted, variables));
        } else {
            out.print(Report.renderText(formatted));
        }
        return EXIT_OK;
    }

    /** Turns a command line into {@link Options}. */
    public static Options parse(String[] args) throws UsageException {
        String source = "-";
        List<String> evals = new ArrayList<>();
        boolean asJson = false;
        boolean wantHelp = false;
        List<String> positional = new ArrayList<>();

        int index = 0;
        while (index < args.length) {
            String argument = args[index];
            index++;

            if ("-h".equals(argument) || "--help".equals(argument)) {
                wantHelp = true;
            } else if ("--json".equals(argument)) {
                asJson = true;
            } else if ("-e".equals(argument) || "--eval".equals(argument)) {
                if (index >= args.length) {
                    throw new UsageException("option '" + argument + "' requires a value.");
                }
                evals.add(args[index]);
                index++;
            } else if (argument.startsWith("--eval=")) {
                evals.add(argument.substring("--eval=".length()));
            } else if ("--".equals(argument)) {
                while (index < args.length) {
                    positional.add(args[index]);
                    index++;
                }
            } else if ("-".equals(argument) || !argument.startsWith("-")) {
                positional.add(argument);
            } else {
                throw new UsageException("unknown option '" + argument + "'.");
            }
        }

        if (positional.size() > 1) {
            throw new UsageException("expected at most one input file, got "
                    + positional.size() + ".");
        }
        if (!positional.isEmpty() && !evals.isEmpty()) {
            throw new UsageException("an input file and --eval cannot be used together.");
        }
        if (!positional.isEmpty()) {
            source = positional.get(0);
        }
        return new Options(source, evals, asJson, wantHelp);
    }
}
