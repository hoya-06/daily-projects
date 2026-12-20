import java.util.ArrayList;
import java.util.List;

/**
 * Day 8 — a deque over a growable circular array (ring buffer).
 *
 * <p>Elements live in a fixed {@code String[]} of slots. {@code head} is the
 * slot of the front element, and the element at logical position {@code i}
 * sits at {@code (head + i) % capacity}. Every operation is O(1) amortised;
 * when the array is full it is replaced by one of twice the size (clamped to
 * the capacity limit), copying the elements in logical order, and the growth
 * is counted as a reallocation.
 */
public final class CircularArrayBackend implements DequeBackend {

    /** Capacity of a new array deque before it grows. */
    public static final int INITIAL_CAPACITY = 8;

    private String[] slots;
    private int capacity;
    private int head;
    private int size;
    private int reallocations;
    private final Integer limit;

    /** Creates an array-backed deque with an optional capacity limit. */
    public CircularArrayBackend(Integer limit) {
        this.limit = limit;
        this.capacity = limit == null ? INITIAL_CAPACITY : Math.min(INITIAL_CAPACITY, limit);
        this.slots = new String[capacity];
    }

    @Override
    public String backendName() {
        return "array";
    }

    private void ensureRoom(String command) {
        if (limit != null && size == limit) {
            throw new DequeException(command + " exceeds the capacity of " + limit + ".");
        }
        if (size == capacity) {
            grow();
        }
    }

    private void grow() {
        int newCapacity = limit == null ? capacity * 2 : Math.min(capacity * 2, limit);
        String[] grown = new String[newCapacity];
        for (int offset = 0; offset < size; offset++) {
            grown[offset] = slots[(head + offset) % capacity];
        }
        slots = grown;
        head = 0;
        capacity = newCapacity;
        reallocations++;
    }

    @Override
    public void pushFront(String value) {
        ensureRoom("push_front");
        head = Math.floorMod(head - 1, capacity);
        slots[head] = value;
        size++;
    }

    @Override
    public void pushBack(String value) {
        ensureRoom("push_back");
        slots[(head + size) % capacity] = value;
        size++;
    }

    private void requireElement(String command) {
        if (size == 0) {
            throw new DequeException(command + " on an empty deque.");
        }
    }

    @Override
    public String popFront() {
        requireElement("pop_front");
        String value = slots[head];
        slots[head] = null;
        head = (head + 1) % capacity;
        size--;
        return value;
    }

    @Override
    public String popBack() {
        requireElement("pop_back");
        int index = (head + size - 1) % capacity;
        String value = slots[index];
        slots[index] = null;
        size--;
        return value;
    }

    @Override
    public String peekFront() {
        requireElement("peek_front");
        return slots[head];
    }

    @Override
    public String peekBack() {
        requireElement("peek_back");
        return slots[(head + size - 1) % capacity];
    }

    @Override
    public String get(int index) {
        if (index >= size) {
            throw new DequeException("index " + index + " is out of range for size " + size + ".");
        }
        return slots[(head + index) % capacity];
    }

    @Override
    public int size() {
        return size;
    }

    @Override
    public boolean isEmpty() {
        return size == 0;
    }

    @Override
    public void clear() {
        for (int offset = 0; offset < size; offset++) {
            slots[(head + offset) % capacity] = null;
        }
        head = 0;
        size = 0;
    }

    @Override
    public List<String> values() {
        List<String> result = new ArrayList<>(size);
        for (int offset = 0; offset < size; offset++) {
            result.add(slots[(head + offset) % capacity]);
        }
        return result;
    }

    @Override
    public Integer capacity() {
        return capacity;
    }

    @Override
    public Integer limit() {
        return limit;
    }

    @Override
    public int reallocations() {
        return reallocations;
    }

    @Override
    public Integer nodes() {
        return null;
    }
}
