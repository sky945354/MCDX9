package com.mcdx9;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;
import net.fabricmc.fabric.api.client.screen.v1.ScreenEvents;
import net.fabricmc.fabric.api.client.screen.v1.Screens;
import net.minecraft.client.MinecraftClient;
import net.minecraft.client.font.TextRenderer;
import net.minecraft.client.gui.DrawContext;
import net.minecraft.client.gui.screen.option.VideoOptionsScreen;
import net.minecraft.client.gui.widget.ButtonWidget;
import net.minecraft.text.Text;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL20;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Entry point.
 *
 * <p>1. Registers a backend selector on the Video Settings screen, so the backend is
 * actually selectable in game instead of being a hidden log line.
 *
 * <p>2. Draws red hints under that button: "restart required", "software rendering",
 * "conflicting renderer mod". Every string is a translation key.
 *
 * <p>3. Defers the GL probe to the first client tick. Calling gl* inside
 * onInitializeClient() runs before Minecraft creates its window / GL context and
 * crashes the JVM natively in lwjgl_opengl.dll (EXCEPTION_ACCESS_VIOLATION), which is
 * exactly what hs_err_pid4792.log recorded.
 *
 * <p>The backend is never restarted automatically: switching only writes the config
 * file, and the value is read once at the next launch.
 */
public class McDx9Mod implements ClientModInitializer {

    public static final String MOD_ID = "mcdx9";
    public static final Logger LOGGER = LoggerFactory.getLogger(MOD_ID);

    /** red used for every hint under the button */
    private static final int WARN_COLOR = 0xFF5555;
    private static final int MAX_HINT_LINES = 3;

    private static boolean probed = false;
    private static boolean switchedThisSession = false;
    private static boolean softwareRendering = false;
    private static boolean glTooOld = false;
    private static String rendererName = "unknown";

    @Override
    public void onInitializeClient() {
        BackendConfig.load();
        LOGGER.info("[mcdx9] mod loaded, render backend = {}", BackendConfig.get().name());
        LOGGER.info("[mcdx9] os = {}", PlatformProbe.OS_NAME);

        if (!PlatformProbe.IS_WINDOWS) {
            LOGGER.warn("[mcdx9] Direct3D 9 is Windows only; on {} the backend is forced to AUTO",
                    PlatformProbe.OS_NAME);
            BackendConfig.forceNonWindowsFallback();
        }

        RenderCompat.scan();

        registerVideoSettingsButton();
        registerGlProbe();
    }

    /** Adds the backend selector to the video settings screen. */
    private void registerVideoSettingsButton() {
        ScreenEvents.AFTER_INIT.register((client, screen, scaledWidth, scaledHeight) -> {
            if (!(screen instanceof VideoOptionsScreen)) {
                return;
            }

            if (!PlatformProbe.IS_WINDOWS) {
                // Visible but disabled on purpose: hiding it would look like the mod
                // simply does not exist on this platform.
                ButtonWidget blocked = ButtonWidget.builder(
                                Text.translatable("mcdx9.button.unsupported"),
                                b -> {
                                    // disabled widget, nothing to do
                                })
                        .dimensions(scaledWidth - 165, 6, 155, 20)
                        .build();
                blocked.active = false;
                Screens.getButtons(screen).add(blocked);
            } else {
                ButtonWidget button = ButtonWidget.builder(
                                BackendConfig.buttonLabel(),
                                b -> {
                                    BackendConfig.Backend next = BackendConfig.cycle();
                                    switchedThisSession = true;
                                    b.setMessage(BackendConfig.buttonLabel());
                                    LOGGER.info("[mcdx9] render backend -> {}", next.name());
                                    if (next == BackendConfig.Backend.D3D9) {
                                        LOGGER.warn("[mcdx9] Direct3D 9 backend is not implemented yet;"
                                                + " the game keeps rendering through OpenGL until the next start");
                                    }
                                })
                        .dimensions(scaledWidth - 165, 6, 155, 20)
                        .build();
                Screens.getButtons(screen).add(button);
            }

            ScreenEvents.afterRender(screen).register((s, context, mouseX, mouseY, tickDelta) ->
                    drawHints(context, s.width));
        });
    }

    /** Draws the red status lines directly under the selector button. */
    private static void drawHints(DrawContext context, int screenWidth) {
        List<Text> lines = new ArrayList<>();

        if (!PlatformProbe.IS_WINDOWS) {
            lines.add(Text.translatable("mcdx9.tip.unsupported"));
            lines.add(Text.translatable("mcdx9.tip.unsupported_detail"));
        } else {
            if (switchedThisSession) {
                lines.add(Text.translatable("mcdx9.tip.restart"));
            }
            if (softwareRendering) {
                lines.add(Text.translatable("mcdx9.tip.software", rendererName));
            }
            if (RenderCompat.hasConflicts()) {
                lines.add(Text.translatable("mcdx9.tip.conflict", RenderCompat.summary()));
            }
            if (BackendConfig.get() == BackendConfig.Backend.D3D9) {
                lines.add(Text.translatable("mcdx9.tip.d3d9_pending"));
            }
            if (glTooOld) {
                lines.add(Text.translatable("mcdx9.tip.gl_low"));
            }
        }

        TextRenderer textRenderer = MinecraftClient.getInstance().textRenderer;
        int y = 28;
        int shown = Math.min(lines.size(), MAX_HINT_LINES);
        for (int i = 0; i < shown; i++) {
            Text line = lines.get(i);
            int x = screenWidth - 10 - textRenderer.getWidth(line);
            context.drawTextWithShadow(textRenderer, line, x, y + i * 11, WARN_COLOR);
        }
    }

    /** Probes the GL context once the window really exists. */
    private void registerGlProbe() {
        ClientTickEvents.END_CLIENT_TICK.register(client -> {
            if (probed) {
                return;
            }
            if (client == null || client.getWindow() == null) {
                return;
            }
            probed = true;

            try {
                String vendor = GL11.glGetString(GL11.GL_VENDOR);
                String renderer = GL11.glGetString(GL11.GL_RENDERER);
                String version = GL11.glGetString(GL11.GL_VERSION);
                String glsl = GL11.glGetString(GL20.GL_SHADING_LANGUAGE_VERSION);

                rendererName = shorten(renderer);
                softwareRendering = looksSoftware(renderer);

                LOGGER.info("[mcdx9] GL_VENDOR   = {}", vendor);
                LOGGER.info("[mcdx9] GL_RENDERER = {}", renderer);
                LOGGER.info("[mcdx9] GL_VERSION  = {}", version);
                LOGGER.info("[mcdx9] GLSL        = {}", glsl);

                if (softwareRendering) {
                    LOGGER.warn("[mcdx9] this context is a software rasterizer ({});"
                            + " the reported GL version is not backed by a real GPU", rendererName);
                }

                int major = 0;
                int minor = 0;
                if (version != null) {
                    String head = version.split(" ")[0];
                    String[] parts = head.split("\\.");
                    if (parts.length >= 2) {
                        major = parseSafe(parts[0]);
                        minor = parseSafe(parts[1]);
                    }
                }
                boolean coreOk = (major > 3) || (major == 3 && minor >= 2);
                glTooOld = !coreOk;
                LOGGER.info("[mcdx9] context {} the 3.2 core requirement of vanilla Blaze3D",
                        coreOk ? "MEETS" : "FAILS");
            } catch (Throwable t) {
                LOGGER.warn("[mcdx9] GL probe failed", t);
            }
        });
    }

    /** llvmpipe / softpipe / swrast / Microsoft Basic Render are CPU rasterizers. */
    private static boolean looksSoftware(String renderer) {
        if (renderer == null) {
            return false;
        }
        String r = renderer.toLowerCase(Locale.ROOT);
        return r.contains("llvmpipe")
                || r.contains("softpipe")
                || r.contains("swrast")
                || r.contains("microsoft basic render")
                || r.contains("gdi generic")
                || r.contains("software rasterizer");
    }

    /** "llvmpipe (LLVM 14.0.3, 256 bits)" -> "llvmpipe", keeps the hint short. */
    private static String shorten(String renderer) {
        if (renderer == null || renderer.isBlank()) {
            return "unknown";
        }
        int cut = renderer.indexOf('(');
        String head = (cut > 0 ? renderer.substring(0, cut) : renderer).trim();
        if (head.length() > 28) {
            head = head.substring(0, 28);
        }
        return head;
    }

    private static int parseSafe(String s) {
        try {
            return Integer.parseInt(s.replaceAll("[^0-9]", ""));
        } catch (NumberFormatException e) {
            return 0;
        }
    }
}