package gg.frog.input;

public final class Input {
    public static final int RIGHT_SHIFT = 0xA1;

    public static final int MOUSE_LEFT = 0;
    public static final int MOUSE_RIGHT = 1;
    public static final int MOUSE_MIDDLE = 2;

    private Input() {}

    public static native boolean isDown(int key);

    public static native void key(int key, boolean down);

    public static native void button(int button, boolean down);

    public static native void move(int dx, int dy);

    public static native void scroll(int notches);
}
