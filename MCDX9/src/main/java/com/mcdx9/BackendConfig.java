package com.mcdx9;

import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Properties;

import net.fabricmc.loader.api.FabricLoader;
import net.minecraft.text.MutableText;
import net.minecraft.text.Text;

/**
 * Render backend selection, persisted to config/mcdx9.properties.
 *
 * <p>AUTO    - keep vanilla Blaze3D (OpenGL) behaviour
 * <p>OPENGL  - force vanilla Blaze3D (OpenGL)
 * <p>D3D9    - Direct3D 9 backend (not wired up yet, selection is recorded only)
 *
 * <p>The file is written immediately on every switch, but it is only read once,
 * in {@link #load()}, during client init. That is why changing the backend never
 * restarts anything by itself: it takes effect on the next game launch.
 *
 * <p>All labels are translation keys, no hardcoded strings here.
 */
public final class BackendConfig {

    public enum Backend {
        AUTO("auto"),
        OPENGL("opengl"),
        D3D9("d3d9");

        /** suffix of the translation key, e.g. mcdx9.backend.auto */
        public final String key;

        Backend(String key) {
            this.key = key;
        }

        public MutableText label() {
            return Text.translatable("mcdx9.backend." + key);
        }

        public Backend next() {
            Backend[] all = values();
            return all[(ordinal() + 1) % all.length];
        }

        public static Backend byName(String raw) {
            for (Backend b : values()) {
                if (b.name().equalsIgnoreCase(raw)) {
                    return b;
                }
            }
            return AUTO;
        }
    }

    private static Backend current = Backend.AUTO;

    private BackendConfig() {
    }

    private static Path file() {
        return FabricLoader.getInstance().getConfigDir().resolve("mcdx9.properties");
    }

    public static Backend get() {
        return current;
    }

    public static void load() {
        Path path = file();
        if (!Files.isRegularFile(path)) {
            return;
        }
        Properties props = new Properties();
        try (InputStream in = Files.newInputStream(path)) {
            props.load(in);
            current = Backend.byName(props.getProperty("backend", "AUTO"));
        } catch (Exception e) {
            McDx9Mod.LOGGER.warn("[mcdx9] cannot read mcdx9.properties", e);
        }
    }

    public static void save() {
        Path path = file();
        Properties props = new Properties();
        props.setProperty("backend", current.name());
        try {
            Files.createDirectories(path.getParent());
            try (OutputStream out = Files.newOutputStream(path)) {
                props.store(out, "mcdx9 render backend");
            }
        } catch (Exception e) {
            McDx9Mod.LOGGER.warn("[mcdx9] cannot write mcdx9.properties", e);
        }
    }

    public static Backend cycle() {
        current = current.next();
        save();
        return current;
    }

    /** Label of the selector button, e.g. "Render backend: Direct3D 9". */
    public static MutableText buttonLabel() {
        return Text.translatable("mcdx9.button.backend", current.label());
    }

    /**
     * Direct3D 9 only exists on Windows. On any other platform the stored value is
     * reset to AUTO and written back, so a copy of the config folder does not drag a
     * dead setting onto a machine where it can never work.
     */
    public static void forceNonWindowsFallback() {
        if (current == Backend.D3D9) {
            current = Backend.AUTO;
            save();
        }
    }
}