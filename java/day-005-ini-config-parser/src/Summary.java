import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Day 5 — the deterministic summary of a merged configuration.
 *
 * <p>The summary answers "what did these files end up saying" without printing
 * every value: how many files were layered and how many assignments replaced an
 * earlier one, how many named sections and keys there are (split into the global
 * section and the named ones), how many keys have each type, the longest key path
 * and the longest value measured in code points, and one line of key counts per
 * section.
 */
public final class Summary {

    /** Code points shown in a preview before the ellipsis. */
    public static final int PREVIEW_LIMIT = 32;

    /** Appended to a preview that was cut. */
    public static final String ELLIPSIS = "…";

    /** One section of the report: its name ({@code null} for global) and key count. */
    public record SectionCount(String name, int keys) {
    }

    private final List<String> sources;
    private final int sectionCount;
    private final int keyCount;
    private final int globalKeyCount;
    private final int sectionKeyCount;
    private final int[] typeCounts;
    private final int overrides;
    private final String longestKey;
    private final int longestKeyLength;
    private final String longestValue;
    private final int longestValueLength;
    private final List<SectionCount> sections;

    private Summary(List<String> sources, int sectionCount, int keyCount, int globalKeyCount,
                    int sectionKeyCount, int[] typeCounts, int overrides, String longestKey,
                    int longestKeyLength, String longestValue, int longestValueLength,
                    List<SectionCount> sections) {
        this.sources = sources;
        this.sectionCount = sectionCount;
        this.keyCount = keyCount;
        this.globalKeyCount = globalKeyCount;
        this.sectionKeyCount = sectionKeyCount;
        this.typeCounts = typeCounts;
        this.overrides = overrides;
        this.longestKey = longestKey;
        this.longestKeyLength = longestKeyLength;
        this.longestValue = longestValue;
        this.longestValueLength = longestValueLength;
        this.sections = sections;
    }

    /** The full name of a key: {@code section.key}, or just {@code key} when global. */
    public static String keyPath(String section, String key) {
        return section.isEmpty() ? key : section + "." + key;
    }

    /** Number of Unicode code points in {@code text}. */
    public static int lengthInCodePoints(String text) {
        return text.codePointCount(0, text.length());
    }

    /** The first {@link #PREVIEW_LIMIT} code points of {@code text}, cut with {@code …}. */
    public static String preview(String text) {
        int length = lengthInCodePoints(text);
        if (length <= PREVIEW_LIMIT) {
            return text;
        }
        return text.substring(0, text.offsetByCodePoints(0, PREVIEW_LIMIT)) + ELLIPSIS;
    }

    /** Computes the summary of {@code config}. */
    public static Summary of(Config config) {
        List<Map.Entry<String, Config.Key>> pairs = config.keys();
        List<Config.Section> named = config.namedSections();

        String longestKey = null;
        int longestKeyLength = -1;
        String longestValue = null;
        int longestValueLength = -1;
        int globalKeyCount = 0;

        for (Map.Entry<String, Config.Key> pair : pairs) {
            String sectionName = pair.getKey();
            Config.Key key = pair.getValue();
            if (sectionName.isEmpty()) {
                globalKeyCount++;
            }

            String path = keyPath(sectionName, key.name());
            int pathLength = lengthInCodePoints(path);
            if (pathLength > longestKeyLength) {
                longestKey = path;
                longestKeyLength = pathLength;
            }

            String text = key.value().text();
            int textLength = lengthInCodePoints(text);
            if (textLength > longestValueLength) {
                longestValue = text;
                longestValueLength = textLength;
            }
        }

        List<SectionCount> sections = new ArrayList<>();
        for (Config.Section section : config.orderedSections()) {
            sections.add(new SectionCount(
                    section.name().isEmpty() ? null : section.name(), section.size()));
        }

        return new Summary(
                List.copyOf(config.sources()),
                named.size(),
                pairs.size(),
                globalKeyCount,
                pairs.size() - globalKeyCount,
                config.typeCounts(),
                config.overrides(),
                longestKey,
                longestKeyLength,
                longestValue,
                longestValueLength,
                List.copyOf(sections));
    }

    public List<String> sources() {
        return sources;
    }

    public int sectionCount() {
        return sectionCount;
    }

    public int keyCount() {
        return keyCount;
    }

    public int globalKeyCount() {
        return globalKeyCount;
    }

    public int sectionKeyCount() {
        return sectionKeyCount;
    }

    public int typeCount(int kind) {
        return typeCounts[kind];
    }

    public int overrides() {
        return overrides;
    }

    public String longestKey() {
        return longestKey;
    }

    public int longestKeyLength() {
        return longestKeyLength;
    }

    public String longestValue() {
        return longestValue;
    }

    public int longestValueLength() {
        return longestValueLength;
    }

    public List<SectionCount> sections() {
        return sections;
    }
}
