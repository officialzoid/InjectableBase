package gg.frog.module.setting;

public abstract sealed class Setting permits BooleanSetting, NumberSetting, ModeSetting {
    public final String name;

    Setting(String name) {
        this.name = name;
    }
}
