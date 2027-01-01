package gg.frog.module;

import gg.frog.module.impl.combat.AutoSprint;
import java.util.List;

public final class Modules {
    public static final List<Module> ALL = List.of(new AutoSprint());

    private Modules() {}
}
