package org.lwjgl.opengl;

/** The texture units of the recording GL11. */
public final class GL13 {
    private GL13() { }
    public static void glActiveTexture(int t) { GL11.active(t - 33984); }
    public static void glClientActiveTexture(int t) { GL11.clientActive(t - 33984); }
    public static void glMultiTexCoord2f(int t, float u, float v) { if (t == 33985) GL11.lightCoord(u, v); }
}
