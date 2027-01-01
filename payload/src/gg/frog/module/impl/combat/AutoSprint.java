package gg.frog.module.impl.combat;

import gg.frog.event.EventListener;
import gg.frog.event.EventPreTick;
import gg.frog.input.GameKey;
import gg.frog.module.Category;
import gg.frog.module.Module;

public final class AutoSprint extends Module {
    private final GameKey sprint = new GameKey(client.options.keySprint);

    public AutoSprint() {
        super("AutoSprint", Category.COMBAT);
    }

    @EventListener
    private void onTick(EventPreTick event) {
        sprint.hold(client.gui.screen() == null
                && client.player != null
                && client.player.input.hasForwardImpulse());
    }

    @Override
    protected void onDisable() {
        sprint.hold(false);
    }
}
