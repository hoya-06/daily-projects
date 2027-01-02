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
import java.util.ArrayList;
import java.util.List;

/**
 * Day 021 — reading the script bytes, decoding them strictly and splitting
 * lines.
 *
 * <p>The bytes must be valid UTF-8; one leading byte-order mark is dropped,
 * and an invalid sequence is reported with its byte offset from the start of
 * the input. A line ends at LF, CRLF or a bare CR; the terminator is not part
 * of the line's text and a trailing terminator does not start an extra empty
 * line.
 */
public final class SourceReader {

    /** Name used in messages when the script comes from standard input. */
    public static final String STDIN_NAME = "<stdin>";

    /** A decoded script: the name to show and its lines without terminators. */
    public record Source(String name, List<String> lines) {
    }

    private static final char BOM = '\uFEFF';

    private SourceReader() {
        // utility class
    }

    /**
     * Reads {@code path}, or standard input when it is {@code -}.
     *
     * @throws InputException when the input is missing, unreadable or not UTF-8
     */
    public static Source read(String path, InputStream stdin) throws InputException {
        if ("-".equals(path)) {
            try {
                byte[] data = stdin.readAllBytes();
                return new Source(STDIN_NAME, splitLines(decode(data, STDIN_NAME)));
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
        return new Source(path, splitLines(decode(data, path)));
    }

    /** Decodes {@code data} as UTF-8, rejecting anything malformed. */
    public static String decode(byte[] data, String name) throws InputException {
        CharsetDecoder decoder = StandardCharsets.UTF_8.newDecoder()
                .onMalformedInput(CodingErrorAction.REPORT)
                .onUnmappableCharacter(CodingErrorAction.REPORT);

        ByteBuffer input = ByteBuffer.wrap(data);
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

    /**
     * Splits {@code text} at LF, CRLF and bare CR. A trailing terminator does
     * not start an extra empty line.
     */
    public static List<String> splitLines(String text) {
        List<String> lines = new ArrayList<>();
        int start = 0;
        int index = 0;
        int length = text.length();
        while (index < length) {
            char c = text.charAt(index);
            if (c == '\n') {
                lines.add(text.substring(start, index));
                index++;
                start = index;
            } else if (c == '\r') {
                lines.add(text.substring(start, index));
                index++;
                if (index < length && text.charAt(index) == '\n') {
                    index++;
                }
                start = index;
            } else {
                index++;
            }
        }
        if (start < length) {
            lines.add(text.substring(start));
        }
        return lines;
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
