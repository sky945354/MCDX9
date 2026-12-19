package com.mcdx9;

import java.util.ArrayList;
import java.util.List;

import net.fabricmc.loader.api.FabricLoader;
import net.fabricmc.loader.api.ModContainer;

/**
 * Detects renderer mods that would fight with a replacement render backend.
 *
 * <p>A Direct3D 9 backend takes over the whole Blaze3D pipeline, which is exactly the
 * layer Sodium / Iris / Embeddium / OptiFine and friends rewrite or hook into. Loading
 * both is not a soft degradation, it is a hard crash or a black screen, so the mod
 * reports them up front instead of letting the user find out on world load.
 *
 * <p>Nothing is blocked at this stage: the D3D9 backend is not wired up yet, so a
 * conflict is a warning, not a refusal to start. Once the backend really renders, the
 * same list can be promoted into a hard "breaks" rule in fabric.mod.json.
 */
public final class RenderCompat {

    /** mod id, display name */
    private static final String[][] KNOWN_RENDERER_MODS = {
            {"sodium", "Sodium"},
            {"embeddium", "Embeddium"},
            {"rubidium", "Rubidium"},
            {"magnesium", "Magnesium"},
            {"iris", "Iris"},
            {"oculus", "Oculus"},
            {"optifine", "OptiFine"},
            {"optifabric", "OptiFabric"},
            {"canvas", "Canvas"},
            {"nvidium", "Nvidium"},
    };

    private static final List<String> FOUND = new ArrayList<>();

    private RenderCompat() {
    }

    public static void scan() {
        FOUND.clear();
        FabricLoader loader = FabricLoader.getInstance();
        for (String[] pair : KNOWN_RENDERER_MODS) {
            if (!loader.isModLoaded(pair[0])) {
                continue;
            }
            String name = pair[1];
            try {
                ModContainer mod = loader.getModContainer(pair[0]).orElse(null);
                if (mod != null) {
                    name = mod.getMetadata().getName();
                }
            } catch (Throwable ignored) {
                // keep the hardcoded display name
            }
            FOUND.add(name);
            McDx9Mod.LOGGER.warn("[mcdx9] renderer mod detected: {} ({}) - this mod rewrites the"
                    + " render pipeline and may conflict with a replacement backend", name, pair[0]);
        }
        if (FOUND.isEmpty()) {
            McDx9Mod.LOGGER.info("[mcdx9] no known renderer mod found, nothing to conflict with");
        }
    }

    public static boolean hasConflicts() {
        return !FOUND.isEmpty();
    }

    /** At most two names, then "..." so the hint fits under the button. */
    public static String summary() {
        if (FOUND.isEmpty()) {
            return "";
        }
        if (FOUND.size() == 1) {
            return FOUND.get(0);
        }
        return FOUND.get(0) + ", " + FOUND.get(1) + (FOUND.size() > 2 ? ", ..." : "");
    }
}