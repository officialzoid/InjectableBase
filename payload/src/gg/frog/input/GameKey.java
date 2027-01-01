package gg.frog.input;

import net.minecraft.client.KeyMapping;

public final class GameKey {
    private static final String KEYBOARD = "key.keyboard.";
    private static final String MOUSE = "key.mouse.";

    private final KeyMapping mapping;
    private int held;

    public GameKey(KeyMapping mapping) {
        this.mapping = mapping;
    }

    public void hold(boolean wanted) {
        if (wanted && !mapping.isDown()) {
            held = code();
            send(held, true);
        } else if (!wanted && held != 0) {
            send(held, false);
            held = 0;
        }
    }

    public void tap() {
        int code = code();
        send(code, true);
        send(code, false);
    }

    private static void send(int code, boolean down) {
        if (code > 0) Input.key(code, down);
        else if (code < 0) Input.button(-code - 1, down);
    }

    private int code() {
        String name = mapping.saveString();
        if (name.startsWith(MOUSE)) {
            return switch (name.substring(MOUSE.length())) {
                case "left" -> -1;
                case "right" -> -2;
                case "middle" -> -3;
                case "4" -> -4;
                case "5" -> -5;
                default -> 0;
            };
        }
        if (!name.startsWith(KEYBOARD)) return 0;

        String key = name.substring(KEYBOARD.length());
        if (key.length() == 1) return Character.toUpperCase(key.charAt(0));
        if (key.matches("f\\d\\d?")) return 0x6F + Integer.parseInt(key.substring(1));
        return switch (key) {
            case "left.shift" -> 0xA0;
            case "right.shift" -> 0xA1;
            case "left.control" -> 0xA2;
            case "right.control" -> 0xA3;
            case "left.alt" -> 0xA4;
            case "right.alt" -> 0xA5;
            case "space" -> 0x20;
            case "tab" -> 0x09;
            case "enter" -> 0x0D;
            case "backspace" -> 0x08;
            case "caps.lock" -> 0x14;
            case "page.up" -> 0x21;
            case "page.down" -> 0x22;
            case "end" -> 0x23;
            case "home" -> 0x24;
            case "left" -> 0x25;
            case "up" -> 0x26;
            case "right" -> 0x27;
            case "down" -> 0x28;
            case "insert" -> 0x2D;
            case "delete" -> 0x2E;
            case "semicolon" -> 0xBA;
            case "equal" -> 0xBB;
            case "comma" -> 0xBC;
            case "minus" -> 0xBD;
            case "period" -> 0xBE;
            case "slash" -> 0xBF;
            case "grave.accent" -> 0xC0;
            case "left.bracket" -> 0xDB;
            case "backslash" -> 0xDC;
            case "right.bracket" -> 0xDD;
            case "apostrophe" -> 0xDE;
            default -> 0;
        };
    }
}
