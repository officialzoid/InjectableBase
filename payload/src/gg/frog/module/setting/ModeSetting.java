package gg.frog.module.setting;

import java.util.List;

public final class ModeSetting extends Setting {
    public final List<String> modes;
    public String value;
    public boolean open;

    public ModeSetting(String name, String... modes) {
        super(name);
        this.modes = List.of(modes);
        this.value = modes[0];
    }
}
