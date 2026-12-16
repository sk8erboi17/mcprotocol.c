package org.lwjgl;

/** Stands in for LWJGL's: the clock. */
public final class Sys {
    public static void initialize() {
    }

    public static long getTime() {
        return System.nanoTime() / 1000000L;
    }

    public static long getTimerResolution() {
        return 1000L;
    }
}
