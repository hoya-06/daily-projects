/**
 * Day 2 — entry point.
 *
 * <p>Kept to a single line so that every behaviour lives in {@link Cli} and can
 * be tested without starting a process.
 */
public final class Main {

    private Main() {
        // entry point only
    }

    public static void main(String[] args) {
        System.exit(Cli.run(args, System.out, System.err, System.in));
    }
}
