import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Objects;
import java.util.Random;

/**
 * Day 021 — tests for the interval scheduler (merge sort, greedy schedule,
 * weighted DP, merge), the script parser, the engine, the two reports and
 * the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out IntervalOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class IntervalOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private IntervalOpsTest() {
        // test runner only
    }

    /** A single assertion block. */
    private interface Check {
        void run() throws Exception;
    }

    /** The outcome of running the CLI in-process. */
    private record CliResult(int status, String out, String err) {
    }

    public static void main(String[] args) throws Exception {
        tempDir = Files.createTempDirectory("intervalops-test-");
        helperChecks();
        catalogChecks();
        mergeSortChecks();
        scheduleChecks();
        weightedChecks();
        mergeChecks();
        counterChecks();
        referenceChecks();
        sourceChecks();
        parserChecks();
        engineChecks();
        reportChecks();
        cliUsageChecks();
        cliRunChecks();
        cliInputChecks();
        reportResults();
    }

    // -- harness ------------------------------------------------------------

    private static void check(String name, Check body) {
        try {
            body.run();
            passed++;
        } catch (Throwable failure) {
            String message = failure.getMessage();
            failures.add(name + " — " + (message == null ? failure.toString() : message));
        }
    }

    private static void assertEquals(Object expected, Object actual) {
        if (!Objects.equals(expected, actual)) {
            throw new AssertionError("expected <" + expected + "> but was <" + actual + ">");
        }
    }

    private static void assertTrue(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static void assertFalse(boolean condition, String message) {
        if (condition) {
            throw new AssertionError(message);
        }
    }

    private static void assertContains(String haystack, String needle) {
        if (!haystack.contains(needle)) {
            throw new AssertionError("expected to contain <" + needle + "> but was:\n" + haystack);
        }
    }

    private static void assertThrows(String expectedMessage, Check body) {
        try {
            body.run();
        } catch (Exception e) {
            if (!Objects.equals(expectedMessage, e.getMessage())) {
                throw new AssertionError("expected error <" + expectedMessage + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        }
        throw new AssertionError("expected error <" + expectedMessage + "> but nothing failed");
    }

    private static CliResult cli(String... args) {
        return cli(args, new byte[0]);
    }

    private static CliResult cli(String[] args, byte[] stdin) {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        ByteArrayOutputStream err = new ByteArrayOutputStream();
        PrintStream outStream = new PrintStream(out, true, StandardCharsets.UTF_8);
        PrintStream errStream = new PrintStream(err, true, StandardCharsets.UTF_8);
        int status = Cli.run(args, outStream, errStream, new ByteArrayInputStream(stdin));
        return new CliResult(status, out.toString(StandardCharsets.UTF_8),
                err.toString(StandardCharsets.UTF_8));
    }

    private static void reportResults() {
        if (failures.isEmpty()) {
            System.out.println(passed + " checks passed.");
            return;
        }
        System.err.println(failures.size() + " of " + (passed + failures.size())
                + " checks failed:");
        for (String failure : failures) {
            System.err.println("  - " + failure);
        }
        System.exit(1);
    }

    private static Op parseLine(String text) throws ScriptException {
        return ScriptParser.parseLine(text, 1);
    }

    private static IntervalScheduler scheduler(String... specs) throws SchedulerException {
        IntervalScheduler scheduler = new IntervalScheduler();
        for (String spec : specs) {
            String[] parts = spec.split(",");
            String name = parts[0];
            long start = Long.parseLong(parts[1]);
            long end = Long.parseLong(parts[2]);
            long weight = parts.length > 3 ? Long.parseLong(parts[3]) : 1;
            scheduler.add(name, start, end, weight);
        }
        return scheduler;
    }

    private static RunResult run(String script) throws ScriptException, InputException {
        SourceReader.Source source = new SourceReader.Source("<test>",
                SourceReader.splitLines(script));
        return Engine.execute(ScriptParser.parse(source.lines()));
    }

    private static IntervalScheduler.Interval iv(String name, long start, long end, long weight) {
        return new IntervalScheduler.Interval(name, start, end, weight);
    }

    // -- independent references ---------------------------------------------

    private static long bruteMaxWeight(String[][] items) {
        int count = items.length;
        long best = 0;
        for (int mask = 0; mask < (1 << count); mask++) {
            List<String[]> chosen = new ArrayList<>();
            for (int i = 0; i < count; i++) {
                if ((mask & (1 << i)) != 0) {
                    chosen.add(items[i]);
                }
            }
            chosen.sort((a, b) -> {
                long sa = Long.parseLong(a[1]);
                long sb = Long.parseLong(b[1]);
                if (sa != sb) {
                    return Long.compare(sa, sb);
                }
                return Long.compare(Long.parseLong(a[2]), Long.parseLong(b[2]));
            });
            boolean ok = true;
            long lastEnd = -1;
            long total = 0;
            for (String[] item : chosen) {
                long start = Long.parseLong(item[1]);
                long end = Long.parseLong(item[2]);
                if (start < lastEnd) {
                    ok = false;
                    break;
                }
                lastEnd = end;
                total += Long.parseLong(item[3]);
            }
            if (ok && total > best) {
                best = total;
            }
        }
        return best;
    }

    private static int bruteMaxCount(String[][] items) {
        int count = items.length;
        int best = 0;
        for (int mask = 0; mask < (1 << count); mask++) {
            List<String[]> chosen = new ArrayList<>();
            for (int i = 0; i < count; i++) {
                if ((mask & (1 << i)) != 0) {
                    chosen.add(items[i]);
                }
            }
            chosen.sort((a, b) -> Long.compare(Long.parseLong(a[1]), Long.parseLong(b[1])));
            boolean ok = true;
            long lastEnd = -1;
            for (String[] item : chosen) {
                long start = Long.parseLong(item[1]);
                if (start < lastEnd) {
                    ok = false;
                    break;
                }
                lastEnd = Long.parseLong(item[2]);
            }
            if (ok && chosen.size() > best) {
                best = chosen.size();
            }
        }
        return best;
    }

    private static String[] refWeighted(String[][] items) {
        // items: name,start,end,weight ; returns {total, names...}
        String[][] ordered = items.clone();
        Arrays.sort(ordered, (a, b) -> {
            int cmp = Long.compare(Long.parseLong(a[2]), Long.parseLong(b[2]));
            if (cmp != 0) {
                return cmp;
            }
            cmp = Long.compare(Long.parseLong(a[1]), Long.parseLong(b[1]));
            if (cmp != 0) {
                return cmp;
            }
            return KeyOrder.compare(a[0], b[0]);
        });
        int count = ordered.length;
        int[] pred = new int[count];
        for (int i = 0; i < count; i++) {
            long start = Long.parseLong(ordered[i][1]);
            int best = -1;
            for (int j = 0; j < i; j++) {
                if (Long.parseLong(ordered[j][2]) <= start) {
                    best = j;
                }
            }
            pred[i] = best;
        }
        long[] dp = new long[count + 1];
        for (int i = 1; i <= count; i++) {
            long base = dp[pred[i - 1] + 1];
            long take = base + Long.parseLong(ordered[i - 1][3]);
            long skip = dp[i - 1];
            dp[i] = take > skip ? take : skip;
        }
        List<String> names = new ArrayList<>();
        int position = count;
        while (position > 0) {
            long base = dp[pred[position - 1] + 1];
            long take = base + Long.parseLong(ordered[position - 1][3]);
            if (take > dp[position - 1]) {
                names.add(0, ordered[position - 1][0]);
                position = pred[position - 1] + 1;
            } else {
                position--;
            }
        }
        List<String> out = new ArrayList<>();
        out.add(Long.toString(dp[count]));
        out.addAll(names);
        return out.toArray(new String[0]);
    }

    private static String[] refGreedy(String[][] items) {
        String[][] ordered = items.clone();
        Arrays.sort(ordered, (a, b) -> {
            int cmp = Long.compare(Long.parseLong(a[2]), Long.parseLong(b[2]));
            if (cmp != 0) {
                return cmp;
            }
            cmp = Long.compare(Long.parseLong(a[1]), Long.parseLong(b[1]));
            if (cmp != 0) {
                return cmp;
            }
            return KeyOrder.compare(a[0], b[0]);
        });
        List<String> names = new ArrayList<>();
        long lastEnd = -1;
        boolean have = false;
        for (String[] item : ordered) {
            long start = Long.parseLong(item[1]);
            if (!have || start >= lastEnd) {
                names.add(item[0]);
                lastEnd = Long.parseLong(item[2]);
                have = true;
            }
        }
        return names.toArray(new String[0]);
    }

    private static List<String> refMerge(String[][] items) {
        List<long[]> ranges = new ArrayList<>();
        for (String[] item : items) {
            ranges.add(new long[] {Long.parseLong(item[1]), Long.parseLong(item[2])});
        }
        boolean changed = true;
        while (changed) {
            changed = false;
            outer:
            for (int i = 0; i < ranges.size(); i++) {
                for (int j = i + 1; j < ranges.size(); j++) {
                    long[] a = ranges.get(i);
                    long[] b = ranges.get(j);
                    if (a[0] <= b[1] && b[0] <= a[1]) {
                        ranges.set(i, new long[] {Math.min(a[0], b[0]), Math.max(a[1], b[1])});
                        ranges.remove(j);
                        changed = true;
                        break outer;
                    }
                }
            }
        }
        ranges.sort((a, b) -> a[0] != b[0] ? Long.compare(a[0], b[0]) : Long.compare(a[1], b[1]));
        List<String> out = new ArrayList<>();
        for (long[] range : ranges) {
            out.add("[" + range[0] + ", " + range[1] + ")");
        }
        return out;
    }

    // -- checks -------------------------------------------------------------

    private static void helperChecks() {
        check("key order code points", () -> {
            assertTrue(KeyOrder.compare("\uE000", "\uD83D\uDC4B") < 0, "U+E000 < emoji");
            assertTrue(KeyOrder.compare("a", "b") < 0, "a < b");
            assertEquals(0, KeyOrder.compare("한글", "한글"));
            assertTrue(KeyOrder.compare("ab", "abc") < 0, "prefix shorter");
            assertTrue(KeyOrder.compare("가", "힣") < 0, "Hangul order");
        });
    }

    private static void catalogChecks() {
        check("add and dump code point order", () -> {
            IntervalScheduler scheduler = new IntervalScheduler();
            scheduler.add("b", 1, 2, 1);
            scheduler.add("a", 3, 4, 2);
            scheduler.add("\uD83D\uDC4B", 5, 6, 1);
            scheduler.add("\uE000", 7, 8, 1);
            scheduler.add("한글", 9, 10, 0);
            assertEquals(List.of(
                    "a: [3, 4) w=2",
                    "b: [1, 2) w=1",
                    "한글: [9, 10) w=0",
                    "\uE000: [7, 8) w=1",
                    "\uD83D\uDC4B: [5, 6) w=1"), scheduler.dumpLines());
        });
        check("dump empty", () -> assertEquals(List.of(), new IntervalScheduler().dumpLines()));
        check("add duplicate", () -> {
            IntervalScheduler scheduler = scheduler("a,1,2,1");
            assertThrows("interval 'a' already exists.", () -> scheduler.add("a", 5, 6, 1));
            assertEquals(1L, scheduler.adds());
            assertEquals(1, scheduler.intervalCount());
        });
        check("remove missing", () -> {
            IntervalScheduler scheduler = new IntervalScheduler();
            assertThrows("interval 'ghost' does not exist.", () -> scheduler.remove("ghost"));
            assertEquals(0L, scheduler.removes());
        });
        check("remove existing", () -> {
            IntervalScheduler scheduler = scheduler("a,1,2,1", "b,3,4,1");
            scheduler.remove("a");
            assertEquals(1, scheduler.intervalCount());
            assertEquals(1L, scheduler.removes());
            assertEquals(List.of("b: [3, 4) w=1"), scheduler.dumpLines());
        });
        check("nul name", () -> {
            IntervalScheduler scheduler = new IntervalScheduler();
            scheduler.add("a\u0000b", 1, 2, 1);
            assertEquals("a\u0000b: [1, 2) w=1", scheduler.dumpLines().get(0));
        });
        check("clear keeps counters", () -> {
            IntervalScheduler scheduler = scheduler("a,1,3,2");
            scheduler.schedule();
            scheduler.clear();
            assertEquals(0, scheduler.intervalCount());
            assertEquals(1L, scheduler.adds());
            assertEquals(1L, scheduler.schedules());
            assertEquals(null, scheduler.lastScheduleCount());
            assertEquals(null, scheduler.lastWeightedValue());
        });
        check("add and remove reset last fields", () -> {
            IntervalScheduler scheduler = scheduler("a,1,3,2", "b,3,5,3");
            scheduler.schedule();
            scheduler.weighted();
            assertEquals(Long.valueOf(2), scheduler.lastScheduleCount());
            assertEquals(Long.valueOf(5), scheduler.lastWeightedValue());
            scheduler.add("c", 5, 6, 1);
            assertEquals(null, scheduler.lastScheduleCount());
            assertEquals(null, scheduler.lastWeightedValue());
            scheduler.schedule();
            scheduler.weighted();
            scheduler.remove("c");
            assertEquals(null, scheduler.lastScheduleCount());
            assertEquals(null, scheduler.lastWeightedValue());
        });
    }

    private static void mergeSortChecks() {
        check("sort empty", () -> {
            IntervalScheduler.SortResult result =
                    IntervalScheduler.mergeSort(new IntervalScheduler.Interval[0],
                            IntervalScheduler::compareFinish);
            assertEquals(0, result.items().length);
            assertEquals(0L, result.comparisons());
        });
        check("sort single", () -> {
            IntervalScheduler.SortResult result =
                    IntervalScheduler.mergeSort(new IntervalScheduler.Interval[] {iv("a", 1, 2, 1)},
                            IntervalScheduler::compareFinish);
            assertEquals(1, result.items().length);
            assertEquals(0L, result.comparisons());
        });
        check("sorted four comparisons", () -> {
            IntervalScheduler.Interval[] items = {iv("a", 1, 2, 1), iv("b", 2, 3, 1),
                    iv("c", 3, 4, 1), iv("d", 4, 5, 1)};
            IntervalScheduler.SortResult result =
                    IntervalScheduler.mergeSort(items, IntervalScheduler::compareFinish);
            assertEquals(4L, result.comparisons());
            assertEquals("a", result.items()[0].name);
            assertEquals("d", result.items()[3].name);
        });
        check("reverse four comparisons", () -> {
            IntervalScheduler.Interval[] items = {iv("d", 4, 5, 1), iv("c", 3, 4, 1),
                    iv("b", 2, 3, 1), iv("a", 1, 2, 1)};
            IntervalScheduler.SortResult result =
                    IntervalScheduler.mergeSort(items, IntervalScheduler::compareFinish);
            assertEquals(4L, result.comparisons());
            assertEquals("a", result.items()[0].name);
        });
        check("mixed four comparisons", () -> {
            IntervalScheduler.Interval[] items = {iv("b", 2, 3, 1), iv("d", 4, 5, 1),
                    iv("a", 1, 2, 1), iv("c", 3, 4, 1)};
            IntervalScheduler.SortResult result =
                    IntervalScheduler.mergeSort(items, IntervalScheduler::compareFinish);
            assertEquals(5L, result.comparisons());
            assertEquals("c", result.items()[2].name);
        });
        check("three reverse comparisons", () -> {
            IntervalScheduler.Interval[] items = {iv("c", 3, 4, 1), iv("b", 2, 3, 1),
                    iv("a", 1, 2, 1)};
            IntervalScheduler.SortResult result =
                    IntervalScheduler.mergeSort(items, IntervalScheduler::compareFinish);
            assertEquals(2L, result.comparisons());
        });
        check("stable when keys equal", () -> {
            String[] names = {"d", "a", "c", "b", "e", "f", "g"};
            IntervalScheduler.Interval[] items = new IntervalScheduler.Interval[names.length];
            for (int i = 0; i < names.length; i++) {
                items[i] = iv(names[i], 0, 1, 1);
            }
            IntervalScheduler.SortResult result = IntervalScheduler.mergeSort(items,
                    (left, right) -> 0);
            for (int i = 0; i < names.length; i++) {
                assertEquals(names[i], result.items()[i].name);
            }
        });
        check("start key ordering", () -> {
            IntervalScheduler.Interval[] items = {iv("b", 1, 5, 1), iv("c", 1, 3, 1),
                    iv("a", 1, 3, 1), iv("d", 0, 9, 1)};
            IntervalScheduler.SortResult result =
                    IntervalScheduler.mergeSort(items, IntervalScheduler::compareStart);
            assertEquals("d", result.items()[0].name);
            assertEquals("a", result.items()[1].name);
            assertEquals("c", result.items()[2].name);
            assertEquals("b", result.items()[3].name);
        });
        check("finish key ordering", () -> {
            IntervalScheduler.Interval[] items = {iv("z", 1, 5, 1), iv("y", 1, 5, 1),
                    iv("x", 0, 5, 1), iv("w", 2, 9, 1)};
            IntervalScheduler.SortResult result =
                    IntervalScheduler.mergeSort(items, IntervalScheduler::compareFinish);
            assertEquals("x", result.items()[0].name);
            assertEquals("y", result.items()[1].name);
            assertEquals("z", result.items()[2].name);
            assertEquals("w", result.items()[3].name);
        });
    }

    private static void scheduleChecks() {
        check("schedule empty", () -> {
            IntervalScheduler scheduler = new IntervalScheduler();
            assertEquals("[] (count=0)", scheduler.schedule());
            assertEquals(Long.valueOf(0), scheduler.lastScheduleCount());
            assertEquals(1L, scheduler.schedules());
            assertEquals(1L, scheduler.sorts());
            assertEquals(0L, scheduler.comparisons());
        });
        check("schedule single", () -> {
            assertEquals("[a] (count=1)", scheduler("a,2,5,1").schedule());
        });
        check("schedule clrs sample", () -> {
            IntervalScheduler scheduler = scheduler(
                    "a,1,4", "b,3,5", "c,0,6", "d,5,7", "e,3,9", "f,5,9", "g,6,10",
                    "h,8,11", "i,8,12", "j,2,14", "k,12,16");
            assertEquals("[a, d, h, k] (count=4)", scheduler.schedule());
            assertEquals(Long.valueOf(4), scheduler.lastScheduleCount());
        });
        check("touching compatible", () -> {
            assertEquals("[a, b] (count=2)", scheduler("a,1,3", "b,3,5").schedule());
        });
        check("nested short inside long", () -> {
            assertEquals("[short, next] (count=2)",
                    scheduler("long,0,10", "short,2,3", "next,3,4").schedule());
        });
        check("same end tie break by start", () -> {
            assertEquals("[y] (count=1)", scheduler("x,2,5", "y,1,5").schedule());
        });
        check("same end start tie break by name", () -> {
            assertEquals("[a] (count=1)", scheduler("b,1,5", "a,1,5").schedule());
        });
        check("identical selects smallest name", () -> {
            assertEquals("[a] (count=1)", scheduler("c,1,2", "a,1,2", "b,1,2").schedule());
        });
        check("zero endpoints valid", () -> {
            assertEquals("[a, b] (count=2)",
                    scheduler("a,0,1", "b,1,9223372036854775807").schedule());
        });
        check("weights ignored by schedule", () -> {
            assertEquals("[z1, z2] (count=2)",
                    scheduler("heavy,0,100,9223372036854775807", "z1,1,2,1", "z2,2,3,1")
                            .schedule());
        });
    }

    private static void weightedChecks() {
        check("weighted empty", () -> {
            IntervalScheduler scheduler = new IntervalScheduler();
            assertEquals("[] = 0 (count=0)", scheduler.weighted());
            assertEquals(Long.valueOf(0), scheduler.lastWeightedValue());
            assertEquals(1L, scheduler.weighteds());
            assertEquals(1L, scheduler.sorts());
            assertEquals(0L, scheduler.comparisons());
        });
        check("weighted single", () -> {
            IntervalScheduler scheduler = scheduler("a,0,5,7");
            assertEquals("[a] = 7 (count=1)", scheduler.weighted());
            assertEquals(Long.valueOf(7), scheduler.lastWeightedValue());
        });
        check("weighted classic", () -> {
            assertEquals("[b, d] = 9 (count=2)",
                    scheduler("a,1,3,3", "b,2,5,4", "c,3,6,2", "d,5,8,5").weighted());
        });
        check("prefer skip on tie", () -> {
            assertEquals("[a] = 1 (count=1)", scheduler("a,1,3,1", "b,2,4,1").weighted());
        });
        check("all zero weights selects nothing", () -> {
            IntervalScheduler scheduler = scheduler("a,1,3,0", "b,3,5,0");
            assertEquals("[] = 0 (count=0)", scheduler.weighted());
            assertEquals(Long.valueOf(0), scheduler.lastWeightedValue());
        });
        check("zero weight interval skipped", () -> {
            assertEquals("[b] = 2 (count=1)", scheduler("a,1,3,0", "b,3,5,2").weighted());
        });
        check("touching compatible weighted", () -> {
            assertEquals("[a, b] = 5 (count=2)", scheduler("a,1,3,2", "b,3,5,3").weighted());
        });
        check("nested inner wins", () -> {
            assertEquals("[inner1, inner2] = 6 (count=2)",
                    scheduler("outer,0,10,5", "inner1,1,4,3", "inner2,4,9,3").weighted());
        });
        check("nested outer wins", () -> {
            assertEquals("[outer] = 7 (count=1)",
                    scheduler("outer,0,10,7", "inner1,1,4,3", "inner2,4,9,3").weighted());
        });
        check("max weight single", () -> {
            assertEquals("[a] = 9223372036854775807 (count=1)",
                    scheduler("a,0,1,9223372036854775807").weighted());
        });
        check("exact boundary no overflow", () -> {
            assertEquals("[a, b] = 9223372036854775807 (count=2)",
                    scheduler("a,0,1,9223372036854775806", "b,1,2,1").weighted());
        });
        check("overflow", () -> {
            IntervalScheduler scheduler = scheduler("a,0,1,9223372036854775807", "b,1,2,1");
            assertThrows("weight overflow on interval 'b'.", scheduler::weighted);
            assertEquals(0L, scheduler.weighteds());
            assertEquals(0L, scheduler.sorts());
            assertEquals(0L, scheduler.comparisons());
            assertEquals(null, scheduler.lastWeightedValue());
        });
        check("overflow names later interval", () -> {
            IntervalScheduler scheduler = scheduler("a,0,2,4", "b,2,4,4",
                    "c,4,6,9223372036854775807");
            assertThrows("weight overflow on interval 'c'.", scheduler::weighted);
        });
        check("overflow keeps previous last value", () -> {
            IntervalScheduler scheduler = scheduler("a,0,1,5");
            scheduler.weighted();
            assertEquals(Long.valueOf(5), scheduler.lastWeightedValue());
            scheduler.add("b", 1, 2, 9223372036854775807L);
            assertThrows("weight overflow on interval 'b'.", scheduler::weighted);
            assertEquals(1L, scheduler.weighteds());
            assertEquals(null, scheduler.lastWeightedValue());
        });
        check("binary search predecessor chain", () -> {
            IntervalScheduler scheduler = new IntervalScheduler();
            StringBuilder expected = new StringBuilder("[");
            for (int i = 0; i < 9; i++) {
                scheduler.add("i" + i, i * 2L, i * 2L + 2, i + 1);
                if (i > 0) {
                    expected.append(", ");
                }
                expected.append("i").append(i);
            }
            expected.append("] = 45 (count=9)");
            assertEquals(expected.toString(), scheduler.weighted());
        });
        check("prefer skip chain", () -> {
            assertEquals("[b, c] = 20 (count=2)",
                    scheduler("a,0,5,10", "b,0,2,10", "c,2,5,10").weighted());
        });
    }

    private static void mergeChecks() {
        check("merge empty", () -> {
            IntervalScheduler scheduler = new IntervalScheduler();
            assertEquals(List.of(), scheduler.merge());
            assertEquals(1L, scheduler.merges());
            assertEquals(1L, scheduler.sorts());
            assertEquals(0L, scheduler.comparisons());
        });
        check("merge single", () -> {
            assertEquals(List.of("[4, 9)"), scheduler("a,4,9,1").merge());
        });
        check("touching merges", () -> {
            assertEquals(List.of("[1, 5)"), scheduler("a,1,3,1", "b,3,5,1").merge());
        });
        check("overlapping merges", () -> {
            assertEquals(List.of("[1, 8)"), scheduler("a,1,5,1", "b,3,8,1").merge());
        });
        check("nested vanishes", () -> {
            assertEquals(List.of("[1, 10)"),
                    scheduler("a,1,10,1", "b,2,3,1", "c,4,5,1").merge());
        });
        check("disjoint kept separate", () -> {
            assertEquals(List.of("[1, 4)", "[5, 7)"),
                    scheduler("a,5,7,1", "b,1,3,1", "c,3,4,1").merge());
        });
        check("gap of one does not merge", () -> {
            assertEquals(List.of("[1, 3)", "[4, 6)"), scheduler("a,1,3,1", "b,4,6,1").merge());
        });
        check("identical intervals merge once", () -> {
            assertEquals(List.of("[2, 5)"),
                    scheduler("a,2,5,1", "b,2,5,1", "c,2,5,1").merge());
        });
        check("merge does not reset last fields", () -> {
            IntervalScheduler scheduler = scheduler("a,1,3,2", "b,3,5,4");
            scheduler.schedule();
            scheduler.weighted();
            scheduler.merge();
            assertEquals(Long.valueOf(2), scheduler.lastScheduleCount());
            assertEquals(Long.valueOf(6), scheduler.lastWeightedValue());
        });
        check("queries are read only", () -> {
            IntervalScheduler scheduler = scheduler("a,1,3,2", "b,3,5,4");
            List<String> before = scheduler.dumpLines();
            scheduler.merge();
            scheduler.schedule();
            scheduler.weighted();
            assertEquals(before, scheduler.dumpLines());
        });
    }

    private static void counterChecks() {
        check("sorts and comparisons accumulate", () -> {
            IntervalScheduler scheduler = scheduler("a,1,4,1", "b,2,3,1", "c,3,5,1", "d,0,9,1");
            scheduler.schedule();
            long first = scheduler.comparisons();
            scheduler.weighted();
            long second = scheduler.comparisons() - first;
            scheduler.merge();
            long third = scheduler.comparisons() - first - second;
            assertEquals(3L, scheduler.sorts());
            assertEquals(first, second);
            assertTrue(third > 0, "start-key comparisons");
            assertEquals(1L, scheduler.schedules());
            assertEquals(1L, scheduler.weighteds());
            assertEquals(1L, scheduler.merges());
        });
        check("sort of one interval counts sort not comparisons", () -> {
            IntervalScheduler scheduler = scheduler("a,1,2,1");
            scheduler.schedule();
            scheduler.weighted();
            scheduler.merge();
            assertEquals(3L, scheduler.sorts());
            assertEquals(0L, scheduler.comparisons());
        });
        check("independent last fields", () -> {
            IntervalScheduler scheduler = scheduler("a,1,3,2", "b,3,5,4", "c,2,6,1");
            scheduler.schedule();
            scheduler.weighted();
            assertEquals(Long.valueOf(2), scheduler.lastScheduleCount());
            assertEquals(Long.valueOf(6), scheduler.lastWeightedValue());
            scheduler.schedule();
            assertEquals(Long.valueOf(6), scheduler.lastWeightedValue());
            scheduler.weighted();
            assertEquals(Long.valueOf(2), scheduler.lastScheduleCount());
        });
    }

    private static void referenceChecks() {
        check("slots random schedule parity and optimality", () -> {
            Random rng = new Random(20270102);
            for (int round = 0; round < 60; round++) {
                int count = rng.nextInt(9);
                String[][] items = new String[count][4];
                IntervalScheduler scheduler = new IntervalScheduler();
                for (int i = 0; i < count; i++) {
                    long start = rng.nextInt(15);
                    long end = start + 1 + rng.nextInt(Math.max(1, 16 - (int) start));
                    if (end > 16) {
                        end = 16;
                    }
                    if (end <= start) {
                        end = start + 1;
                    }
                    items[i] = new String[] {"i" + i, Long.toString(start), Long.toString(end),
                            Integer.toString(rng.nextInt(4))};
                    scheduler.add(items[i][0], start, end, Long.parseLong(items[i][3]));
                }
                String[] chosen = refGreedy(items);
                String expected = "[" + String.join(", ", chosen) + "] (count=" + chosen.length + ")";
                assertEquals(expected, scheduler.schedule());
                assertEquals(bruteMaxCount(items), chosen.length);
            }
        });
        check("random weighted parity and optimality", () -> {
            Random rng = new Random(210102);
            for (int round = 0; round < 60; round++) {
                int count = rng.nextInt(9);
                String[][] items = new String[count][4];
                IntervalScheduler scheduler = new IntervalScheduler();
                for (int i = 0; i < count; i++) {
                    long start = rng.nextInt(15);
                    long end = start + 1 + rng.nextInt(Math.max(1, 16 - (int) start));
                    if (end > 16) {
                        end = 16;
                    }
                    if (end <= start) {
                        end = start + 1;
                    }
                    items[i] = new String[] {"i" + i, Long.toString(start), Long.toString(end),
                            Integer.toString(rng.nextInt(6))};
                    scheduler.add(items[i][0], start, end, Long.parseLong(items[i][3]));
                }
                String[] ref = refWeighted(items);
                List<String> names = new ArrayList<>(Arrays.asList(ref).subList(1, ref.length));
                String expected = "[" + String.join(", ", names) + "] = " + ref[0]
                        + " (count=" + names.size() + ")";
                assertEquals(expected, scheduler.weighted());
                assertEquals(bruteMaxWeight(items), Long.parseLong(ref[0]));
            }
        });
        check("random merge parity", () -> {
            Random rng = new Random(987654321);
            for (int round = 0; round < 60; round++) {
                int count = rng.nextInt(10);
                String[][] items = new String[count][4];
                IntervalScheduler scheduler = new IntervalScheduler();
                for (int i = 0; i < count; i++) {
                    long start = rng.nextInt(21);
                    long end = start + 1 + rng.nextInt(4);
                    items[i] = new String[] {"i" + i, Long.toString(start), Long.toString(end),
                            "1"};
                    scheduler.add(items[i][0], start, end, 1);
                }
                assertEquals(refMerge(items), scheduler.merge());
            }
        });
    }

    private static void sourceChecks() {
        check("decode plain", () -> assertEquals("dump\n", SourceReader.decode(
                "dump\n".getBytes(StandardCharsets.UTF_8), "x")));
        check("decode korean emoji", () -> assertEquals("한글\uD83D\uDC4D\n", SourceReader.decode(
                "한글\uD83D\uDC4D\n".getBytes(StandardCharsets.UTF_8), "x")));
        check("one leading bom dropped", () -> assertEquals("dump\n", SourceReader.decode(
                new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'd', 'u', 'm', 'p', '\n'},
                "x")));
        check("only one bom dropped", () -> assertEquals("\uFEFFdump", SourceReader.decode(
                new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, (byte) 0xEF, (byte) 0xBB,
                        (byte) 0xBF, 'd', 'u', 'm', 'p'}, "x")));
        check("invalid utf8 offset", () -> {
            try {
                SourceReader.decode(new byte[] {'d', 'u', 'm', 'p', '\n', (byte) 0xFF}, "s.iv");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'s.iv' is not valid UTF-8 (byte offset 5).", e.getMessage());
            }
        });
        check("truncated sequence offset bytes", () -> {
            byte[] data = new byte[] {(byte) 0xEA, (byte) 0xB0, (byte) 0x80, (byte) 0xEA,
                    (byte) 0xB0};
            try {
                SourceReader.decode(data, "f");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'f' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });
        check("split lf crlf bare cr", () -> assertEquals(List.of("a", "b", "c", "d"),
                SourceReader.splitLines("a\nb\r\nc\rd")));
        check("split empty", () -> assertEquals(List.of(), SourceReader.splitLines("")));
        check("split trailing no extra", () -> assertEquals(List.of("a"),
                SourceReader.splitLines("a\r\n")));
        check("split blank lines kept", () -> assertEquals(List.of("", "", "a", ""),
                SourceReader.splitLines("\n\na\n\n")));
        check("split mixed", () -> assertEquals(List.of("x", "y", "z", "w"),
                SourceReader.splitLines("x\r\ny\rz\nw")));
    }

    private static void parserChecks() {
        check("blank and comment", () -> {
            assertEquals(null, parseLine(""));
            assertEquals(null, parseLine("   \t  "));
            assertEquals(null, parseLine("# comment"));
            assertEquals(null, parseLine("  \t# indented"));
            assertEquals(null, parseLine("#"));
        });
        check("hash inside token is name", () -> {
            assertEquals("a#b", parseLine("add a#b 1 2").name());
        });
        check("unknown command", () -> {
            try {
                parseLine("frobnicate");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(1, e.line());
                assertEquals(1, e.column());
                assertEquals("unknown command 'frobnicate'.", e.getMessage());
            }
        });
        check("unknown command column", () -> {
            try {
                ScriptParser.parseLine("  solve #tag", 3);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(3, e.line());
                assertEquals(3, e.column());
                assertEquals("unknown command 'solve'.", e.getMessage());
            }
        });
        check("add default weight", () -> {
            Op op = ScriptParser.parseLine("add a 1 4", 3);
            assertEquals("add", op.kind());
            assertEquals(3, op.line());
            assertEquals(1, op.column());
            assertEquals("a", op.name());
            assertEquals(1L, op.start());
            assertEquals(4L, op.end());
            assertEquals(1L, op.weight());
        });
        check("add with tabs and weight", () -> {
            Op op = parseLine("  \tadd  alpha\t2   9\t0 ");
            assertEquals(2L, op.start());
            assertEquals(9L, op.end());
            assertEquals(0L, op.weight());
            assertEquals("alpha", op.name());
            assertEquals(4, op.column());
        });
        check("add leading zeros", () -> {
            Op op = parseLine("add a 007 0010 0003");
            assertEquals(7L, op.start());
            assertEquals(10L, op.end());
            assertEquals(3L, op.weight());
        });
        check("add max values", () -> {
            Op op = parseLine("add a 0 9223372036854775807 9223372036854775807");
            assertEquals(0L, op.start());
            assertEquals(9223372036854775807L, op.end());
            assertEquals(9223372036854775807L, op.weight());
        });
        check("add missing arguments", () -> {
            for (String text : new String[] {"add", "add a", "add a 1"}) {
                try {
                    parseLine(text);
                    throw new AssertionError("expected ScriptException");
                } catch (ScriptException e) {
                    assertEquals("add requires 3 arguments.", e.getMessage());
                    assertEquals(4, e.column());
                }
            }
        });
        check("add too many arguments", () -> {
            try {
                parseLine("add a 1 2 3 4");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("unexpected argument '4'.", e.getMessage());
                assertEquals(13, e.column());
            }
        });
        check("remove arguments", () -> {
            try {
                parseLine("remove");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("remove requires an argument.", e.getMessage());
                assertEquals(7, e.column());
            }
            try {
                parseLine("remove a b");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("unexpected argument 'b'.", e.getMessage());
                assertEquals(10, e.column());
            }
        });
        check("zero argument commands", () -> {
            for (String command : new String[] {"schedule", "weighted", "merge", "dump", "clear"}) {
                assertEquals(command, parseLine(command).kind());
                try {
                    parseLine(command + " x");
                    throw new AssertionError("expected ScriptException");
                } catch (ScriptException e) {
                    assertEquals("unexpected argument 'x'.", e.getMessage());
                    assertEquals(command.length() + 2, e.column());
                }
            }
        });
        check("invalid numbers", () -> {
            String[][] cases = {
                {"add a -1 4", "invalid start '-1': expected a non-negative integer.", "7"},
                {"add a +1 4", "invalid start '+1': expected a non-negative integer.", "7"},
                {"add a 1 4.0", "invalid end '4.0': expected a non-negative integer.", "9"},
                {"add a 1 4 abc", "invalid weight 'abc': expected a non-negative integer.", "11"},
                {"add a 9223372036854775808 9223372036854775809",
                    "invalid start '9223372036854775808': exceeds 9223372036854775807.", "7"},
                {"add a 1 99999999999999999999999",
                    "invalid end '99999999999999999999999': exceeds 9223372036854775807.", "9"},
                {"add a 1 4 9223372036854775808",
                    "invalid weight '9223372036854775808': exceeds 9223372036854775807.", "11"},
                {"add a 5 5", "invalid interval: start 5 must be less than end 5.", "9"},
                {"add a 05 003", "invalid interval: start 5 must be less than end 3.", "10"},
            };
            for (String[] c : cases) {
                try {
                    parseLine(c[0]);
                    throw new AssertionError("expected ScriptException for " + c[0]);
                } catch (ScriptException e) {
                    assertEquals(c[1], e.getMessage());
                    assertEquals(Integer.parseInt(c[2]), e.column());
                }
            }
        });
        check("relation checked after weight parse", () -> {
            try {
                parseLine("add a 5 3 bad");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("invalid weight 'bad': expected a non-negative integer.",
                        e.getMessage());
            }
        });
        check("columns count code points", () -> {
            try {
                parseLine("add 한글이름 1 2 3 4");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("unexpected argument '4'.", e.getMessage());
                assertEquals(16, e.column());
            }
        });
        check("columns with emoji", () -> {
            try {
                parseLine("add \uD83D\uDC4D 1 x");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("invalid end 'x': expected a non-negative integer.", e.getMessage());
                assertEquals(9, e.column());
            }
        });
        check("tab column code point", () -> {
            try {
                parseLine("\tadd\ta\tx\t4");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(8, e.column());
            }
        });
        check("name may contain nul", () -> {
            assertEquals("a\u0000#b", parseLine("add a\u0000#b 1 2").name());
        });
        check("remove parses name", () -> {
            Op op = parseLine("remove job-1");
            assertEquals("remove", op.kind());
            assertEquals("job-1", op.name());
        });
        check("parse script first error stops", () -> {
            try {
                ScriptParser.parse(List.of("add a 1 2", "schedule extra", "bogus"));
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals("unexpected argument 'extra'.", e.getMessage());
            }
        });
        check("parse script all commands", () -> {
            List<Op> ops = ScriptParser.parse(List.of("# comment", "add a 1 3", "",
                    "add b 3 5 2", "schedule", "weighted", "merge", "remove a", "dump",
                    "clear"));
            List<String> kinds = new ArrayList<>();
            for (Op op : ops) {
                kinds.add(op.kind());
            }
            assertEquals(List.of("add", "add", "schedule", "weighted", "merge", "remove", "dump",
                    "clear"), kinds);
            assertEquals(2L, ops.get(1).weight());
        });
        check("parse empty script", () -> assertEquals(List.of(),
                ScriptParser.parse(List.of())));
    }

    private static void engineChecks() {
        check("empty script", () -> {
            RunResult result = run("");
            assertEquals("", result.output());
            assertEquals(0L, result.operations());
            assertEquals(0, result.intervalCount());
            assertEquals(0, result.peakIntervals());
            assertEquals(null, result.lastScheduleCount());
            assertEquals(null, result.lastWeightedValue());
        });
        check("comments and blank lines do not count", () -> {
            assertEquals(1L, run("# hello\n\n   \nclear\n").operations());
        });
        check("sample script", () -> {
            RunResult result = run("add a 1 4\nadd b 3 5\nadd c 0 6\nadd d 5 7 3\n"
                    + "schedule\nweighted\nmerge\ndump\n");
            assertEquals("[a, d] (count=2)\n[a, d] = 4 (count=2)\n[0, 7)\n"
                    + "a: [1, 4) w=1\nb: [3, 5) w=1\nc: [0, 6) w=1\nd: [5, 7) w=3\n",
                    result.output());
            assertEquals(8L, result.operations());
            assertEquals(4L, result.adds());
            assertEquals(1L, result.schedules());
            assertEquals(1L, result.weighteds());
            assertEquals(1L, result.merges());
            assertEquals(3L, result.sorts());
            assertEquals(Long.valueOf(2), result.lastScheduleCount());
            assertEquals(Long.valueOf(4), result.lastWeightedValue());
        });
        check("runtime error position", () -> {
            try {
                run("add a 1 3\nadd b 3 5\n  remove a\n  remove a\n");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(4, e.line());
                assertEquals(3, e.column());
                assertEquals("interval 'a' does not exist.", e.getMessage());
            }
        });
        check("duplicate error", () -> {
            try {
                run("add a 1 3\nadd a 3 5\n");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(1, e.column());
                assertEquals("interval 'a' already exists.", e.getMessage());
            }
        });
        check("weight overflow position", () -> {
            try {
                run("add a 0 1 9223372036854775807\n\nadd b 1 2 1\nweighted\n");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(4, e.line());
                assertEquals(1, e.column());
                assertEquals("weight overflow on interval 'b'.", e.getMessage());
            }
        });
        check("syntax error wins over earlier runtime error", () -> {
            try {
                ScriptParser.parse(List.of("add a 1 3", "add a 4 5", "schedule", "add broken"));
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(4, e.line());
                assertEquals("add requires 3 arguments.", e.getMessage());
            }
        });
        check("peak intervals", () -> {
            RunResult result = run("add a 1 2\nadd b 2 3\nadd c 3 4\nremove a\n"
                    + "add d 4 5\nclear\nadd e 5 6\n");
            assertEquals(3, result.peakIntervals());
            assertEquals(1, result.intervalCount());
            assertEquals(5L, result.adds());
            assertEquals(1L, result.removes());
            assertEquals(7L, result.operations());
        });
        check("clear resets last keeps counters", () -> {
            RunResult result = run("add a 1 3\nschedule\nweighted\nclear\n");
            assertEquals(1L, result.schedules());
            assertEquals(1L, result.weighteds());
            assertEquals(2L, result.sorts());
            assertEquals(0, result.intervalCount());
            assertEquals(1, result.peakIntervals());
            assertEquals(null, result.lastScheduleCount());
            assertEquals(null, result.lastWeightedValue());
        });
        check("empty commands output", () -> {
            RunResult result = run("clear\ndump\nschedule\nweighted\nmerge\n");
            assertEquals(5L, result.operations());
            assertEquals("[] (count=0)\n[] = 0 (count=0)\n", result.output());
            assertEquals(Long.valueOf(0), result.lastScheduleCount());
            assertEquals(Long.valueOf(0), result.lastWeightedValue());
        });
        check("add after weighted resets last", () -> {
            RunResult result = run("add a 1 3 5\nweighted\nadd b 3 5 2\n");
            assertEquals(1L, result.weighteds());
            assertEquals(null, result.lastWeightedValue());
            assertEquals(null, result.lastScheduleCount());
        });
    }

    private static void reportChecks() {
        check("fresh stats", () -> {
            String expected = "operations            0\n"
                    + "adds                  0\n"
                    + "removes               0\n"
                    + "sorts                 0\n"
                    + "comparisons           0\n"
                    + "schedules             0\n"
                    + "weighteds             0\n"
                    + "merges                0\n"
                    + "intervalCount         0\n"
                    + "peakIntervals         0\n"
                    + "lastScheduleCount     -\n"
                    + "lastWeightedValue     -\n";
            assertEquals(expected, Report.renderStats(run("")));
        });
        check("fresh json", () -> {
            String expected = "{\n"
                    + "  \"operations\": 0,\n"
                    + "  \"adds\": 0,\n"
                    + "  \"removes\": 0,\n"
                    + "  \"sorts\": 0,\n"
                    + "  \"comparisons\": 0,\n"
                    + "  \"schedules\": 0,\n"
                    + "  \"weighteds\": 0,\n"
                    + "  \"merges\": 0,\n"
                    + "  \"intervalCount\": 0,\n"
                    + "  \"peakIntervals\": 0,\n"
                    + "  \"lastScheduleCount\": null,\n"
                    + "  \"lastWeightedValue\": null\n"
                    + "}\n";
            assertEquals(expected, Report.renderJson(run("")));
        });
        check("stats after commands", () -> {
            String text = Report.renderStats(
                    run("add a 1 4 2\nadd b 3 5 3\nschedule\nweighted\nmerge\n"));
            assertContains(text, "operations            5\n");
            assertContains(text, "adds                  2\n");
            assertContains(text, "sorts                 3\n");
            assertContains(text, "schedules             1\n");
            assertContains(text, "weighteds             1\n");
            assertContains(text, "merges                1\n");
            assertContains(text, "intervalCount         2\n");
            assertContains(text, "peakIntervals         2\n");
            assertContains(text, "lastScheduleCount     1\n");
            assertContains(text, "lastWeightedValue     3\n");
        });
        check("key width 20", () -> {
            assertEquals(20, Report.KEY_WIDTH);
            for (String line : Report.renderStats(run("")).split("\n")) {
                assertEquals("  ", line.substring(20, 22));
                assertFalse(line.substring(22).isBlank(), "value present");
            }
        });
        check("json values after commands", () -> {
            String json = Report.renderJson(
                    run("add a 1 4 2\nadd b 3 5 3\nschedule\nweighted\nmerge\n"));
            assertContains(json, "  \"operations\": 5,\n");
            assertContains(json, "  \"schedules\": 1,\n");
            assertContains(json, "  \"weighteds\": 1,\n");
            assertContains(json, "  \"merges\": 1,\n");
            assertContains(json, "  \"lastScheduleCount\": 1,\n");
            assertContains(json, "  \"lastWeightedValue\": 3\n}\n");
        });
        check("json null after add", () -> {
            String json = Report.renderJson(run("add a 1 4\nschedule\nadd b 4 6\n"));
            assertContains(json, "  \"lastScheduleCount\": null,\n");
            assertContains(json, "  \"lastWeightedValue\": null\n}\n");
            assertContains(json, "  \"schedules\": 1,\n");
        });
        check("reports end with newline", () -> {
            RunResult result = run("add a 1 4\nweighted\n");
            assertTrue(Report.renderStats(result).endsWith("\n"), "stats newline");
            assertTrue(Report.renderJson(result).endsWith("}\n"), "json newline");
        });
    }

    private static void cliUsageChecks() {
        check("parse defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "json off");
            assertFalse(options.asStats(), "stats off");
            assertFalse(options.wantHelp(), "help off");
        });
        check("parse flags", () -> {
            assertTrue(Cli.parseArgs(new String[] {"--json"}).asJson(), "json");
            assertTrue(Cli.parseArgs(new String[] {"--stats"}).asStats(), "stats");
        });
        check("parse options after file and double dash", () -> {
            Cli.Options options = Cli.parseArgs(new String[] {"script.iv", "--stats"});
            assertEquals("script.iv", options.file());
            assertTrue(options.asStats(), "stats");
            options = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", options.file());
            assertFalse(options.asStats(), "stats off");
        });
        check("parse dash", () -> assertEquals("-", Cli.parseArgs(new String[] {"-"}).file()));
        check("help skips file count", () -> assertTrue(
                Cli.parseArgs(new String[] {"a", "b", "--help"}).wantHelp(), "want help"));
        check("unknown option with help", () -> {
            try {
                Cli.parseArgs(new String[] {"--help", "--bogus"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("unknown option '--bogus'.", e.getMessage());
            }
        });
        check("unknown short option", () -> {
            try {
                Cli.parseArgs(new String[] {"-v"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("unknown option '-v'.", e.getMessage());
            }
        });
        check("too many files", () -> {
            try {
                Cli.parseArgs(new String[] {"a.iv", "b.iv"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("expected at most one input file, got 2.", e.getMessage());
            }
        });
        check("json stats conflict", () -> {
            try {
                Cli.parseArgs(new String[] {"--json", "--stats"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("options '--json' and '--stats' cannot be used together.",
                        e.getMessage());
            }
        });
    }

    private static void cliRunChecks() {
        check("help", () -> {
            CliResult result = cli("--help");
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
        });
        check("short help", () -> {
            CliResult result = cli("-h");
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
        });
        check("usage error", () -> {
            CliResult result = cli("--nope");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--nope'.\n"
                    + "Try 'intervalops --help' for more information.\n", result.err());
        });
        check("json stats conflict exit", () -> {
            CliResult result = cli("--json", "--stats");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertContains(result.err(), "cannot be used together");
        });
        check("stdin script", () -> {
            byte[] script = "add a 1 4\nadd b 3 5\nschedule\nweighted\ndump\n"
                    .getBytes(StandardCharsets.UTF_8);
            CliResult result = cli(new String[0], script);
            assertEquals(0, result.status());
            assertEquals("[a] (count=1)\n[a] = 1 (count=1)\na: [1, 4) w=1\nb: [3, 5) w=1\n",
                    result.out());
            assertEquals("", result.err());
        });
        check("stdin dash", () -> {
            CliResult result = cli(new String[] {"-"}, "merge\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
        check("file input", () -> {
            Path path = tempDir.resolve("script.iv");
            Files.write(path, "add x 1 3\nschedule\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(0, result.status());
            assertEquals("[x] (count=1)\n", result.out());
            assertEquals("", result.err());
        });
        check("stats mode", () -> {
            CliResult result = cli(new String[] {"--stats"},
                    "add a 1 3\nschedule\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertContains(result.out(), "lastScheduleCount     1\n");
            assertContains(result.out(), "lastWeightedValue     -\n");
            assertEquals("", result.err());
        });
        check("json mode", () -> {
            CliResult result = cli(new String[] {"--json"},
                    "add a 1 3 4\nweighted\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertContains(result.out(), "\"lastWeightedValue\": 4");
            assertEquals("", result.err());
        });
        check("runtime error no partial stdout", () -> {
            CliResult result = cli(new String[0],
                    "add a 1 3\nschedule\nadd a 2 4\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 3, column 1: interval 'a' already exists.\n",
                    result.err());
        });
        check("syntax error position", () -> {
            CliResult result = cli(new String[0],
                    "add a 1 3\nschedule\nadd a 5 5\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 3, column 9: "
                    + "invalid interval: start 5 must be less than end 5.\n", result.err());
        });
        check("syntax error beats runtime error", () -> {
            CliResult result = cli(new String[0],
                    "add a 1 3\nadd a 2 4\nbogus\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 3, column 1: unknown command 'bogus'.\n",
                    result.err());
        });
        check("weight overflow exit", () -> {
            CliResult result = cli(new String[0],
                    ("add a 0 1 9223372036854775807\nadd b 1 2 1\nweighted\n")
                            .getBytes(StandardCharsets.UTF_8));
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 3, column 1: "
                    + "weight overflow on interval 'b'.\n", result.err());
        });
        check("bom and crlf file", () -> {
            Path path = tempDir.resolve("bom.iv");
            byte[] data = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF};
            ByteArrayOutputStream buffer = new ByteArrayOutputStream();
            buffer.write(data);
            buffer.write("add a 1 3\r\n\r\nschedule\r".getBytes(StandardCharsets.UTF_8));
            Files.write(path, buffer.toByteArray());
            CliResult result = cli(path.toString());
            assertEquals(0, result.status());
            assertEquals("[a] (count=1)\n", result.out());
            assertEquals("", result.err());
        });
        check("file error names file", () -> {
            Path path = tempDir.resolve("bad.iv");
            Files.write(path, "nope\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(2, result.status());
            assertEquals("Error: " + path + ": line 1, column 1: unknown command 'nope'.\n",
                    result.err());
        });
        check("unicode in error message", () -> {
            CliResult result = cli(new String[0],
                    "add 한글이름 1 2\nadd 한글이름 2 3\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(2, result.status());
            assertEquals("Error: <stdin>: line 2, column 1: "
                    + "interval '한글이름' already exists.\n", result.err());
        });
    }

    private static void cliInputChecks() {
        check("invalid utf8 exit 3", () -> {
            CliResult result = cli(new String[0],
                    new byte[] {'a', 'd', 'd', ' ', 'a', ' ', '1', ' ', '3', '\n', (byte) 0xFF});
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 10).\n",
                    result.err());
        });
        check("missing file exit 3", () -> {
            CliResult result = cli("/nonexistent/definitely-missing.iv");
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith(
                    "Error: cannot read '/nonexistent/definitely-missing.iv': "), result.err());
        });
        check("directory input exit 3", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    result.err());
        });
    }
}
