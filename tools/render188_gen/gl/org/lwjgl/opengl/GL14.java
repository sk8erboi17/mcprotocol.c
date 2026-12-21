package org.lwjgl.opengl;

/** The blend function of the recording GL11. */
public final class GL14 {
    private GL14() { }
    public static void glBlendFuncSeparate(int s, int d, int sa, int da) { GL11.separate(s, d); }
}
