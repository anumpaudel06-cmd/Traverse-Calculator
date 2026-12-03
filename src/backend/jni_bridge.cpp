#ifdef __ANDROID__
#include <jni.h>
#include "BackendRpc.h"
#include <string>

extern "C" JNIEXPORT jstring JNICALL
Java_com_traversecalculator_app_BackendBridge_nativeCall(
    JNIEnv* env,
    jclass /*clazz*/,
    jstring reqJson,
    jstring dataDir
) {
    const char* reqPtr = env->GetStringUTFChars(reqJson, nullptr);
    const char* dirPtr = env->GetStringUTFChars(dataDir, nullptr);
    std::string reqStr = reqPtr ? reqPtr : "{}";
    std::string dirStr = dirPtr ? dirPtr : ".";
    if (reqPtr) env->ReleaseStringUTFChars(reqJson, reqPtr);
    if (dirPtr) env->ReleaseStringUTFChars(dataDir, dirPtr);

    std::string resp = traverse::handleBackendRequest(reqStr, dirStr);
    return env->NewStringUTF(resp.c_str());
}
#endif
