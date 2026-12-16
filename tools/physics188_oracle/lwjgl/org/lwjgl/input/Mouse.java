package org.lwjgl.input;

/** Stands in for LWJGL's: the 1.8.8 client runs its tick without a window. */
public final class Mouse {
    public static boolean next() {
        return false;
    }

    public static boolean isCreated() {
        return false;
    }

    public static boolean isButtonDown(int button) {
        return false;
    }

    public static void setGrabbed(boolean grabbed) {
    }

    public static void setCursorPosition(int x, int y) {
    }
}
