import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.CharBuffer;
import java.nio.charset.CharsetDecoder;
import java.nio.charset.CoderResult;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import java.nio.file.AccessDeniedException;
import java.nio.file.FileSystemException;
import java.nio.file.Files;
import java.nio.file.NoSuchFileException;
import java.nio.file.Path;

/**
 * Day 6 — reading the input bytes and decoding them strictly.
 *
 * <p>Expressions are bytes on disk (or in standard input) and text in the
 * parser. The step between the two is allowed to fail, and when it does it
 * says where: the byte offset of the first sequence that is not valid UTF-8.
 * One leading byte-order mark is dropped, because editors add one on purpose
 * and it is not part of the program.
 */
public final class SourceReader {

    /** Name used in reports when the input comes from standard input. */
    public static final String STDIN_NAME = "<stdin>";

    /** Name used when the program comes from --eval instead of a file. */
    public static final String EVAL_NAME = "<expr>";

    /** The character a leading U+FEFF decodes to. */
    private static final char BOM = '\uFEFF';

    private SourceReader() {
        // utility class
    }

    /** A decoded input: the name to show and its text. */
    public record Source(String name, String text) {
    }

    /** The input could not be read, or was not valid UTF-8. */
    public static final class InputException extends Exception {
        private static final long serialVersionUID = 1L;

        public InputException(String message) {
            super(message);
        }
    }

    /**
     * Reads {@code path}, or standard input when it is {@code -}.
     *
     * @throws InputException when the input is missing, unreadable or not UTF-8
     */
    public static Source read(String path, InputStream stdin) throws InputException {
        if ("-".equals(path)) {
            try {
                return new Source(STDIN_NAME, decode(stdin.readAllBytes(), STDIN_NAME));
            } catch (IOException e) {
                throw new InputException("cannot read " + STDIN_NAME + ": " + reason(e));
            }
        }

        byte[] data;
        try {
            data = Files.readAllBytes(Path.of(path));
        } catch (NoSuchFileException e) {
            throw new InputException("cannot read '" + path + "': No such file or directory");
        } catch (AccessDeniedException e) {
            throw new InputException("cannot read '" + path + "': Permission denied");
        } catch (FileSystemException e) {
            throw new InputException("cannot read '" + path + "': " + reason(e));
        } catch (IOException e) {
            throw new InputException("cannot read '" + path + "': " + reason(e));
        }
        return new Source(path, decode(data, path));
    }

    /** Decodes {@code data} as UTF-8, rejecting anything malformed. */
    public static String decode(byte[] data, String name) throws InputException {
        CharsetDecoder decoder = StandardCharsets.UTF_8.newDecoder()
                .onMalformedInput(CodingErrorAction.REPORT)
                .onUnmappableCharacter(CodingErrorAction.REPORT);

        ByteBuffer input = ByteBuffer.wrap(data);
        // UTF-8 never decodes to more characters than it has bytes.
        CharBuffer output = CharBuffer.allocate(data.length + 1);
        CoderResult result = decoder.decode(input, output, true);
        if (result.isError()) {
            throw new InputException(invalidUtf8(name, input.position()));
        }
        result = decoder.flush(output);
        if (result.isError()) {
            throw new InputException(invalidUtf8(name, input.position()));
        }

        output.flip();
        String text = output.toString();
        if (!text.isEmpty() && text.charAt(0) == BOM) {
            return text.substring(1);
        }
        return text;
    }

    private static String invalidUtf8(String name, int offset) {
        return "'" + name + "' is not valid UTF-8 (byte offset " + offset + ").";
    }

    private static String reason(IOException e) {
        if (e instanceof FileSystemException files
                && files.getReason() != null
                && !files.getReason().isEmpty()) {
            return files.getReason();
        }
        return e.getMessage() == null ? e.getClass().getSimpleName() : e.getMessage();
    }
}
