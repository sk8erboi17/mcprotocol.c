/*
 * Layer extractor of the HIGH entity models (render.m, "ENTITY MODELS" region),
 * protocol 777 (Minecraft 26.3). Runs Mojang's LayerDefinitions.createRoots()
 * and writes schema/derived/777-entity-models.json: for every model layer the
 * texture size and the part tree (pose, cube list with texture offset, size,
 * grow, mirror, texture scale, visible faces). Only numbers and part names are
 * written; no Mojang code or asset is stored. tools/entity_model_gen.py turns
 * the layers the renderer uses into C tables.
 *
 * Usage: ExtractLayers <output.json>
 */

import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;
import net.minecraft.SharedConstants;
import net.minecraft.client.model.geom.LayerDefinitions;
import net.minecraft.client.model.geom.ModelLayerLocation;
import net.minecraft.client.model.geom.PartPose;
import net.minecraft.client.model.geom.builders.CubeDefinition;
import net.minecraft.client.model.geom.builders.CubeDeformation;
import net.minecraft.client.model.geom.builders.LayerDefinition;
import net.minecraft.client.model.geom.builders.MeshDefinition;
import net.minecraft.client.model.geom.builders.PartDefinition;
import net.minecraft.core.Direction;
import net.minecraft.server.Bootstrap;

public final class ExtractLayers {
    private static Object get(final Object o, final String name) throws Exception {
        Class<?> c = o.getClass();
        while (c != null) {
            try {
                Field f = c.getDeclaredField(name);
                f.setAccessible(true);
                return f.get(o);
            } catch (NoSuchFieldException e) {
                c = c.getSuperclass();
            }
        }
        throw new NoSuchFieldException(name);
    }

    private static String n(final double v) {
        float f = (float)v;
        if (f == Math.rint(f) && Math.abs(f) < 1.0e7) return Long.toString((long)f);
        return Float.toString(f);
    }

    private static double vec(final Object v, final String m) throws Exception {
        return ((Number)v.getClass().getMethod(m).invoke(v)).doubleValue();
    }

    private static void part(final StringBuilder sb, final PartDefinition p) throws Exception {
        PartPose pose = (PartPose)get(p, "partPose");
        List<?> cubes = (List<?>)get(p, "cubes");
        sb.append("{\"pose\":[").append(n(pose.x())).append(',').append(n(pose.y())).append(',').append(n(pose.z())).append(',')
            .append(n(pose.xRot())).append(',').append(n(pose.yRot())).append(',').append(n(pose.zRot())).append(',')
            .append(n(pose.xScale())).append(',').append(n(pose.yScale())).append(',').append(n(pose.zScale())).append("],\"cubes\":[");
        boolean first = true;
        for (Object o : cubes) {
            CubeDefinition c = (CubeDefinition)o;
            Object origin = get(c, "origin");
            Object dim = get(c, "dimensions");
            CubeDeformation g = (CubeDeformation)get(c, "grow");
            Object tc = get(c, "texCoord");
            Object ts = get(c, "texScale");
            Set<?> faces = (Set<?>)get(c, "visibleFaces");
            int mask = 0;
            for (Object d : faces) mask |= 1 << ((Direction)d).ordinal();
            if (!first) sb.append(',');
            first = false;
            sb.append('[').append(n(vec(tc, "u"))).append(',').append(n(vec(tc, "v"))).append(',')
                .append(n(vec(origin, "x"))).append(',').append(n(vec(origin, "y"))).append(',').append(n(vec(origin, "z"))).append(',')
                .append(n(vec(dim, "x"))).append(',').append(n(vec(dim, "y"))).append(',').append(n(vec(dim, "z"))).append(',')
                .append(n((Float)get(g, "growX"))).append(',').append(n((Float)get(g, "growY"))).append(',')
                .append(n((Float)get(g, "growZ"))).append(',').append(((Boolean)get(c, "mirror")) ? 1 : 0).append(',')
                .append(n(vec(ts, "u"))).append(',').append(n(vec(ts, "v"))).append(',').append(mask).append(']');
        }
        sb.append("],\"children\":{");
        TreeMap<String, PartDefinition> kids = new TreeMap<>();
        for (Map.Entry<String, PartDefinition> e : p.getChildren()) kids.put(e.getKey(), e.getValue());
        first = true;
        for (Map.Entry<String, PartDefinition> e : kids.entrySet()) {
            if (!first) sb.append(',');
            first = false;
            sb.append('"').append(e.getKey()).append("\":");
            part(sb, e.getValue());
        }
        sb.append("}}");
    }

    public static void main(final String[] args) throws Exception {
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        Map<ModelLayerLocation, LayerDefinition> roots = LayerDefinitions.createRoots();
        TreeMap<String, LayerDefinition> sorted = new TreeMap<>();
        for (Map.Entry<ModelLayerLocation, LayerDefinition> e : roots.entrySet()) sorted.put(e.getKey().toString(), e.getValue());
        StringBuilder sb = new StringBuilder();
        sb.append("{\n\"version\":777,\n\"layers\":{\n");
        boolean first = true;
        for (Map.Entry<String, LayerDefinition> e : sorted.entrySet()) {
            LayerDefinition l = e.getValue();
            MeshDefinition mesh = (MeshDefinition)get(l, "mesh");
            Object mat = get(l, "material");
            if (!first) sb.append(",\n");
            first = false;
            sb.append('"').append(e.getKey()).append("\":{\"tex\":[").append(get(mat, "xTexSize")).append(',')
                .append(get(mat, "yTexSize")).append("],\"root\":");
            part(sb, mesh.getRoot());
            sb.append('}');
        }
        sb.append("\n}\n}\n");
        Files.writeString(Path.of(args[0]), sb.toString(), StandardCharsets.UTF_8);
        System.out.println("layers: " + sorted.size());
    }
}
