/**
 * Day 11 — one {@code KEY=VALUE} entry of a {@code build} command.
 *
 * @param key   entry key (never empty)
 * @param value entry value (may be empty when the token ended with {@code =})
 */
public record Pair(String key, String value) {
}
