#include <jni.h>
#include "llama.h"

extern "C" JNIEXPORT jstring JNICALL
Java_com_mohaned_ai_MainActivity_nativeStatus(JNIEnv *env, jobject /* thiz */) {
    llama_backend_init();
    return env->NewStringUTF("Native engine linked successfully.\nNext: add the local GGUF model.");
}
