import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 1 — command-line front end for {@link UnitConverter}.
 *
 * <p>Two modes:
 * <ul>
 *   <li>one-shot: {@code Main <value> <from> <to>}</li>
 *   <li>interactive: start {@code Main} with no arguments and type one
 *       conversion per line</li>
 * </ul>
 *
 * <p>All validation lives in the converter; this class only parses arguments,
 * prints results, and turns errors into a non-zero exit status.
 */
public final class Main {

    private static final int EXIT_OK = 0;
    private static final int EXIT_CONVERSION_ERROR = 2;

    private Main() {
        // entry point only
    }

    public static void main(String[] args) {
        System.exit(run(args));
    }

    /** Runs the CLI with {@code args} and returns the process exit status. */
    static int run(String[] args) {
        return run(args, System.out, System.err, new BufferedReader(new InputStreamReader(System.in)));
    }

    /** Testable form of {@link #run(String[])} with explicit streams. */
    static int run(String[] args, PrintStream out, PrintStream err, BufferedReader in) {
        boolean listRequested = false;
        String listCategory = null;
        int precision = 6;
        List<String> positional = new ArrayList<>();

        for (int i = 0; i < args.length; i++) {
            String arg = args[i];
            if (arg.equals("-h") || arg.equals("--help")) {
                printUsage(out);
                return EXIT_OK;
            } else if (arg.equals("-p") || arg.equals("--precision")) {
                if (i + 1 >= args.length) {
                    err.println("Error: option " + arg + " requires a value.");
                    return EXIT_CONVERSION_ERROR;
                }
                String rawPrecision = args[++i];
                try {
                    precision = Integer.parseInt(rawPrecision);
                } catch (NumberFormatException e) {
                    err.println("Error: precision must be a whole number, got '" + rawPrecision + "'.");
                    return EXIT_CONVERSION_ERROR;
                }
                if (precision < 1) {
                    err.println("Error: precision must be at least 1.");
                    return EXIT_CONVERSION_ERROR;
                }
            } else if (arg.equals("--list")) {
                listRequested = true;
                // An optional category may follow: --list temperature
                if (i + 1 < args.length && !looksLikeOption(args[i + 1])) {
                    listCategory = args[++i];
                }
            } else if (arg.startsWith("--list=")) {
                listRequested = true;
                listCategory = arg.substring("--list=".length());
            } else if (looksLikeOption(arg)) {
                err.println("Error: unknown option '" + arg + "'.");
                printUsage(err);
                return EXIT_CONVERSION_ERROR;
            } else {
                positional.add(arg);
            }
        }

        if (listRequested) {
            return printUnits(listCategory, out, err);
        }

        if (positional.isEmpty()) {
            return interactive(in, out, err, precision);
        }
        if (positional.size() != 3) {
            err.println("Error: expected <value> <from_unit> <to_unit>, got " + positional.size()
                    + " argument(s).");
            printUsage(err);
            return EXIT_CONVERSION_ERROR;
        }

        try {
            out.println(UnitConverter.convertText(positional.get(0), positional.get(1), positional.get(2), precision));
        } catch (UnitConverter.ConversionException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_CONVERSION_ERROR;
        }
        return EXIT_OK;
    }

    /** A negative number is a value, not an option: "-40 c f". */
    private static boolean looksLikeOption(String arg) {
        return arg.startsWith("-") && !arg.matches("-\\d.*");
    }

    private static int printUnits(String category, PrintStream out, PrintStream err) {
        try {
            if (category == null) {
                for (UnitConverter.Category each : UnitConverter.Category.values()) {
                    out.println(each.label() + ": " + String.join(", ", UnitConverter.unitsIn(each)));
                }
            } else {
                UnitConverter.Category parsed = UnitConverter.Category.fromLabel(category);
                out.println(parsed.label() + ": " + String.join(", ", UnitConverter.unitsIn(parsed)));
            }
        } catch (UnitConverter.ConversionException e) {
            err.println("Error: " + e.getMessage());
            return EXIT_CONVERSION_ERROR;
        }
        return EXIT_OK;
    }

    private static int interactive(BufferedReader in, PrintStream out, PrintStream err, int precision) {
        out.println("Unit converter - type e.g. '10 km mi', blank line or 'quit' to exit.");
        out.println("Type 'list' for the supported units.");
        out.println();
        while (true) {
            out.print("> ");
            out.flush();
            String line;
            try {
                line = in.readLine();
            } catch (IOException e) {
                err.println("Error: cannot read input (" + e.getMessage() + ").");
                return EXIT_CONVERSION_ERROR;
            }
            if (line == null) {
                out.println();
                return EXIT_OK;
            }
            String trimmed = line.trim();
            if (trimmed.isEmpty() || trimmed.equalsIgnoreCase("quit")
                    || trimmed.equalsIgnoreCase("exit") || trimmed.equalsIgnoreCase("q")) {
                return EXIT_OK;
            }
            if (trimmed.equalsIgnoreCase("list")) {
                printUnits(null, out, err);
                continue;
            }
            String[] parts = trimmed.split("\\s+");
            if (parts.length != 3) {
                err.println("Expected: <value> <from_unit> <to_unit>");
                continue;
            }
            try {
                out.println(UnitConverter.convertText(parts[0], parts[1], parts[2], precision));
            } catch (UnitConverter.ConversionException e) {
                err.println("Error: " + e.getMessage());
            }
        }
    }

    private static void printUsage(PrintStream stream) {
        stream.println("Usage: java Main [options] <value> <from_unit> <to_unit>");
        stream.println();
        stream.println("Convert between units of length, mass, temperature and volume.");
        stream.println("Start with no arguments to enter interactive mode.");
        stream.println();
        stream.println("Options:");
        stream.println("  --list [category]   list supported units (all categories by default)");
        stream.println("  -p, --precision N   significant digits to print (default: 6)");
        stream.println("  -h, --help          show this help");
        stream.println();
        stream.println("Examples:");
        stream.println("  java Main 10 km mi");
        stream.println("  java Main -40 c f");
        stream.println("  java Main --list temperature");
        stream.println("  java Main 2.5 kg lb -p 3");
    }
}
