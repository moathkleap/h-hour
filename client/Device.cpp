#include "Device.h"
#ifndef __ANDROID__
#include <cstdlib>
#include <filesystem>
#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned long __stdcall GetModuleFileNameW(void*, wchar_t*, unsigned long);  // windows.h and raylib.h do not mix
#endif

// The game may lie in a folder whose name this PC's code page cannot hold, such as an Arabic one on an English Windows.
// So it moves to its own folder by the wide name, and opens everything from there by short names.
bool device::enterOwnFolder() {
#ifdef _WIN32
    wchar_t name[2048];
    const unsigned long n = GetModuleFileNameW(nullptr, name, 2048);
    std::error_code e;
    if (n && n < 2048) std::filesystem::current_path(std::filesystem::path(name, name + n).parent_path(), e);
#else
    std::error_code e;
    if (const std::filesystem::path name = std::filesystem::read_symlink("/proc/self/exe", e); !e) std::filesystem::current_path(name.parent_path(), e);
#endif
    return true;
}
float device::dotsPerInch() { return 96; }
device::Screen device::screen() { return {}; }

#ifdef _WIN32
std::vector<std::string> device::fonts(bool bold) {
    const char* root = std::getenv("WINDIR");
    const std::string dir = std::string(root ? root : "C:/Windows") + "/Fonts/";
    return {dir + (bold ? "segoeuib.ttf" : "segoeui.ttf"), dir + (bold ? "tahomabd.ttf" : "tahoma.ttf"), dir + "arial.ttf"};
}
std::vector<std::string> device::latinFonts(bool) { return {}; }
#else
// Linux, where the tests run: Noto as on phones, else DejaVu, which has both kinds of letters.
std::vector<std::string> device::fonts(bool bold) {
    const std::string dir = "/usr/share/fonts/truetype/", end = bold ? "-Bold.ttf" : "-Regular.ttf";
    return {dir + "noto/NotoNaskhArabicUI" + end, dir + "noto/NotoNaskhArabic" + end, dir + (bold ? "dejavu/DejaVuSans-Bold.ttf" : "dejavu/DejaVuSans.ttf")};
}
std::vector<std::string> device::latinFonts(bool bold) {
    const std::string dir = "/usr/share/fonts/truetype/";
    return {dir + (bold ? "noto/NotoSans-Bold.ttf" : "noto/NotoSans-Regular.ttf"), dir + (bold ? "dejavu/DejaVuSans-Bold.ttf" : "dejavu/DejaVuSans.ttf")};
}
#endif
std::vector<device::Finger> device::takeFingers() { return {}; }
void device::sound(bool) {}
void device::ask(const std::string&, const std::string&, int, bool) {}
bool device::takeAnswer(std::string&) { return false; }
#else
// The phone's own fonts: one for Arabic letters, another for the rest.
std::vector<std::string> device::fonts(bool bold) {
    const std::string dir = "/system/fonts/";
    if (bold) return {dir + "NotoNaskhArabicUI-Bold.ttf", dir + "NotoNaskhArabic-Bold.ttf", dir + "NotoNaskhArabicUI-Regular.ttf", dir + "NotoNaskhArabic-Regular.ttf"};
    return {dir + "NotoNaskhArabicUI-Regular.ttf", dir + "NotoNaskhArabic-Regular.ttf"};
}
std::vector<std::string> device::latinFonts(bool bold) {
    const std::string dir = "/system/fonts/";
    if (bold) return {dir + "Roboto-Bold.ttf", dir + "RobotoStatic-Bold.ttf", dir + "SourceSansPro-Bold.ttf", dir + "DroidSans-Bold.ttf", dir + "RobotoStatic-Regular.ttf", dir + "Roboto-Regular.ttf"};
    return {dir + "RobotoStatic-Regular.ttf", dir + "Roboto-Regular.ttf", dir + "DroidSans.ttf"};
}
#endif
