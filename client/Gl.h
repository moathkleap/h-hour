// The few OpenGL calls that raylib does not offer. They are asked for by name, the same way on a computer and on a phone.
#pragma once
#include <type_traits>

#ifdef __ANDROID__
#include <EGL/egl.h>
#define GC_CALL
#else
extern "C" void* glfwGetProcAddress(const char* name);  // GLFW is part of raylib
#ifdef _WIN32
#define GC_CALL __stdcall
#else
#define GC_CALL
#endif
#endif

namespace gl {
inline void* find(const char* name) {
#ifdef __ANDROID__
    return reinterpret_cast<void*>(eglGetProcAddress(name));
#else
    return glfwGetProcAddress(name);
#endif
}

struct Api {
    void(GC_CALL* genTextures)(int, unsigned*);
    void(GC_CALL* deleteTextures)(int, const unsigned*);
    void(GC_CALL* bindTexture)(unsigned, unsigned);
    void(GC_CALL* activeTexture)(unsigned);
    void(GC_CALL* texImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*);
    void(GC_CALL* texImage3D)(unsigned, int, int, int, int, int, int, unsigned, unsigned, const void*);
    void(GC_CALL* texParameteri)(unsigned, unsigned, int);
    void(GC_CALL* texParameterf)(unsigned, unsigned, float);
    void(GC_CALL* generateMipmap)(unsigned);
    void(GC_CALL* genFramebuffers)(int, unsigned*);
    void(GC_CALL* deleteFramebuffers)(int, const unsigned*);
    void(GC_CALL* bindFramebuffer)(unsigned, unsigned);
    void(GC_CALL* framebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int);
    unsigned(GC_CALL* checkFramebufferStatus)(unsigned);
    void(GC_CALL* manySamples)(unsigned, int, unsigned, int, int, unsigned char);  // a texture with several samples for each point
    void(GC_CALL* blitFramebuffer)(int, int, int, int, int, int, int, int, unsigned, unsigned);
    void(GC_CALL* genRenderbuffers)(int, unsigned*);
    void(GC_CALL* deleteRenderbuffers)(int, const unsigned*);
    void(GC_CALL* bindRenderbuffer)(unsigned, unsigned);
    void(GC_CALL* renderbufferStorageMultisample)(unsigned, int, unsigned, int, int);
    void(GC_CALL* framebufferRenderbuffer)(unsigned, unsigned, unsigned, unsigned);
    bool whole = false;  // every one of them is there
};

inline const Api& api() {  // needs an open window
    static const Api a = [] {
        Api x{};
        x.whole = true;
        const auto get = [&](auto& f, const char* name) {
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(find(name));
            x.whole = x.whole && f;
        };
        get(x.genTextures, "glGenTextures");
        get(x.deleteTextures, "glDeleteTextures");
        get(x.bindTexture, "glBindTexture");
        get(x.activeTexture, "glActiveTexture");
        get(x.texImage2D, "glTexImage2D");
        get(x.texImage3D, "glTexImage3D");
        get(x.texParameteri, "glTexParameteri");
        get(x.texParameterf, "glTexParameterf");
        get(x.generateMipmap, "glGenerateMipmap");
        get(x.genFramebuffers, "glGenFramebuffers");
        get(x.deleteFramebuffers, "glDeleteFramebuffers");
        get(x.bindFramebuffer, "glBindFramebuffer");
        get(x.framebufferTexture2D, "glFramebufferTexture2D");
        get(x.checkFramebufferStatus, "glCheckFramebufferStatus");
#ifdef __ANDROID__
        get(x.manySamples, "glTexStorage2DMultisample");  // OpenGL ES 3.1
#else
        get(x.manySamples, "glTexImage2DMultisample");
#endif
        get(x.blitFramebuffer, "glBlitFramebuffer");
        get(x.genRenderbuffers, "glGenRenderbuffers");
        get(x.deleteRenderbuffers, "glDeleteRenderbuffers");
        get(x.bindRenderbuffer, "glBindRenderbuffer");
        get(x.renderbufferStorageMultisample, "glRenderbufferStorageMultisample");
        get(x.framebufferRenderbuffer, "glFramebufferRenderbuffer");
        return x;
    }();
    return a;
}

constexpr unsigned kTexture2D = 0x0DE1, kArray = 0x8C1A, kMany = 0x9100, kUnit0 = 0x84C0;
constexpr unsigned kMinFilter = 0x2801, kMagFilter = 0x2800, kWrapS = 0x2802, kWrapT = 0x2803, kAnisotropy = 0x84FE;
constexpr unsigned kNearest = 0x2600, kLinear = 0x2601, kTrilinear = 0x2703, kClamp = 0x812F, kRepeat = 0x2901;
constexpr unsigned kFramebuffer = 0x8D40, kRead = 0x8CA8, kDraw = 0x8CA9, kRenderbuffer = 0x8D41, kColour0 = 0x8CE0, kDepthPoint = 0x8D00, kComplete = 0x8CD5;
constexpr unsigned kColourBit = 0x4000, kDepthBit = 0x100;
constexpr unsigned kByte = 0x1401, kUint = 0x1405, kFloat = 0x1406, kRed = 0x1903, kRgb = 0x1907, kRgba = 0x1908, kDepth = 0x1902;
constexpr unsigned kR8 = 0x8229, kR32F = 0x822E, kRgba8 = 0x8058, kR11G11B10F = 0x8C3A, kDepth24 = 0x81A6;
}  // namespace gl
