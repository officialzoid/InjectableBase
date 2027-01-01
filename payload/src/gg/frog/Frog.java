package gg.frog;

import gg.frog.event.TickHook;
import gg.frog.gfx.SurfaceHook;
import gg.frog.ui.Menu;
import net.minecraft.client.Minecraft;

public final class Frog {
    private Frog() {}

    public static boolean start() {
        if (System.getProperties().putIfAbsent("frog.loaded", "true") != null) return false;

        Minecraft client = Minecraft.getInstance();
        client.execute(() -> {
            TickHook.install();
            SurfaceHook.install(client, new Menu(client));
        });
        return true;
    }
}
