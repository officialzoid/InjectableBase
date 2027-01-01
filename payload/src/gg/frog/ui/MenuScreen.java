package gg.frog.ui;

import net.minecraft.client.gui.screens.Screen;
import net.minecraft.network.chat.Component;

final class MenuScreen extends Screen {
    double scroll;

    MenuScreen() {
        super(Component.literal("frog"));
    }

    @Override
    public boolean mouseScrolled(double x, double y, double scrollX, double scrollY) {
        scroll += scrollY;
        return true;
    }

    @Override
    public boolean isPauseScreen() {
        return false;
    }
}
