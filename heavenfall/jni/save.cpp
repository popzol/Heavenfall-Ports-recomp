#include <jni.h>
#include "../save_snapshots.h"

extern "C" JNIEXPORT jstring JNICALL Java_com_mh4u_port_Snapshots_run(
        JNIEnv* env, jclass, jstring op, jstring root, jstring home, jstring extra) try {
    auto path = [&](jstring s) {
        std::u16string value(s ? env->GetStringLength(s) : 0, 0);
        if (s) env->GetStringRegion(s, 0, value.size(), reinterpret_cast<jchar*>(value.data()));
        return saves::Path(value);
    };
    auto h = path(home), action = path(op);
    saves::Store store(path(root), h/"save_backups", h);
    if (action == "start") return env->NewStringUTF(store.Start().c_str());
    if (action == "export") {
        auto path = store.Take([]{return true;}).u16string();
        return env->NewString(reinterpret_cast<const jchar*>(path.data()),path.size());
    }
    if (action == "done") store.Done();
    else if (action == "copy") store.Restore(path(extra),true);
    else store.Begin(action.string(),path(extra));
    return nullptr;
} catch (const std::exception& e) {
    env->ThrowNew(env->FindClass("java/io/IOException"),e.what());
    return nullptr;
}
