package gg.frog.event;

import java.lang.classfile.*;
import java.lang.classfile.instruction.ReturnInstruction;
import java.lang.constant.*;
import java.util.Properties;
import net.minecraft.client.Minecraft;

public final class TickHook {
    private TickHook() {}

    public static void install() {
        System.getProperties().put("frog.pre", (Runnable) () -> EventBus.post(new EventPreTick()));
        System.getProperties().put("frog.post", (Runnable) () -> EventBus.post(new EventPostTick()));
        retransform(Minecraft.class);
    }

    private static native boolean retransform(Class<?> target);

    private static byte[] transform(byte[] bytes) {
        ClassFile file = ClassFile.of(ClassFile.ClassHierarchyResolverOption.of(
                ClassHierarchyResolver.ofClassLoading(Minecraft.class.getClassLoader())));
        CodeTransform hook = new CodeTransform() {
            @Override
            public void atStart(CodeBuilder code) {
                call(code, "frog.pre");
            }

            @Override
            public void accept(CodeBuilder code, CodeElement element) {
                if (element instanceof ReturnInstruction) call(code, "frog.post");
                code.with(element);
            }
        };
        return file.transformClass(file.parse(bytes), ClassTransform.transformingMethods(
                method -> method.methodName().equalsString("tick") && method.methodType().equalsString("()V"),
                MethodTransform.transformingCode(hook)));
    }

    private static void call(CodeBuilder code, String key) {
        ClassDesc properties = ClassDesc.of(Properties.class.getName());
        ClassDesc runnable = ClassDesc.of("java.lang.Runnable");
        code.invokestatic(ClassDesc.of("java.lang.System"), "getProperties", MethodTypeDesc.of(properties))
                .ldc(key)
                .invokevirtual(properties, "get", MethodTypeDesc.of(ConstantDescs.CD_Object, ConstantDescs.CD_Object))
                .checkcast(runnable)
                .invokeinterface(runnable, "run", MethodTypeDesc.of(ConstantDescs.CD_void));
    }
}
