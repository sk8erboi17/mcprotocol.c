package org.lwjgl.opengl;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * A fixed function GL that draws nothing: it keeps the matrices, the state and the display lists, and hands every
 * quad to a listener as GL would transform, light and colour it. It stands in for LWJGL's class, so that the
 * renderers of the game run unchanged without a window.
 */
public final class GL11 {
    /** One primitive of four corners, after the modelview and the texture matrix. */
    public static final class Quad {
        public int texture, blendSrc, blendDst, depthFunc;
        public int face;                              /* glCullFace */
        public float alpha;                           /* what glAlphaFunc drops, -1 without the test */
        public boolean blend, lightmap, overlay, depthMask, cull, textured, colorMask;
        public float lightU, lightV;
        public final float[][] pos = new float[4][], uv = new float[4][], color = new float[4][];
        public boolean lights;                        /* every corner brings its own */
        public final float[][] light = new float[4][];
        public final float[] overlayColor = new float[4];
    }

    public interface Listener { void quad(Quad q); }

    public static Listener listener;

    private static final class Prim { int mode; float[][] pos, uv, color; float[][] normal, light; }

    private static final int MODELVIEW = 5888, PROJECTION = 5889, TEXTURE = 5890;
    private static int mode = MODELVIEW, unit, clientUnit;
    private static final Map<Integer, ArrayDeque<double[]>> stacks = new HashMap<Integer, ArrayDeque<double[]>>();
    private static final Map<Integer, double[]> current = new HashMap<Integer, double[]>();
    private static final float[] color = {1, 1, 1, 1}, normal = {0, 0, 1}, texcoord = {0, 0};
    private static final boolean[] on = new boolean[65536], tex2d = {true, true, false};
    private static final int[] bound = new int[3];
    private static final float[][] light = new float[2][];
    private static final float[] overlay = new float[4];
    private static float lightU, lightV;
    private static int shade = 7425, src = 1, dst = 0, depthFunc = 515, textures = 100, nextList = 1;
    private static boolean depthMask = true, colorMask = true;
    private static final Map<Integer, List<Prim>> lists = new HashMap<Integer, List<Prim>>();
    private static List<Prim> recording;
    private static Prim immediate;
    private static final List<float[]> ipos = new ArrayList<float[]>(), iuv = new ArrayList<float[]>();
    private static final ByteBuffer[] pointer = new ByteBuffer[5];      /* vertex, uv, colour, normal, light */
    private static final int[] offset = new int[5], stride = new int[5];
    private static final boolean[] array = new boolean[5];

    private GL11() { }

    /** Everything as at the start of a frame. */
    public static void reset() {
        stacks.clear();
        current.clear();
        for (int i = 0; i < 4; i++) color[i] = 1;
    }

    private static double[] identity() { return new double[] {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }
    private static double[] matrix(int which) {
        int key = which == TEXTURE ? TEXTURE + unit * 100 : which;
        double[] m = current.get(key);
        if (m == null) current.put(key, m = identity());
        return m;
    }
    private static int key() { return mode == TEXTURE ? TEXTURE + unit * 100 : mode; }

    private static void mul(double[] b) {
        double[] a = matrix(mode), r = new double[16];
        for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) for (int i = 0; i < 4; i++) r[c * 4 + k] += a[i * 4 + k] * b[c * 4 + i];
        current.put(key(), r);
    }

    public static void glMatrixMode(int m) { mode = m; }
    public static void glLoadIdentity() { current.put(key(), identity()); }
    public static void glPushMatrix() {
        ArrayDeque<double[]> s = stacks.get(key());
        if (s == null) stacks.put(key(), s = new ArrayDeque<double[]>());
        s.push(matrix(mode).clone());
    }
    public static void glPopMatrix() { current.put(key(), stacks.get(key()).pop()); }
    public static void glTranslated(double x, double y, double z) { double[] t = identity(); t[12] = x; t[13] = y; t[14] = z; mul(t); }
    public static void glTranslatef(float x, float y, float z) { glTranslated(x, y, z); }
    public static void glScaled(double x, double y, double z) { double[] t = identity(); t[0] = x; t[5] = y; t[10] = z; mul(t); }
    public static void glScalef(float x, float y, float z) { glScaled(x, y, z); }
    public static void glRotatef(float deg, float ax, float ay, float az) {
        double n = Math.sqrt(ax * ax + ay * ay + az * az), a = Math.toRadians(deg), s = Math.sin(a), c = Math.cos(a), t = 1 - c;
        if (n == 0) return;
        double x = ax / n, y = ay / n, z = az / n;
        mul(new double[] {x * x * t + c, y * x * t + z * s, z * x * t - y * s, 0, x * y * t - z * s, y * y * t + c, z * y * t + x * s, 0,
            x * z * t + y * s, y * z * t - x * s, z * z * t + c, 0, 0, 0, 0, 1});
    }
    public static void glMultMatrix(FloatBuffer b) { double[] m = new double[16]; for (int i = 0; i < 16; i++) m[i] = b.get(b.position() + i); mul(m); }
    public static void glOrtho(double l, double r, double b, double t, double n, double f) {
        mul(new double[] {2 / (r - l), 0, 0, 0, 0, 2 / (t - b), 0, 0, 0, 0, -2 / (f - n), 0, -(r + l) / (r - l), -(t + b) / (t - b), -(f + n) / (f - n), 1});
    }
    public static void glGetFloat(int what, FloatBuffer out) {
        double[] m = matrix(what == 2982 ? MODELVIEW : what == 2983 ? PROJECTION : TEXTURE);
        for (int i = 0; i < 16; i++) out.put(out.position() + i, (float) m[i]);
    }
    public static double[] modelview() { return matrix(MODELVIEW).clone(); }
    public static void glGetInteger(int what, IntBuffer out) { }

    private static float[] point(int which, float x, float y, float z, float w) {
        double[] m = matrix(which);
        float[] r = new float[3];
        for (int k = 0; k < 3; k++) r[k] = (float) (m[k] * x + m[4 + k] * y + m[8 + k] * z + m[12 + k] * w);
        return r;
    }

    private static float[] unit(float[] v) {
        double n = Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (n > 0) for (int i = 0; i < 3; i++) v[i] /= n;
        return v;
    }

    public static void glLight(int which, int name, FloatBuffer v) {
        if (name == 4611) light[which - 16384] = unit(point(MODELVIEW, v.get(v.position()), v.get(v.position() + 1), v.get(v.position() + 2), 0));
    }
    public static void glLightModel(int name, FloatBuffer v) { }
    public static void glColorMaterial(int a, int b) { }
    public static void glShadeModel(int m) { shade = m; }
    public static void glColor4f(float r, float g, float b, float a) { color[0] = r; color[1] = g; color[2] = b; color[3] = a; }
    public static void glNormal3f(float x, float y, float z) { normal[0] = x; normal[1] = y; normal[2] = z; }
    public static void glEnable(int cap) { if (cap == 3553) tex2d[unit] = true; else on[cap] = true; }
    public static void glDisable(int cap) { if (cap == 3553) tex2d[unit] = false; else on[cap] = false; }
    public static boolean glIsEnabled(int cap) { return cap == 3553 ? tex2d[unit] : on[cap]; }
    public static void glAlphaFunc(int f, float r) { alpha = r; }
    public static void glBlendFunc(int s, int d) { src = s; dst = d; }
    static void separate(int s, int d) { src = s; dst = d; }
    public static void glDepthFunc(int f) { depthFunc = f; }
    public static void glDepthMask(boolean b) { depthMask = b; }
    public static void glColorMask(boolean r, boolean g, boolean b, boolean a) { colorMask = r; }
    public static void glCullFace(int f) { face = f; }
    public static void glPolygonOffset(float a, float b) { }
    public static void glLogicOp(int op) { }
    public static void glFogi(int a, int b) { }
    public static void glFogf(int a, float b) { }
    public static void glFog(int a, FloatBuffer b) { }
    public static void glLineWidth(float w) { }
    public static void glViewport(int a, int b, int c, int d) { }
    public static void glClear(int m) { }
    public static void glClearDepth(double d) { }
    public static void glClearColor(float r, float g, float b, float a) { }
    public static void glPushAttrib(int m) { }
    public static void glPopAttrib() { }
    public static int glGetError() { return 0; }
    public static String glGetString(int n) { return "none"; }
    public static int glGenTextures() { return textures++; }
    public static void glDeleteTextures(int t) { }
    public static void glBindTexture(int target, int t) { bound[unit] = t; }
    public static void glTexParameteri(int a, int b, int c) { }
    public static void glTexParameterf(int a, int b, float c) { }
    public static void glTexImage2D(int a, int b, int c, int d, int e, int f, int g, int h, IntBuffer i) { }
    public static void glTexSubImage2D(int a, int b, int c, int d, int e, int f, int g, int h, IntBuffer i) { }
    public static void glTexEnvi(int a, int b, int c) { }
    public static void glTexEnvf(int a, int b, float c) { }
    public static void glTexEnv(int a, int b, FloatBuffer v) { for (int i = 0; i < 4; i++) overlay[i] = v.get(v.position() + i); }
    public static void glTexGeni(int a, int b, int c) { }
    public static void glTexGen(int a, int b, FloatBuffer v) { }

    static void active(int u) { unit = u; }
    static void clientActive(int u) { clientUnit = u; }
    static void lightCoord(float u, float v) { lightU = u; lightV = v; }

    private static int slot(int cap) { return cap == 32884 ? 0 : cap == 32888 ? clientUnit == 0 ? 1 : 4 : cap == 32886 ? 2 : 3; }
    public static void glEnableClientState(int cap) { array[slot(cap)] = true; }
    public static void glDisableClientState(int cap) { array[slot(cap)] = false; }
    private static void point(int i, int s, ByteBuffer b) { pointer[i] = b; offset[i] = b.position(); stride[i] = s; }
    public static void glVertexPointer(int n, int type, int s, ByteBuffer b) { point(0, s, b); }
    public static void glTexCoordPointer(int n, int type, int s, ByteBuffer b) { point(clientUnit == 0 ? 1 : 4, s, b); }
    public static void glColorPointer(int n, int type, int s, ByteBuffer b) { point(2, s, b); }
    public static void glNormalPointer(int type, int s, ByteBuffer b) { point(3, s, b); }

    public static void glDrawArrays(int m, int first, int count) {
        Prim p = new Prim();
        p.mode = m;
        p.pos = new float[count][];
        if (array[1]) p.uv = new float[count][];
        if (array[2]) p.color = new float[count][];
        if (array[3]) p.normal = new float[count][];
        if (array[4]) p.light = new float[count][];
        for (int i = 0; i < count; i++) {
            ByteBuffer b = pointer[0];
            int at = offset[0] + (first + i) * stride[0];
            p.pos[i] = new float[] {b.getFloat(at), b.getFloat(at + 4), b.getFloat(at + 8)};
            if (array[1]) { b = pointer[1]; at = offset[1] + (first + i) * stride[1]; p.uv[i] = new float[] {b.getFloat(at), b.getFloat(at + 4)}; }
            if (array[2]) {
                b = pointer[2];
                at = offset[2] + (first + i) * stride[2];
                p.color[i] = new float[] {(b.get(at) & 255) / 255f, (b.get(at + 1) & 255) / 255f, (b.get(at + 2) & 255) / 255f, (b.get(at + 3) & 255) / 255f};
            }
            if (array[3]) { b = pointer[3]; at = offset[3] + (first + i) * stride[3]; p.normal[i] = new float[] {b.get(at) / 127f, b.get(at + 1) / 127f, b.get(at + 2) / 127f}; }
            if (array[4]) { b = pointer[4]; at = offset[4] + (first + i) * stride[4]; p.light[i] = new float[] {b.getShort(at), b.getShort(at + 2)}; }
        }
        submit(p);
    }

    public static void glBegin(int m) { immediate = new Prim(); immediate.mode = m; ipos.clear(); iuv.clear(); }
    public static void glTexCoord2f(float u, float v) { texcoord[0] = u; texcoord[1] = v; }
    public static void glVertex3f(float x, float y, float z) { ipos.add(new float[] {x, y, z}); iuv.add(texcoord.clone()); }
    public static void glEnd() {
        immediate.pos = ipos.toArray(new float[0][]);
        immediate.uv = iuv.toArray(new float[0][]);
        submit(immediate);
    }

    public static int glGenLists(int n) { int r = nextList; nextList += n; return r; }
    public static void glDeleteLists(int l, int n) { for (int i = 0; i < n; i++) lists.remove(l + i); }
    public static void glNewList(int l, int m) { lists.put(l, recording = new ArrayList<Prim>()); }
    public static void glEndList() { recording = null; }
    public static void glCallList(int l) { List<Prim> p = lists.get(l); if (p != null) for (Prim q : p) draw(q); }

    private static void submit(Prim p) { if (recording != null) recording.add(p); else draw(p); }

    private static int face = 1029;
    private static float alpha = 0.1f;

    private static void draw(Prim p) {
        if (listener == null) return;
        if (p.mode == 7) for (int i = 0; i + 3 < p.pos.length; i += 4) quad(p, i, i + 1, i + 2, i + 3);
        else if (p.mode == 6 && p.pos.length == 5) { quad(p, 0, 1, 2, 3); quad(p, 0, 3, 4, 4); }
        else if (p.mode == 5 && p.pos.length % 2 == 0) for (int i = 0; i + 3 < p.pos.length; i += 2) quad(p, i, i + 1, i + 3, i + 2);
    }

    private static void quad(Prim p, int a, int b, int c, int d) {
        int[] at = {a, b, c, d};
        Quad q = new Quad();
        q.texture = bound[0];
        q.textured = tex2d[0];
        q.blend = on[3042];
        q.blendSrc = src;
        q.blendDst = dst;
        q.lightmap = tex2d[1];
        q.overlay = tex2d[2];
        System.arraycopy(overlay, 0, q.overlayColor, 0, 4);
        q.lightU = lightU;
        q.lightV = lightV;
        q.depthFunc = depthFunc;
        q.depthMask = depthMask;
        q.colorMask = colorMask;
        q.cull = on[2884];
        q.face = face;
        q.alpha = on[3008] ? alpha : -1;
        q.lights = p.light != null;
        for (int i = 0; i < 4; i++) {
            int k = at[i];
            float[] v = p.pos[k], col = (p.color != null ? p.color[k] : color).clone();
            q.pos[i] = point(MODELVIEW, v[0], v[1], v[2], 1);
            if (p.uv != null) {
                double[] m = current.get(TEXTURE);
                q.uv[i] = m == null ? p.uv[k] : new float[] {(float) (m[0] * p.uv[k][0] + m[4] * p.uv[k][1] + m[12]), (float) (m[1] * p.uv[k][0] + m[5] * p.uv[k][1] + m[13])};
            } else q.uv[i] = new float[2];
            if (on[2896]) {
                /* ambient 0.4, two lights of 0.6, GL_COLOR_MATERIAL and normals of length 1 */
                float[] n = p.normal != null ? p.normal[k] : normal;
                float[] e = unit(direction(n));
                float l = 0.4f;
                for (int j = 0; j < 2; j++) if (on[16384 + j] && light[j] != null) l += 0.6f * Math.max(0, e[0] * light[j][0] + e[1] * light[j][1] + e[2] * light[j][2]);
                for (int j = 0; j < 3; j++) col[j] = Math.min(1, col[j] * Math.min(l, 1e9f));
            }
            q.color[i] = col;
            q.light[i] = q.lights ? p.light[k] : new float[] {lightU, lightV};
        }
        if (shade == 7424) for (int i = 0; i < 3; i++) q.color[i] = q.color[3];      /* GL_FLAT: the last corner's */
        listener.quad(q);
    }

    /* the inverse transpose of the upper 3x3, up to a positive factor */
    private static float[] direction(float[] n) {
        double[] m = matrix(MODELVIEW);
        double[] c = new double[9];
        double det;
        c[0] = m[5] * m[10] - m[6] * m[9]; c[1] = m[6] * m[8] - m[4] * m[10]; c[2] = m[4] * m[9] - m[5] * m[8];
        c[3] = m[2] * m[9] - m[1] * m[10]; c[4] = m[0] * m[10] - m[2] * m[8]; c[5] = m[1] * m[8] - m[0] * m[9];
        c[6] = m[1] * m[6] - m[2] * m[5]; c[7] = m[2] * m[4] - m[0] * m[6]; c[8] = m[0] * m[5] - m[1] * m[4];
        det = m[0] * c[0] + m[1] * c[1] + m[2] * c[2];
        float[] r = new float[3];
        for (int k = 0; k < 3; k++) r[k] = (float) ((c[k] * n[0] + c[3 + k] * n[1] + c[6 + k] * n[2]) * Math.signum(det));
        return r;
    }
}
