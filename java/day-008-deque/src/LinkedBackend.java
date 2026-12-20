import java.util.ArrayList;
import java.util.List;

/**
 * Day 8 — a deque over a doubly linked list of nodes.
 *
 * <p>Each push allocates one node and each pop releases it; there is never a
 * block reallocation. Operations at either end are O(1); {@code get} walks
 * from the nearer end, at most {@code size / 2} steps.
 */
public final class LinkedBackend implements DequeBackend {

    /** One cell of the doubly linked list. */
    private static final class Node {
        String value;
        Node prev;
        Node next;

        Node(String value) {
            this.value = value;
        }
    }

    private Node head;
    private Node tail;
    private int size;
    private final Integer limit;

    /** Creates a linked-list-backed deque with an optional capacity limit. */
    public LinkedBackend(Integer limit) {
        this.limit = limit;
    }

    @Override
    public String backendName() {
        return "list";
    }

    private void ensureRoom(String command) {
        if (limit != null && size == limit) {
            throw new DequeException(command + " exceeds the capacity of " + limit + ".");
        }
    }

    @Override
    public void pushFront(String value) {
        ensureRoom("push_front");
        Node node = new Node(value);
        node.next = head;
        if (head != null) {
            head.prev = node;
        } else {
            tail = node;
        }
        head = node;
        size++;
    }

    @Override
    public void pushBack(String value) {
        ensureRoom("push_back");
        Node node = new Node(value);
        node.prev = tail;
        if (tail != null) {
            tail.next = node;
        } else {
            head = node;
        }
        tail = node;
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
        Node node = head;
        head = node.next;
        if (head != null) {
            head.prev = null;
        } else {
            tail = null;
        }
        node.next = null;
        size--;
        return node.value;
    }

    @Override
    public String popBack() {
        requireElement("pop_back");
        Node node = tail;
        tail = node.prev;
        if (tail != null) {
            tail.next = null;
        } else {
            head = null;
        }
        node.prev = null;
        size--;
        return node.value;
    }

    @Override
    public String peekFront() {
        requireElement("peek_front");
        return head.value;
    }

    @Override
    public String peekBack() {
        requireElement("peek_back");
        return tail.value;
    }

    @Override
    public String get(int index) {
        if (index >= size) {
            throw new DequeException("index " + index + " is out of range for size " + size + ".");
        }
        Node node;
        if (index < size - 1 - index) {
            node = head;
            for (int step = 0; step < index; step++) {
                node = node.next;
            }
        } else {
            node = tail;
            for (int step = 0; step < size - 1 - index; step++) {
                node = node.prev;
            }
        }
        return node.value;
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
        Node node = head;
        while (node != null) {
            Node following = node.next;
            node.prev = null;
            node.next = null;
            node = following;
        }
        head = null;
        tail = null;
        size = 0;
    }

    @Override
    public List<String> values() {
        List<String> result = new ArrayList<>(size);
        Node node = head;
        while (node != null) {
            result.add(node.value);
            node = node.next;
        }
        return result;
    }

    @Override
    public Integer capacity() {
        return null;
    }

    @Override
    public Integer limit() {
        return limit;
    }

    @Override
    public int reallocations() {
        return 0;
    }

    @Override
    public Integer nodes() {
        return size;
    }
}
