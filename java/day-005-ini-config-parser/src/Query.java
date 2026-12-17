/**
 * Day 5 — the {@code --get} query: grammar, splitting and lookup.
 *
 * <p>A query names one key of the merged configuration. It is either a bare key,
 * which means the global section, or a section name and a key joined by a dot,
 * such as {@code server.port}. Section names may themselves contain dots, so the
 * section part is the longest leading part of the query that names a section the
 * configuration actually has — {@code db.local.host} finds {@code [db.local]} and
 * {@code host}, while {@code db.host} finds {@code [db]} and {@code host}.
 *
 * <p>A query that breaks the little grammar above is a usage error, while a
 * well-formed query that matches no key is a lookup error. Both exit with
 * status 2.
 */
public final class Query {

    private Query() {
        // utility class
    }

    /** The value of {@code --get} does not follow the query grammar. */
    public static final class SyntaxException extends Exception {
        private static final long serialVersionUID = 1L;

        public SyntaxException(String message) {
            super(message);
        }
    }

    /** A well-formed query names no value in the merged configuration. */
    public static final class LookupException extends Exception {
        private static final long serialVersionUID = 1L;

        public LookupException(String message) {
            super(message);
        }
    }

    /** @throws SyntaxException when {@code text} is not a query */
    public static void check(String text) throws SyntaxException {
        if (text.isEmpty()) {
            throw new SyntaxException("invalid query '': a query must not be empty.");
        }
        if (text.endsWith(".")) {
            throw new SyntaxException("invalid query '" + text
                    + "': a key name is missing after the last '.'.");
        }
        if (text.contains("..")) {
            throw new SyntaxException("invalid query '" + text
                    + "': a section or key name is missing between two dots.");
        }
    }

    /** Splits {@code text} into a section name and a key, using the sections present. */
    public static String[] split(Config config, String text) {
        if (text.startsWith(".")) {
            return new String[] {"", text.substring(1)};
        }
        if (text.indexOf('.') < 0) {
            return new String[] {"", text};
        }

        for (int position = text.length() - 1; position >= 0; position--) {
            if (text.charAt(position) != '.') {
                continue;
            }
            String candidate = text.substring(0, position);
            if (config.section(candidate) != null) {
                return new String[] {candidate, text.substring(position + 1)};
            }
        }

        int first = text.indexOf('.');
        return new String[] {text.substring(0, first), text.substring(first + 1)};
    }

    /**
     * Returns the value {@code text} names.
     *
     * @throws LookupException when no section or key matches
     */
    public static Value resolve(Config config, String text) throws LookupException {
        String[] parts = split(config, text);
        String sectionName = parts[0];
        String keyName = parts[1];

        Config.Section section = config.section(sectionName);
        if (section == null) {
            if (sectionName.isEmpty()) {
                throw new LookupException("query '" + text + "': there are no global keys.");
            }
            throw new LookupException("query '" + text + "': no section named \""
                    + sectionName + "\".");
        }

        Config.Key key = section.find(keyName);
        if (key == null) {
            String where = sectionName.isEmpty()
                    ? "the global section"
                    : "section \"" + sectionName + "\"";
            throw new LookupException("query '" + text + "': " + where + " has no key \""
                    + keyName + "\".");
        }
        return key.value();
    }
}
