#include "tick.h"
#include <jvmti.h>
#include <cstring>

namespace {

jclass gTarget = nullptr;
jclass gHook = nullptr;
jmethodID gTransform = nullptr;

void JNICALL OnLoad(jvmtiEnv* jvmti, JNIEnv* env, jclass redefined, jobject, const char*, jobject,
                    jint length, const unsigned char* data, jint* newLength, unsigned char** newData) {
    if (!redefined || !env->IsSameObject(redefined, gTarget)) return;
    jbyteArray input = env->NewByteArray(length);
    env->SetByteArrayRegion(input, 0, length, reinterpret_cast<const jbyte*>(data));
    auto output = static_cast<jbyteArray>(env->CallStaticObjectMethod(gHook, gTransform, input));
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return;
    }
    const jint size = env->GetArrayLength(output);
    if (jvmti->Allocate(size, newData) != JVMTI_ERROR_NONE) return;
    env->GetByteArrayRegion(output, 0, size, reinterpret_cast<jbyte*>(*newData));
    *newLength = size;
}

jboolean JNICALL Retransform(JNIEnv* env, jclass hook, jclass target) {
    JavaVM* vm = nullptr;
    jvmtiEnv* jvmti = nullptr;
    if (env->GetJavaVM(&vm) != JNI_OK || vm->GetEnv(reinterpret_cast<void**>(&jvmti), JVMTI_VERSION_1_2) != JNI_OK) return JNI_FALSE;

    gTarget = static_cast<jclass>(env->NewGlobalRef(target));
    gHook = static_cast<jclass>(env->NewGlobalRef(hook));
    gTransform = env->GetStaticMethodID(hook, "transform", "([B)[B");

    jvmtiCapabilities capabilities = {};
    capabilities.can_retransform_classes = 1;
    jvmtiEventCallbacks callbacks = {};
    callbacks.ClassFileLoadHook = OnLoad;
    if (!gTransform || jvmti->AddCapabilities(&capabilities) != JVMTI_ERROR_NONE ||
        jvmti->SetEventCallbacks(&callbacks, sizeof(callbacks)) != JVMTI_ERROR_NONE) return JNI_FALSE;

    jvmti->SetEventNotificationMode(JVMTI_ENABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
    const jvmtiError error = jvmti->RetransformClasses(1, &gTarget);
    jvmti->SetEventNotificationMode(JVMTI_DISABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
    return error == JVMTI_ERROR_NONE;
}

}

bool RegisterTick(JNIEnv* env, jclass type) {
    const JNINativeMethod method = {const_cast<char*>("retransform"), const_cast<char*>("(Ljava/lang/Class;)Z"),
                                    reinterpret_cast<void*>(Retransform)};
    return env->RegisterNatives(type, &method, 1) == JNI_OK;
}
