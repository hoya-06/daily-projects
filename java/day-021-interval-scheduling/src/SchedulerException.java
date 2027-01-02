/**
 * Day 021 — an operation cannot be carried out by the interval scheduler
 * (duplicate interval, missing interval, weight overflow).
 */
public final class SchedulerException extends Exception {
    private static final long serialVersionUID = 1L;

    public SchedulerException(String message) {
        super(message);
    }
}
