package mcnx.test;

public final class Recorder {
    private static final StringBuilder LOG = new StringBuilder();
    private static int count;

    private Recorder() {}

    public static void add(String entry) {
        if (count++ > 0) LOG.append(';');
        LOG.append(entry);
    }

    public static String dump() {
        return "count=" + count + "|" + LOG;
    }
}
