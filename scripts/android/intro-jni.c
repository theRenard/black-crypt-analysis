#include <jni.h>

int render_intro(const char *code, const char *resources, const char *title, const char *credits);

JNIEXPORT jint JNICALL Java_local_blackcrypt_intro_IntroActivity_render(
    JNIEnv *env, jclass type, jstring code, jstring resources, jstring title) {
    (void)type;
    const char *code_path = (*env)->GetStringUTFChars(env, code, 0);
    const char *resources_path = (*env)->GetStringUTFChars(env, resources, 0);
    const char *title_path = (*env)->GetStringUTFChars(env, title, 0);
    int status = 1;
    if (code_path && resources_path && title_path)
        status = render_intro(code_path, resources_path, title_path, 0);
    if (title_path)
        (*env)->ReleaseStringUTFChars(env, title, title_path);
    if (resources_path)
        (*env)->ReleaseStringUTFChars(env, resources, resources_path);
    if (code_path)
        (*env)->ReleaseStringUTFChars(env, code, code_path);
    return status;
}
