import java.util.List;

/**
 * Day 4 — the JSON value tree.
 *
 * <p>One record per JSON value type. An object keeps its members in document
 * order and a number keeps the literal text it was written as rather than
 * becoming a {@code double}: {@code 0.1}, {@code 1e400} and
 * {@code 12345678901234567890} would lose digits or overflow, and the summary
 * has to report the number someone actually wrote.
 */
public interface JsonNode {

    /** The name the reports use for this value's kind. */
    String kind();

    /** The six kinds in the fixed order the reports print them. */
    String[] KINDS = {"object", "array", "string", "number", "boolean", "null"};

    /** A JSON object: member names in document order, duplicates already rejected. */
    record ObjectNode(List<Member> members) implements JsonNode {
        public ObjectNode {
            members = List.copyOf(members);
        }

        @Override
        public String kind() {
            return "object";
        }
    }

    /** One object member. */
    record Member(String key, JsonNode value) {
    }

    /** A JSON array: elements in document order. */
    record ArrayNode(List<JsonNode> elements) implements JsonNode {
        public ArrayNode {
            elements = List.copyOf(elements);
        }

        @Override
        public String kind() {
            return "array";
        }
    }

    /** A JSON string, held as the decoded text. */
    record StringNode(String value) implements JsonNode {
        @Override
        public String kind() {
            return "string";
        }
    }

    /** A JSON number, held as its original literal text. */
    record NumberNode(String literal) implements JsonNode {
        @Override
        public String kind() {
            return "number";
        }
    }

    /** {@code true} or {@code false}. */
    record BooleanNode(boolean value) implements JsonNode {
        @Override
        public String kind() {
            return "boolean";
        }
    }

    /** {@code null}. */
    record NullNode() implements JsonNode {
        @Override
        public String kind() {
            return "null";
        }
    }
}
