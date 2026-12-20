import java.util.List;

/**
 * Day 8 — the interface both deque backends implement.
 *
 * <p>{@link CircularArrayBackend} is a growable circular array (ring buffer);
 * {@link LinkedBackend} is a doubly linked list of nodes. The engine only
 * talks to this interface, so both backends are held to the same observable
 * behaviour by construction.
 */
public interface DequeBackend {

    /** The name shown in reports: {@code array} or {@code list}. */
    String backendName();

    /** Inserts {@code value} at the front. */
    void pushFront(String value);

    /** Inserts {@code value} at the back. */
    void pushBack(String value);

    /** Removes and returns the front value. */
    String popFront();

    /** Removes and returns the back value. */
    String popBack();

    /** Returns the front value without removing it. */
    String peekFront();

    /** Returns the back value without removing it. */
    String peekBack();

    /** Returns the value at {@code index}, counting from the front. */
    String get(int index);

    /** Number of elements currently in the deque. */
    int size();

    /** Whether the deque is empty. */
    boolean isEmpty();

    /** Removes every element. */
    void clear();

    /** Values from front to back. */
    List<String> values();

    /** Current array capacity, or {@code null} for the linked backend. */
    Integer capacity();

    /** Capacity limit, or {@code null} when the deque may grow without bound. */
    Integer limit();

    /** Number of array growth reallocations (always 0 for the linked backend). */
    int reallocations();

    /** Live node count, or {@code null} for the array backend. */
    Integer nodes();
}
