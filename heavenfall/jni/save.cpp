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
    if (action == "offer" || action == "offer-es") {
        auto q = store.Offer(action=="offer-es");
        return env->NewStringUTF(q.id.empty() ? "" : (q.id+"\n"+q.message+"\n"+q.restore+"\n"+q.keep).c_str());
    }
    if (action == "status" || action == "status-es") return env->NewStringUTF(store.Status(action=="status-es").c_str());
    if (action == "region" && store.Again()) return env->NewStringUTF("again");
    if (action == "sound") return store.Sound() ? nullptr : env->NewStringUTF("damaged");
    if (action == "export") {
        // The live save's own checked copy: the last one again when nothing changed.
        auto copy = store.Take([]{return true;});
        saves::Require(saves::fs::exists(copy/"sdmc"));
        auto name = copy.u16string();
        return env->NewString(reinterpret_cast<const jchar*>(name.data()),name.size());
    }
    if (action == "restore" || action == "keep") store.Answer(path(extra).filename().string(),action=="restore");
    else if (action == "done") store.Done();
    else if (action == "copy") store.Restore(path(extra));
    else store.Begin(action.string(),path(extra));
    return nullptr;
} catch (const std::exception& e) {
    env->ThrowNew(env->FindClass("java/io/IOException"),e.what());
    return nullptr;
}
