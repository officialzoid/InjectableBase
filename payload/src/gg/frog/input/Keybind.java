package gg.frog.input;

public final class Keybind {
    private final int key;
    private boolean held;

    public Keybind(int key) {
        this.key = key;
    }

    public boolean pressed() {
        boolean down = Input.isDown(key);
        boolean pressed = down && !held;
        held = down;
        return pressed;
    }
}
