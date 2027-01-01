package gg.frog.module.setting;

public final class NumberSetting extends Setting {
    public final double min, max, step;
    public double value;

    public NumberSetting(String name, double value, double min, double max, double step) {
        super(name);
        this.value = value;
        this.min = min;
        this.max = max;
        this.step = step;
    }

    public void slide(double fraction) {
        double raw = min + Math.clamp(fraction, 0.0, 1.0) * (max - min);
        value = Math.min(max, min + Math.round((raw - min) / step) * step);
    }
}
