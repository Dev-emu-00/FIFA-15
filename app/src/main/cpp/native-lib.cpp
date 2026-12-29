#include <jni.h>

extern "C"
JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_stringFromJNI(
    JNIEnv* env,
    jobject
) {
    const char* message =
        "FIFA 15 Android ARM64\n"
        "Native C++ engine initialized";

    return env->NewStringUTF(message);
}
