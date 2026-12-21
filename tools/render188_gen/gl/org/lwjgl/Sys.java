package org.lwjgl;

/** A clock that stands still, for the glint. */
public final class Sys {
    public static long time;

    private Sys() { }
    public static long getTime() { return time; }
    public static long getTimerResolution() { return 1000; }
}
