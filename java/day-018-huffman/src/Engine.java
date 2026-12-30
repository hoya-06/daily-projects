import java.util.ArrayList;
import java.util.List;

/**
 * Day 18 — executing a parsed script against a Huffman coder.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Execution walks the
 * operations in order, collecting the lines output-producing commands print.
 * A runtime failure raises {@link ScriptException} at the position of the
 * failing command, and no partial output is returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Runs {@code ops} on a fresh coder and returns outputs and statistics. */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        Huffman coder = new Huffman();
        List<String> lines = new ArrayList<>();
        long operations = 0;

        for (Op op : ops) {
            String kind = op.kind();
            try {
                switch (kind) {
                    case "text" -> coder.setText(op.args().isEmpty() ? null : op.args().get(0));
                    case "clearText" -> coder.clearText();
                    case "freq" -> coder.setFreq(op.symbol(), op.freq());
                    case "build" -> coder.build();
                    case "codes" -> lines.addAll(coder.codesLines());
                    case "encode" -> lines.add(coder.encode(op.args().isEmpty()
                            ? null : op.args().get(0)));
                    case "decode" -> lines.add(coder.decode(op.args().isEmpty()
                            ? null : op.args().get(0)));
                    case "tree" -> lines.addAll(coder.treeLines());
                    case "dump" -> lines.addAll(coder.dumpLines());
                    case "clear" -> coder.clear();
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + kind + "'.");
                }
            } catch (HuffmanException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }
            operations++;
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(operations, coder.builds(), coder.heapPushes(), coder.heapPops(),
                coder.comparisons(), coder.merges(), coder.encodes(), coder.decodes(),
                coder.encodedBits(), coder.decodedChars(), coder.symbolCount(),
                coder.treeNodes(), coder.lastCodeLength(), output.toString());
    }
}
