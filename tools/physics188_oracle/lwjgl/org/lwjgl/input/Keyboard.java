package org.lwjgl.input;

/** Stands in for LWJGL's: the 1.8.8 client runs its tick without a window. */
public final class Keyboard {
    public static boolean next() {
        return false;
    }

    public static boolean isCreated() {
        return false;
    }

    public static boolean isKeyDown(int key) {
        return false;
    }

    public static void enableRepeatEvents(boolean enable) {
    }

    public static String getKeyName(int key) {
        return Integer.toString(key);
    }
}
