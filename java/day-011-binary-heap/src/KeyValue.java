/**
 * Day 11 — a key/value pair as reported by {@code --stats} and {@code --json}
 * (without the internal insertion sequence number).
 */
public record KeyValue(String key, String value) {

    /** The {@code key=value} text used in the stats report. */
    public String label() {
        return key + "=" + value;
    }
}
