import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Day 3 — an RFC 4180 CSV reader, written as an explicit state machine.
 *
 * <p>The grammar is the one the Python and C versions implement, character for
 * character:
 *
 * <ul>
 *   <li>a <b>record</b> ends at {@code \r\n}, at a bare {@code \r}, or at
 *       {@code \n}; the last one may end at the end of the document;</li>
 *   <li>a <b>field</b> is either unquoted or quoted, and inside the quotes a
 *       delimiter, a record terminator and {@code ""} (one literal quote) are
 *       ordinary characters;</li>
 *   <li>after a closing quote only a delimiter, a record terminator or the end
 *       of the document may follow;</li>
 *   <li>a quote inside an unquoted field is an error, not a literal — a field
 *       that contains a quote has to be quoted, and guessing what the writer
 *       meant is how CSV readers lose data;</li>
 *   <li>a final record terminator opens no extra record, while a blank line in
 *       the middle is a record with one empty field, which is what RFC 4180
 *       says it is.</li>
 * </ul>
 *
 * <p>The text is handled as Unicode code points rather than as {@code char}s, so
 * a column number counts one for an emoji or a Hangul syllable, exactly as the
 * Python version's strings and the C version's {@code uint32_t} array do.
 */
public final class CsvParser {

    private static final int CARRIAGE_RETURN = '\r';
    private static final int LINE_FEED = '\n';
    private static final int QUOTE = '"';

    private final int[] points;
    private final int delimiter;
    private int index;
    private int line = 1;
    private int column = 1;

    private CsvParser(int[] points, int delimiter) {
        this.points = points;
        this.delimiter = delimiter;
    }

    /**
     * Parses {@code text} into a {@link Table}.
     *
     * @param delimiter one character, already validated by the CLI
     * @throws CsvException when the document breaks the grammar or the header rules
     */
    public static Table parse(String text, int delimiter) throws CsvException {
        String document = text.startsWith("\uFEFF") ? text.substring(1) : text;
        if (document.isEmpty()) {
            throw new CsvException("input is empty: no header row.");
        }

        CsvParser parser = new CsvParser(document.codePoints().toArray(), delimiter);
        List<String> header = parser.parseRecord();
        validateHeader(header);

        List<List<String>> rows = new ArrayList<>();
        while (parser.hasMore()) {
            int startLine = parser.line;
            List<String> record = parser.parseRecord();
            if (record.size() != header.size()) {
                throw new CsvException(fieldCountMessage(startLine, record.size(), header.size()));
            }
            rows.add(record);
        }
        return new Table(header, rows);
    }

    private boolean hasMore() {
        return index < points.length;
    }

    /** Reads one record and leaves the cursor after its terminator. */
    private List<String> parseRecord() throws CsvException {
        List<String> fields = new ArrayList<>();
        while (true) {
            fields.add(parseField());
            if (index >= points.length) {
                return fields;
            }
            int current = points[index];
            takeUnit(null);
            if (current != delimiter) {
                return fields;
            }
        }
    }

    private String parseField() throws CsvException {
        if (index < points.length && points[index] == QUOTE) {
            return parseQuotedField();
        }
        return parseUnquotedField();
    }

    private String parseUnquotedField() throws CsvException {
        int start = index;
        while (index < points.length) {
            int point = points[index];
            if (point == delimiter || point == CARRIAGE_RETURN || point == LINE_FEED) {
                break;
            }
            if (point == QUOTE) {
                throw CsvException.at(line, column, "quote in unquoted field.");
            }
            index++;
            column++;
        }
        return new String(points, start, index - start);
    }

    private String parseQuotedField() throws CsvException {
        int openLine = line;
        int openColumn = column;
        index++;
        column++;

        StringBuilder value = new StringBuilder();
        while (true) {
            if (index >= points.length) {
                throw CsvException.at(openLine, openColumn, "unterminated quoted field.");
            }
            if (points[index] != QUOTE) {
                takeUnit(value);
                continue;
            }
            index++;
            column++;
            if (index < points.length && points[index] == QUOTE) {
                index++;
                column++;
                value.append('"');
                continue;
            }
            if (index < points.length) {
                int following = points[index];
                if (following != delimiter && following != CARRIAGE_RETURN && following != LINE_FEED) {
                    throw CsvException.at(line, column, "unexpected character after closing quote.");
                }
            }
            return value.toString();
        }
    }

    /**
     * Consumes one character, or a {@code \r\n} pair as a single line break.
     *
     * @param sink where the consumed text goes, or null to drop it
     */
    private void takeUnit(StringBuilder sink) {
        if (points[index] == CARRIAGE_RETURN
                && index + 1 < points.length
                && points[index + 1] == LINE_FEED) {
            index += 2;
            line++;
            column = 1;
            if (sink != null) {
                sink.append('\r').append('\n');
            }
            return;
        }

        int point = points[index++];
        if (point == CARRIAGE_RETURN || point == LINE_FEED) {
            line++;
            column = 1;
        } else {
            column++;
        }
        if (sink != null) {
            sink.appendCodePoint(point);
        }
    }

    /** Rejects an empty or repeated column name, naming the columns involved. */
    private static void validateHeader(List<String> header) throws CsvException {
        Map<String, Integer> seen = new HashMap<>();
        for (int position = 1; position <= header.size(); position++) {
            String name = header.get(position - 1);
            if (name.isEmpty()) {
                throw new CsvException("empty column name in header (column " + position + ").");
            }
            Integer earlier = seen.put(name, position);
            if (earlier != null) {
                throw new CsvException("duplicate column name '" + name
                        + "' (columns " + earlier + " and " + position + ").");
            }
        }
    }

    private static String fieldCountMessage(int line, int actual, int expected) {
        String noun = actual == 1 ? "field" : "fields";
        return "line " + line + ": this record has " + actual + " " + noun
                + ", but the header has " + expected + ".";
    }
}
