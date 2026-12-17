import java.io.FileDescriptor;
import java.io.FileOutputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;

/**
 * Day 5 — entry point.
 *
 * <p>Kept to a few lines so that every behaviour lives in {@link Cli} and can be
 * tested without starting a process. The two streams are UTF-8 whatever the
 * platform's default charset is: a report with Hangul in it must reach the
 * terminal as the same bytes the Python and C versions write.
 */
public final class Main {

    private Main() {
        // entry point only
    }

    public static void main(String[] args) {
        PrintStream out = new PrintStream(new FileOutputStream(FileDescriptor.out), false,
                StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(new FileOutputStream(FileDescriptor.err), true,
                StandardCharsets.UTF_8);
        System.exit(Cli.run(args, out, err, System.in));
    }
}
