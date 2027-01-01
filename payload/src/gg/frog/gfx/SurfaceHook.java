package gg.frog.gfx;

import com.mojang.renderpearl.api.device.GpuSurface;
import com.mojang.renderpearl.api.textures.GpuTextureView;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Proxy;
import java.util.function.Consumer;
import net.minecraft.client.Minecraft;

public final class SurfaceHook {
    private SurfaceHook() {}

    public static void install(Minecraft client, Consumer<Canvas> painter) {
        try {
            for (Object owner : new Object[] {client, client.getWindow()}) {
                for (Field field : owner.getClass().getDeclaredFields()) {
                    if (field.getType() != GpuSurface.class) continue;
                    field.setAccessible(true);
                    Object surface = field.get(owner);
                    if (surface == null) continue;
                    field.set(owner, wrap(surface, painter));
                    return;
                }
            }
        } catch (ReflectiveOperationException | RuntimeException ignored) {
        }
    }

    private static Object wrap(Object surface, Consumer<Canvas> painter) {
        Canvas canvas = new Canvas();
        boolean[] broken = {false};
        InvocationHandler handler = (proxy, method, args) -> {
            if (!broken[0] && args != null) {
                for (Object arg : args) {
                    if (!(arg instanceof GpuTextureView target)) continue;
                    try {
                        canvas.begin(target.getWidth(0), target.getHeight(0));
                        painter.accept(canvas);
                        canvas.flush(target);
                    } catch (Throwable ignored) {
                        broken[0] = true;
                    }
                    break;
                }
            }
            try {
                return method.invoke(surface, args);
            } catch (InvocationTargetException error) {
                throw error.getCause();
            }
        };
        return Proxy.newProxyInstance(GpuSurface.class.getClassLoader(), new Class<?>[] {GpuSurface.class}, handler);
    }
}
