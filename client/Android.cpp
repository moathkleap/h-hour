// What only the phone needs: the game's files unpacked from the app, its own folder, and the size of the screen in the hand.
#ifdef __ANDROID__
#include <android/asset_manager.h>
#include <android/configuration.h>
#include <android/input.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <sstream>
#include <string>
#include <thread>
#include "Device.h"
#include "Text.h"
#include "raylib.h"

extern "C" {
struct android_app* GetAndroidApp(void);     // raylib
void deviceSound(bool on);                   // added to raylib by android/raylib.patch.py
void deviceTouch(const AInputEvent* event);  // called by raylib, as told there
}

namespace {
std::string asset(AAssetManager* m, const std::string& name, bool& ok) {
    std::string s;
    AAsset* a = AAssetManager_open(m, name.c_str(), AASSET_MODE_BUFFER);
    ok = a != nullptr;
    if (!a) return s;
    s.resize(static_cast<size_t>(AAsset_getLength64(a)));
    size_t got = 0;
    while (got < s.size()) {
        const int n = AAsset_read(a, s.data() + got, s.size() - got);
        if (n <= 0) break;
        got += static_cast<size_t>(n);
    }
    ok = got == s.size();
    AAsset_close(a);
    return s;
}

std::string readWhole(const std::string& path) {
    std::string s;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        char part[4096];
        for (size_t n; (n = std::fread(part, 1, sizeof part, f)) > 0;) s.append(part, n);
        std::fclose(f);
    }
    return s;
}

std::vector<device::Finger> fingers;

// The window's Java side (android/java/.../GameActivity.java), for this thread.
JNIEnv* java() {
    static JNIEnv* env = [] {
        JNIEnv* e = nullptr;
        GetAndroidApp()->activity->vm->AttachCurrentThread(&e, nullptr);
        return e;
    }();
    return env;
}
jmethodID method(const char* name, const char* signature) {
    JNIEnv* e = java();
    const jclass c = e->GetObjectClass(GetAndroidApp()->activity->clazz);
    const jmethodID m = e->GetMethodID(c, name, signature);
    e->DeleteLocalRef(c);
    return m;
}
// Java's own UTF-16, because its short way takes only "modified" UTF-8.
jstring toJava(const std::string& s) {
    std::vector<jchar> out;
    for (size_t i = 0; i < s.size();) {
        const auto b = [&](size_t k) { return k < s.size() ? static_cast<unsigned>(static_cast<unsigned char>(s[k])) : 0x80u; };
        const unsigned c = b(i);
        unsigned v = c;
        size_t n = 1;
        if (c >= 0xF0) { v = (c & 7) << 18 | (b(i + 1) & 63) << 12 | (b(i + 2) & 63) << 6 | (b(i + 3) & 63); n = 4; }
        else if (c >= 0xE0) { v = (c & 15) << 12 | (b(i + 1) & 63) << 6 | (b(i + 2) & 63); n = 3; }
        else if (c >= 0xC0) { v = (c & 31) << 6 | (b(i + 1) & 63); n = 2; }
        if (v >= 0x10000) { out.push_back(static_cast<jchar>(0xD800 + ((v - 0x10000) >> 10))); out.push_back(static_cast<jchar>(0xDC00 + ((v - 0x10000) & 0x3FF))); }
        else out.push_back(static_cast<jchar>(v));
        i += n;
    }
    return java()->NewString(out.data(), static_cast<jsize>(out.size()));
}
std::string fromJava(jstring s) {
    JNIEnv* e = java();
    const jsize n = e->GetStringLength(s);
    const jchar* in = e->GetStringChars(s, nullptr);
    std::string out;
    for (jsize i = 0; i < n; ++i) {
        unsigned v = in[i];
        if (v >= 0xD800 && v < 0xDC00 && i + 1 < n && in[i + 1] >= 0xDC00 && in[i + 1] < 0xE000) v = 0x10000 + ((v - 0xD800) << 10) + (in[++i] - 0xDC00u);
        else if (v >= 0xD800 && v < 0xE000) continue;  // half a letter
        if (v < 0x80) out += static_cast<char>(v);
        else if (v < 0x800) { out += static_cast<char>(0xC0 | v >> 6); out += static_cast<char>(0x80 | (v & 63)); }
        else if (v < 0x10000) { out += static_cast<char>(0xE0 | v >> 12); out += static_cast<char>(0x80 | (v >> 6 & 63)); out += static_cast<char>(0x80 | (v & 63)); }
        else { out += static_cast<char>(0xF0 | v >> 18); out += static_cast<char>(0x80 | (v >> 12 & 63)); out += static_cast<char>(0x80 | (v >> 6 & 63)); out += static_cast<char>(0x80 | (v & 63)); }
    }
    e->ReleaseStringChars(s, in);
    return out;
}
}  // namespace

void deviceTouch(const AInputEvent* event) {
    using F = device::Finger;
    const int action = AMotionEvent_getAction(event), what = action & AMOTION_EVENT_ACTION_MASK;
    static const device::Screen whole = device::screen();
    const float k = whole.height > 0 ? static_cast<float>(GetScreenHeight()) / static_cast<float>(whole.height) : 1;  // the picture may have fewer pixels than the screen
    const auto put = [&](F::Phase p, size_t i) { fingers.push_back({p, AMotionEvent_getPointerId(event, i), AMotionEvent_getX(event, i) * k, AMotionEvent_getY(event, i) * k}); };
    const size_t which = static_cast<size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    if (what == AMOTION_EVENT_ACTION_DOWN || what == AMOTION_EVENT_ACTION_POINTER_DOWN) put(F::Down, which);
    else if (what == AMOTION_EVENT_ACTION_UP || what == AMOTION_EVENT_ACTION_POINTER_UP) put(F::Up, which);
    else if (what == AMOTION_EVENT_ACTION_MOVE) for (size_t i = 0; i < AMotionEvent_getPointerCount(event); ++i) put(F::Move, i);
    else if (what == AMOTION_EVENT_ACTION_CANCEL) put(F::Cancel, 0);
}

std::vector<device::Finger> device::takeFingers() {
    std::vector<Finger> out;
    out.swap(fingers);
    return out;
}

void device::sound(bool on) { deviceSound(on); }

device::Screen device::screen() {
    JNIEnv* e = java();
    static const jmethodID m = method("look", "()[I");
    const auto a = static_cast<jintArray>(e->CallObjectMethod(GetAndroidApp()->activity->clazz, m));
    if (!a) return {};
    jint v[4] = {};
    e->GetIntArrayRegion(a, 0, 4, v);
    e->DeleteLocalRef(a);
    return {v[0], v[1], static_cast<float>(v[2]), static_cast<float>(v[3])};
}

void device::ask(const std::string& title, const std::string& value, int letters, bool plain) {
    JNIEnv* e = java();
    const jstring t = toJava(title), v = toJava(value), yes = toJava(text::pick("تم", "Done")), no = toJava(text::pick("إلغاء", "Cancel"));
    e->CallVoidMethod(GetAndroidApp()->activity->clazz, method("ask", "(Ljava/lang/String;Ljava/lang/String;IZLjava/lang/String;Ljava/lang/String;)V"), t, v, static_cast<jint>(letters), static_cast<jboolean>(plain), yes, no);
    for (const jstring s : {t, v, yes, no}) e->DeleteLocalRef(s);
}

bool device::takeAnswer(std::string& text) {
    JNIEnv* e = java();
    static const jmethodID m = method("takeAnswer", "()Ljava/lang/String;");
    const auto s = static_cast<jstring>(e->CallObjectMethod(GetAndroidApp()->activity->clazz, m));
    if (!s) return false;
    text = fromJava(s);
    e->DeleteLocalRef(s);
    return true;
}

bool device::enterOwnFolder() {
    android_app* app = GetAndroidApp();
    if (chdir(app->activity->internalDataPath) != 0) return false;
    // What the game prints goes to the system's log.
    int pipes[2];
    if (pipe(pipes) == 0) {
        setvbuf(stdout, nullptr, _IOLBF, 0);
        dup2(pipes[1], 1);
        dup2(pipes[1], 2);
        std::thread([from = pipes[0]] {
            std::string line;
            char c;
            while (read(from, &c, 1) == 1) if (c == '\n') { __android_log_write(ANDROID_LOG_INFO, "H-Hour", line.c_str()); line.clear(); } else line += c;
        }).detach();
    }
    bool ok = false;
    const std::string list = asset(app->activity->assetManager, "files.txt", ok);  // written by android.ps1: a name for this set of files, then their names
    if (!ok) return false;
    if (readWhole("unpacked.txt") == list) return true;
    std::istringstream in(list);
    std::string name;
    std::getline(in, name);
    while (std::getline(in, name)) {
        for (size_t at = name.find('/'); at != std::string::npos; at = name.find('/', at + 1)) mkdir(name.substr(0, at).c_str(), 0700);
        const std::string content = asset(app->activity->assetManager, name, ok);
        FILE* f = ok ? std::fopen(name.c_str(), "wb") : nullptr;
        if (!f) return false;
        ok = std::fwrite(content.data(), 1, content.size(), f) == content.size();
        if (std::fclose(f) != 0 || !ok) return false;
    }
    FILE* f = std::fopen("unpacked.txt", "wb");  // last, so that an interrupted start begins again
    if (!f) return false;
    std::fwrite(list.data(), 1, list.size(), f);
    return std::fclose(f) == 0;
}

float device::dotsPerInch() {
    const int d = AConfiguration_getDensity(GetAndroidApp()->config);
    return d > 0 && d < 2000 ? static_cast<float>(d) : 420;
}
#endif
