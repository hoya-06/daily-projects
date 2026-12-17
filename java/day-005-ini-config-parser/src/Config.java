import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Day 5 — the merged configuration: sections, keys, and which layer won.
 *
 * <p>Files are layered in the order they were given. A key defined again by a
 * later file takes that file's value and keeps its place, so the report order
 * follows the first file that mentioned it; the number of such replacements is
 * counted as {@code overrides}. Within one file a repeated key is a parse error,
 * so an override can only ever come from a later file.
 *
 * <p>The global section has the empty name. It is reported first whenever it
 * holds a key, and named sections follow in the order they were first seen.
 */
public final class Config {

    /** One key of a section and the value it finally holds. */
    public static final class Key {
        private final String name;
        private Value value;

        Key(String name, Value value) {
            this.name = name;
            this.value = value;
        }

        public String name() {
            return name;
        }

        public Value value() {
            return value;
        }
    }

    /** One section: its name and its keys in first-definition order. */
    public static final class Section {
        private final String name;
        private final List<Key> keys = new ArrayList<>();
        private final Map<String, Integer> positions = new LinkedHashMap<>();

        Section(String name) {
            this.name = name;
        }

        public String name() {
            return name;
        }

        public List<Key> keys() {
            return keys;
        }

        public int size() {
            return keys.size();
        }

        /** The key named {@code name}, or {@code null}. */
        public Key find(String name) {
            Integer position = positions.get(name);
            return position == null ? null : keys.get(position);
        }

        /** Adds {@code name}, or replaces the value of the key already there. */
        void set(String name, Value value) {
            Integer position = positions.get(name);
            if (position == null) {
                positions.put(name, keys.size());
                keys.add(new Key(name, value));
            } else {
                keys.get(position).value = value;
            }
        }
    }

    private final List<String> sources = new ArrayList<>();
    private final List<Section> sections = new ArrayList<>();
    private final Map<String, Section> byName = new LinkedHashMap<>();
    private int overrides;

    private Config() {
    }

    /** Merges parsed files, later ones overriding earlier ones. */
    public static Config merge(List<IniParser.Document> documents) {
        Config config = new Config();
        for (IniParser.Document document : documents) {
            config.sources.add(document.source());
            for (IniParser.Assignment assignment : document.assignments()) {
                Section section = config.require(assignment.section());
                if (section.find(assignment.key()) != null) {
                    config.overrides++;
                }
                section.set(assignment.key(), assignment.value());
            }
        }
        return config;
    }

    public List<String> sources() {
        return sources;
    }

    public int overrides() {
        return overrides;
    }

    /** The section named {@code name}, or {@code null} when it holds no key. */
    public Section section(String name) {
        return byName.get(name);
    }

    /** The section named {@code name}, created empty when it does not exist yet. */
    public Section require(String name) {
        Section existing = byName.get(name);
        if (existing == null) {
            existing = new Section(name);
            byName.put(name, existing);
            sections.add(existing);
        }
        return existing;
    }

    /** The global section first when it holds keys, then creation order. */
    public List<Section> orderedSections() {
        List<Section> ordered = new ArrayList<>();
        Section global = byName.get("");
        if (global != null) {
            ordered.add(global);
        }
        for (Section section : sections) {
            if (!section.name().isEmpty()) {
                ordered.add(section);
            }
        }
        return ordered;
    }

    /** The sections with a name, in creation order. */
    public List<Section> namedSections() {
        List<Section> named = new ArrayList<>();
        for (Section section : sections) {
            if (!section.name().isEmpty()) {
                named.add(section);
            }
        }
        return named;
    }

    /** Every key as a (section name, key) pair, in report order. */
    public List<Map.Entry<String, Key>> keys() {
        List<Map.Entry<String, Key>> pairs = new ArrayList<>();
        for (Section section : orderedSections()) {
            for (Key key : section.keys()) {
                pairs.add(Map.entry(section.name(), key));
            }
        }
        return pairs;
    }

    /** How many keys the merged configuration holds. */
    public int keyCount() {
        int count = 0;
        for (Section section : sections) {
            count += section.size();
        }
        return count;
    }

    /** How many keys of each kind the merged configuration holds. */
    public int[] typeCounts() {
        int[] counts = new int[Value.Kind.values().length];
        for (Map.Entry<String, Key> pair : keys()) {
            counts[pair.getValue().value().kind().ordinal()]++;
        }
        return counts;
    }
}
