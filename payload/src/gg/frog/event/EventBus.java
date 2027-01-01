package gg.frog.event;

import java.lang.reflect.Method;
import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;

public final class EventBus {
    private record Handler(Object owner, Method method) {}

    private static final List<Handler> HANDLERS = new CopyOnWriteArrayList<>();

    private EventBus() {}

    public static void register(Object owner) {
        for (Method method : owner.getClass().getDeclaredMethods()) {
            if (!method.isAnnotationPresent(EventListener.class) || method.getParameterCount() != 1) continue;
            method.setAccessible(true);
            HANDLERS.add(new Handler(owner, method));
        }
    }

    public static void unregister(Object owner) {
        HANDLERS.removeIf(handler -> handler.owner() == owner);
    }

    public static void post(Object event) {
        for (Handler handler : HANDLERS) {
            if (handler.method().getParameterTypes()[0] != event.getClass()) continue;
            try {
                handler.method().invoke(handler.owner(), event);
            } catch (Throwable ignored) {
            }
        }
    }
}
