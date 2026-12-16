package org.lwjgl.opengl;

/** Stands in for LWJGL's: a window that always has the focus. */
public final class Display {
    public static boolean isActive() {
        return true;
    }

    public static boolean isCreated() {
        return false;
    }

    public static int getWidth() {
        return 854;
    }

    public static int getHeight() {
        return 480;
    }
}
