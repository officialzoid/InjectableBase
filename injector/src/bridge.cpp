#include "inject.h"
#include "input.h"
#include "tick.h"
#include <jni.h>
#include <jvmti.h>
#include <cstring>
#include <string>

namespace {

jobject GameLoader(JavaVM* vm) {
    jvmtiEnv* jvmti = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&jvmti), JVMTI_VERSION_1_2) != JNI_OK) return nullptr;

    jint count = 0;
    jclass* classes = nullptr;
    jobject loader = nullptr;
    if (jvmti->GetLoadedClasses(&count, &classes) == JVMTI_ERROR_NONE) {
        for (jint i = 0; i < count && !loader; ++i) {
            char* signature = nullptr;
            if (jvmti->GetClassSignature(classes[i], &signature, nullptr) != JVMTI_ERROR_NONE) continue;
            if (std::strcmp(signature, "Lnet/minecraft/client/Minecraft;") == 0) {
                jvmti->GetClassLoader(classes[i], &loader);
            }
            jvmti->Deallocate(reinterpret_cast<unsigned char*>(signature));
        }
        jvmti->Deallocate(reinterpret_cast<unsigned char*>(classes));
    }
    jvmti->DisposeEnvironment();
    return loader;
}

std::wstring JarPath() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&JarPath), &self);
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring jar = path;
    return jar.substr(0, jar.rfind(L'.')) + L".jar";
}

Status Load(JNIEnv* env, jobject parent) {
    auto failed = [env] {
        if (!env->ExceptionCheck()) return false;
        env->ExceptionClear();
        return true;
    };

    const std::wstring path = JarPath();
    jstring jpath = env->NewString(reinterpret_cast<const jchar*>(path.c_str()), jsize(path.size()));

    jclass fileClass = env->FindClass("java/io/File");
    jobject file = env->NewObject(fileClass, env->GetMethodID(fileClass, "<init>", "(Ljava/lang/String;)V"), jpath);
    jobject uri = env->CallObjectMethod(file, env->GetMethodID(fileClass, "toURI", "()Ljava/net/URI;"));
    if (failed()) return Status::Failed;

    jclass uriClass = env->FindClass("java/net/URI");
    jobject url = env->CallObjectMethod(uri, env->GetMethodID(uriClass, "toURL", "()Ljava/net/URL;"));
    if (failed()) return Status::Failed;

    jobjectArray urls = env->NewObjectArray(1, env->FindClass("java/net/URL"), url);
    jclass loaderClass = env->FindClass("java/net/URLClassLoader");
    jobject loader = env->NewObject(loaderClass,
        env->GetMethodID(loaderClass, "<init>", "([Ljava/net/URL;Ljava/lang/ClassLoader;)V"), urls, parent);
    if (failed()) return Status::Failed;

    jmethodID loadClass = env->GetMethodID(loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    auto input = static_cast<jclass>(env->CallObjectMethod(loader, loadClass, env->NewStringUTF("gg.frog.input.Input")));
    if (failed()) return Status::Failed;
    const bool registered = RegisterInput(env, input);
    if (failed() || !registered) return Status::Failed;

    auto tick = static_cast<jclass>(env->CallObjectMethod(loader, loadClass, env->NewStringUTF("gg.frog.event.TickHook")));
    if (failed()) return Status::Failed;
    const bool hooked = RegisterTick(env, tick);
    if (failed() || !hooked) return Status::Failed;

    auto frog = static_cast<jclass>(env->CallObjectMethod(loader, loadClass, env->NewStringUTF("gg.frog.Frog")));
    if (failed()) return Status::Failed;

    jmethodID start = env->GetStaticMethodID(frog, "start", "()Z");
    if (failed()) return Status::Failed;
    const bool started = env->CallStaticBooleanMethod(frog, start);
    if (failed()) return Status::Failed;
    return started ? Status::Injected : Status::AlreadyInjected;
}

}

extern "C" __declspec(dllexport) DWORD WINAPI Start(void*) {
    using GetVms = jint(JNICALL*)(JavaVM**, jsize, jsize*);
    const HMODULE jvm = GetModuleHandleW(L"jvm.dll");
    const auto getVms = jvm ? reinterpret_cast<GetVms>(
        reinterpret_cast<void*>(GetProcAddress(jvm, "JNI_GetCreatedJavaVMs"))) : nullptr;

    JavaVM* vm = nullptr;
    jsize count = 0;
    JNIEnv* env = nullptr;
    if (!getVms || getVms(&vm, 1, &count) != JNI_OK || !count ||
        vm->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) != JNI_OK) {
        return DWORD(Status::Failed);
    }

    const jobject loader = GameLoader(vm);
    const Status status = loader ? Load(env, loader) : Status::Failed;
    vm->DetachCurrentThread();
    return DWORD(status);
}
