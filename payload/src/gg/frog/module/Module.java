package gg.frog.module;

import gg.frog.event.EventBus;
import gg.frog.module.setting.Setting;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.client.Minecraft;

public abstract class Module {
    protected final Minecraft client = Minecraft.getInstance();
    public final String name;
    public final Category category;
    public final List<Setting> settings = new ArrayList<>();
    private boolean enabled;

    protected Module(String name, Category category) {
        this.name = name;
        this.category = category;
    }

    protected <T extends Setting> T add(T setting) {
        settings.add(setting);
        return setting;
    }

    public boolean enabled() {
        return enabled;
    }

    public void toggle() {
        enabled = !enabled;
        if (enabled) {
            EventBus.register(this);
        } else {
            EventBus.unregister(this);
            onDisable();
        }
    }

    protected void onDisable() {}
}
