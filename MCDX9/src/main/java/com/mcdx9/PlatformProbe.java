package com.mcdx9;

import java.util.Locale;

/**
 * Tells the mod which operating system it is running on.
 *
 * <p>Direct3D 9 is a Windows-only API. On Android / iOS / macOS / Linux the selector
 * must not pretend to work: the button stays visible but disabled, and the backend is
 * forced back to AUTO so the game never tries to load a backend that cannot exist.
 */
public final class PlatformProbe {

    public static final String OS_NAME = System.getProperty("os.name", "unknown");
    public static final boolean IS_WINDOWS =
            OS_NAME.toLowerCase(Locale.ROOT).contains("win");

    private PlatformProbe() {
    }
}