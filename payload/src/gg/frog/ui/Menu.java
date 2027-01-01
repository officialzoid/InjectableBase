package gg.frog.ui;

import gg.frog.gfx.Canvas;
import gg.frog.input.Input;
import gg.frog.input.Keybind;
import gg.frog.module.Category;
import gg.frog.module.Module;
import gg.frog.module.Modules;
import gg.frog.module.setting.*;
import java.util.EnumSet;
import java.util.HashSet;
import java.util.Set;
import java.util.function.Consumer;
import net.minecraft.client.Minecraft;

public final class Menu implements Consumer<Canvas> {
    private static final int PANEL = 0xF51A1A1B, HOVER = 0xFF242426, LINE = 0xFF2C2C2E;
    private static final int TEXT = 0xFFD6D6DA, MUTED = 0xFF77777E, ON = 0xFFF4F4F5, DARK = 0xFF161617, GREEN = 0xFF3FB950;
    private static final int W = 220, H = 36;

    private final Minecraft client;
    private final Keybind toggle = new Keybind(Input.RIGHT_SHIFT);
    private final Keybind left = new Keybind(1), right = new Keybind(2);
    private final Set<Category> shown = EnumSet.noneOf(Category.class);
    private final Set<Module> expanded = new HashSet<>();
    private NumberSetting dragging;
    private Canvas canvas;
    private float scale, mouseX, mouseY, top, bottom, offset, content;
    private boolean click, context;

    public Menu(Minecraft client) {
        this.client = client;
    }

    @Override
    public void accept(Canvas target) {
        boolean pressed = toggle.pressed();
        click = left.pressed();
        context = right.pressed();
        if (pressed && (client.gui.screen() == null || client.gui.screen() instanceof MenuScreen)) {
            client.gui.setScreen(client.gui.screen() == null ? new MenuScreen() : null);
        }
        if (!(client.gui.screen() instanceof MenuScreen screen)) {
            dragging = null;
            return;
        }
        canvas = target;
        scale = Math.max(1.0f, canvas.height() / 720.0f);
        float ratio = (float) canvas.width() / client.getWindow().getScreenWidth();
        mouseX = (float) client.mouseHandler.xpos() * ratio / scale;
        mouseY = (float) client.mouseHandler.ypos() * ratio / scale;
        if (!Input.isDown(1)) dragging = null;

        sidebar();
        if (shown.contains(Category.COMBAT)) window(Category.COMBAT, 24 + W + 12, screen);
        screen.scroll = 0;
    }

    private void sidebar() {
        float y = 24;
        box(24, y, W, H * (1 + Category.values().length) + 6, PANEL, 10);
        text("frog", 38, y, 20, GREEN);
        for (Category category : Category.values()) {
            y += H;
            boolean hover = over(24, y, W, H);
            if (hover || shown.contains(category)) box(28, y + 2, W - 8, H - 4, HOVER, 7);
            text(category.title, 40, y, 14, TEXT);
            text(shown.contains(category) ? "-" : "+", 24 + W - 24, y, 16, MUTED);
            if (hover && click && !shown.remove(category)) shown.add(category);
        }
    }

    private void window(Category category, float x, MenuScreen screen) {
        float limit = canvas.height() / scale - 48 - H;
        float view = Math.min(content, limit);
        if (over(x, 24, W, H + view)) offset -= (float) screen.scroll * 28;
        offset = Math.clamp(offset, 0, Math.max(0, content - limit));

        box(x, 24, W, H + view + 6, PANEL, 10);
        text(category.title, x + 14, 24, 15, ON);
        top = 24 + H;
        bottom = top + view;
        canvas.clip(top * scale, bottom * scale);

        float y = top - offset;
        for (Module module : Modules.ALL) {
            if (module.category != category) continue;
            boolean hover = inside(x, y, W, H);
            int color = module.enabled() ? DARK : TEXT;
            if (module.enabled()) box(x, y, W, H, ON, 0);
            else if (hover) box(x, y, W, H, HOVER, 0);
            text(module.name, x + 14, y, 14, color);
            text(expanded.contains(module) ? "-" : "+", x + W - 24, y, 16, color);
            if (hover && (context || click && mouseX > x + W - 36)) {
                if (!expanded.remove(module)) expanded.add(module);
            } else if (hover && click) {
                module.toggle();
            }
            y += H;
            if (expanded.contains(module)) {
                for (Setting setting : module.settings) y = setting(setting, x, y);
            }
        }
        content = y + offset - top;
        canvas.unclip();
    }

    private float setting(Setting setting, float x, float y) {
        boolean hover = inside(x, y, W, H);
        text(setting.name, x + 14, y, 13, TEXT);
        switch (setting) {
            case BooleanSetting flag -> {
                box(x + W - 44, y + 11, 28, 14, flag.value ? GREEN : LINE, 7);
                box(x + W - (flag.value ? 28 : 42), y + 13, 10, 10, ON, 5);
                if (hover && click) flag.value = !flag.value;
            }
            case NumberSetting number -> {
                String value = number.step >= 1 ? String.valueOf(Math.round(number.value)) : String.format("%.2f", number.value);
                text(value, x + W - 14 - width(value, 12), y, 12, MUTED);
                if (hover && click) dragging = number;
                if (dragging == number) number.slide((mouseX - x - 14) / (W - 28));
                float fill = (float) ((number.value - number.min) / (number.max - number.min)) * (W - 28);
                box(x + 14, y + H, W - 28, 4, LINE, 2);
                box(x + 14, y + H, fill, 4, GREEN, 2);
                box(x + 8 + fill, y + H - 4, 12, 12, ON, 6);
                if (inside(x, y + H - 8, W, 20) && click) dragging = number;
                return y + H + 16;
            }
            case ModeSetting mode -> {
                text(mode.value, x + W - 14 - width(mode.value, 12), y, 12, MUTED);
                if (hover && click) mode.open = !mode.open;
                if (!mode.open) return y + H;
                for (String option : mode.modes) {
                    y += H - 6;
                    boolean over = inside(x, y + 3, W, H - 6);
                    box(x + 10, y + 3, W - 20, H - 6, over ? HOVER : LINE, 5);
                    text(option, x + 20, y, 13, option.equals(mode.value) ? GREEN : TEXT);
                    if (over && click) {
                        mode.value = option;
                        mode.open = false;
                    }
                }
            }
        }
        return y + H;
    }

    private boolean over(float x, float y, float w, float h) {
        return mouseX >= x && mouseX < x + w && mouseY >= y && mouseY < y + h;
    }

    private boolean inside(float x, float y, float w, float h) {
        return mouseY >= top && mouseY < bottom && over(x, y, w, h);
    }

    private void box(float x, float y, float w, float h, int color, float radius) {
        canvas.rect(x * scale, y * scale, w * scale, h * scale, color, radius * scale);
    }

    private float width(String text, int size) {
        return canvas.textWidth(text, Math.round(size * scale)) / scale;
    }

    private void text(String text, float x, float y, int size, int color) {
        int pixels = Math.round(size * scale);
        canvas.text(text, x * scale, y * scale + (H * scale - canvas.lineHeight(pixels)) * 0.5f, pixels, color);
    }
}
