// mcdx9_native.cpp
// mcdx9 的 Direct3D 9 原生层
//
// 包含两部分：
//   阶段 A —— 在 Minecraft 的 GLFW 窗口上创建 HAL 设备，Clear 成品红再 Present。
//              屏幕上出现纯品红就说明链路通了。
//   阶段 B —— 离屏渲染目标 + 读回（GetRenderTargetData -> LockRect），
//              把像素交给 Java 侧用 glTexSubImage2D 上传成 GL 纹理。
//
// 编译（MSYS2 mingw64，必须带 JDK 的 include 目录）：
//   g++ -O2 -shared -o mcdx9_native.dll mcdx9_native.cpp ^
//       -I"D:/dev/jdk17/include" -I"D:/dev/jdk17/include/win32" ^
//       -ld3d9 -lgdi32 -luser32 -static-libgcc -static-libstdc++
//
// 运行时不需要额外的 DLL 依赖（gcc / libstdc++ 已静态链接）。
// 日志写在 %TEMP%\mcdx9_native.log

#include <jni.h>
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include <cstring>

// ---------------------------------------------------------------
// 全局状态
// ---------------------------------------------------------------

static IDirect3D9*       g_d3d  = nullptr;
static IDirect3DDevice9* g_dev  = nullptr;
static HWND              g_hwnd = nullptr;
static int               g_presentCount = 0;
static char              g_logPath[MAX_PATH] = {0};

// 阶段 B：离屏资源
static IDirect3DTexture9* g_rtTex  = nullptr;
static IDirect3DSurface9* g_rtSurf = nullptr;
static IDirect3DSurface9* g_sysSurf = nullptr;
static int                g_ow = 0;
static int                g_oh = 0;

// ---------------------------------------------------------------
// 日志
// ---------------------------------------------------------------

static void logLine(const char* fmt, ...) {
    if (g_logPath[0] == 0) {
        char tmp[MAX_PATH];
        DWORD n = GetTempPathA(MAX_PATH, tmp);
        if (n > 0) {
            snprintf(g_logPath, MAX_PATH, "%smcdx9_native.log", tmp);
        } else {
            snprintf(g_logPath, MAX_PATH, "mcdx9_native.log");
        }
    }
    FILE* f = fopen(g_logPath, "a");
    if (!f) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

// ---------------------------------------------------------------
// 内部工具
// ---------------------------------------------------------------

static void releaseOffscreen() {
    if (g_sysSurf) { g_sysSurf->Release(); g_sysSurf = nullptr; }
    if (g_rtSurf)  { g_rtSurf->Release();  g_rtSurf  = nullptr; }
    if (g_rtTex)   { g_rtTex->Release();   g_rtTex   = nullptr; }
    g_ow = g_oh = 0;
}

// 顶点：屏幕空间坐标（已变换）+ 颜色，配合固定管线画三角形
struct ScreenVertex {
    float x, y, z, rhw;
    DWORD color;
};
#define D3DFVF_SCREENVERTEX (D3DFVF_XYZRHW | D3DFVF_DIFFUSE)

// ---------------------------------------------------------------
// 阶段 A：设备创建 / 清屏 Present
// ---------------------------------------------------------------

extern "C" JNIEXPORT jint JNICALL
Java_com_mcdx9_nativebridge_D3D9Native_nInit(
        JNIEnv* /*env*/, jclass /*cls*/, jlong hwnd, jint width, jint height) {

    g_hwnd = (HWND)(intptr_t)hwnd;
    logLine("[init] hwnd=0x%p size=%dx%d", (void*)g_hwnd, (int)width, (int)height);

    if (g_dev != nullptr) {
        logLine("[init] device already exists, reuse");
        return 0;
    }
    if (g_hwnd == nullptr || !IsWindow(g_hwnd)) {
        logLine("[init] FAIL: invalid hwnd");
        return -1;
    }
    if (width <= 0 || height <= 0) {
        logLine("[init] FAIL: bad size");
        return -2;
    }

    g_d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (g_d3d == nullptr) {
        logLine("[init] FAIL: Direct3DCreate9 returned null (d3d9.dll missing?)");
        return -3;
    }
    logLine("[init] Direct3DCreate9 ok");

    D3DPRESENT_PARAMETERS pp;
    ZeroMemory(&pp, sizeof(pp));
    pp.Windowed                   = TRUE;
    pp.SwapEffect                 = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow              = g_hwnd;
    pp.BackBufferWidth            = (UINT)width;
    pp.BackBufferHeight           = (UINT)height;
    pp.BackBufferFormat           = D3DFMT_X8R8G8B8;
    pp.BackBufferCount            = 1;
    pp.MultiSampleType            = D3DMULTISAMPLE_NONE;
    pp.MultiSampleQuality         = 0;
    pp.EnableAutoDepthStencil     = FALSE;
    pp.Flags                      = 0;
    pp.FullScreen_RefreshRateInHz = 0;
    pp.PresentationInterval       = D3DPRESENT_INTERVAL_IMMEDIATE;

    // FPU_PRESERVE 必须加：JVM 用 SSE 做浮点，不设这个会污染 JVM 的浮点精度
    DWORD flags = D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE;

    HRESULT hr = g_d3d->CreateDevice(
            D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, g_hwnd, flags, &pp, &g_dev);
    if (FAILED(hr)) {
        logLine("[init] CreateDevice(HAL) FAILED hr=0x%08X", (unsigned)hr);
        g_d3d->Release();
        g_d3d = nullptr;
        return (jint)hr;
    }
    logLine("[init] CreateDevice(HAL) ok");

    D3DADAPTER_IDENTIFIER9 id;
    if (SUCCEEDED(g_d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id))) {
        logLine("[init] adapter: %s | driver %u.%u.%u.%u",
                id.Description,
                (unsigned)HIWORD(id.DriverVersion.HighPart),
                (unsigned)LOWORD(id.DriverVersion.HighPart),
                (unsigned)HIWORD(id.DriverVersion.LowPart),
                (unsigned)LOWORD(id.DriverVersion.LowPart));
    }

    D3DCAPS9 caps;
    if (SUCCEEDED(g_dev->GetDeviceCaps(&caps))) {
        logLine("[init] caps: vs=%u.%u ps=%u.%u maxtn=%ux%u",
                (unsigned)D3DSHADER_VERSION_MAJOR(caps.VertexShaderVersion),
                (unsigned)D3DSHADER_VERSION_MINOR(caps.VertexShaderVersion),
                (unsigned)D3DSHADER_VERSION_MAJOR(caps.PixelShaderVersion),
                (unsigned)D3DSHADER_VERSION_MINOR(caps.PixelShaderVersion),
                caps.MaxTextureWidth, caps.MaxTextureHeight);
    }

    return 0;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_mcdx9_nativebridge_D3D9Native_nPresent(JNIEnv* /*env*/, jclass /*cls*/) {
    if (g_dev == nullptr) {
        return -1;
    }

    // 阶段 A 只清屏。品红色在 Minecraft 的配色里不可能出现，
    // 一眼就能确认是谁画的，不会和"游戏卡住了"混淆。
    HRESULT hr = g_dev->Clear(0, nullptr, D3DCLEAR_TARGET,
                              D3DCOLOR_XRGB(255, 0, 255), 1.0f, 0);
    if (FAILED(hr)) {
        if (g_presentCount < 3) {
            logLine("[present] Clear FAILED hr=0x%08X", (unsigned)hr);
        }
        return (jint)hr;
    }

    hr = g_dev->Present(nullptr, nullptr, g_hwnd, nullptr);

    if (g_presentCount < 3) {
        logLine("[present] #%d hr=0x%08X", g_presentCount, (unsigned)hr);
    }
    g_presentCount++;

    if (hr == D3DERR_DEVICELOST) {
        logLine("[present] DEVICELOST - the device needs Reset (not handled in 0.3.0)");
    }

    return (jint)hr;
}

// ---------------------------------------------------------------
// 阶段 B：离屏渲染目标 + 读回
// ---------------------------------------------------------------

extern "C" JNIEXPORT jint JNICALL
Java_com_mcdx9_nativebridge_D3D9Native_nCreateOffscreen(
        JNIEnv* /*env*/, jclass /*cls*/, jint width, jint height) {

    if (g_dev == nullptr) {
        logLine("[offscreen] FAIL: device not ready");
        return -1;
    }
    if (width <= 0 || height <= 0) {
        logLine("[offscreen] FAIL: bad size %dx%d", (int)width, (int)height);
        return -2;
    }

    releaseOffscreen();

    HRESULT hr = g_dev->CreateTexture(
            (UINT)width, (UINT)height, 1, D3DUSAGE_RENDERTARGET,
            D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_rtTex, nullptr);
    if (FAILED(hr)) {
        logLine("[offscreen] CreateTexture FAILED hr=0x%08X", (unsigned)hr);
        releaseOffscreen();
        return (jint)hr;
    }

    hr = g_rtTex->GetSurfaceLevel(0, &g_rtSurf);
    if (FAILED(hr)) {
        logLine("[offscreen] GetSurfaceLevel FAILED hr=0x%08X", (unsigned)hr);
        releaseOffscreen();
        return (jint)hr;
    }

    hr = g_dev->CreateOffscreenPlainSurface(
            (UINT)width, (UINT)height, D3DFMT_A8R8G8B8,
            D3DPOOL_SYSTEMMEM, &g_sysSurf, nullptr);
    if (FAILED(hr)) {
        logLine("[offscreen] CreateOffscreenPlainSurface FAILED hr=0x%08X", (unsigned)hr);
        releaseOffscreen();
        return (jint)hr;
    }

    g_ow = (int)width;
    g_oh = (int)height;
    logLine("[offscreen] created %dx%d RGBA render target", g_ow, g_oh);
    return 0;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_mcdx9_nativebridge_D3D9Native_nRenderOffscreen(JNIEnv* /*env*/, jclass /*cls*/) {
    if (g_dev == nullptr || g_rtSurf == nullptr) {
        return -1;
    }

    HRESULT hr = g_dev->SetRenderTarget(0, g_rtSurf);
    if (FAILED(hr)) {
        logLine("[offscreen] SetRenderTarget FAILED hr=0x%08X", (unsigned)hr);
        return (jint)hr;
    }

    g_dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(10, 16, 32), 1.0f, 0);

    hr = g_dev->BeginScene();
    if (FAILED(hr)) {
        logLine("[offscreen] BeginScene FAILED hr=0x%08X", (unsigned)hr);
        g_dev->SetRenderTarget(0, nullptr);
        return (jint)hr;
    }

    // 阶段 B 的内容：画一个固定管线的三角形，验证顶点处理链路。
    // 之后替换成真正的 SkyRenderer / TerrainRenderer。
    ScreenVertex tri[3];
    float w = (float)g_ow;
    float h = (float)g_oh;

    tri[0].x = w * 0.5f; tri[0].y = h * 0.15f; tri[0].z = 0.0f; tri[0].rhw = 1.0f;
    tri[0].color = D3DCOLOR_XRGB(80, 220, 255);

    tri[1].x = w * 0.85f; tri[1].y = h * 0.85f; tri[1].z = 0.0f; tri[1].rhw = 1.0f;
    tri[1].color = D3DCOLOR_XRGB(80, 120, 255);

    tri[2].x = w * 0.15f; tri[2].y = h * 0.85f; tri[2].z = 0.0f; tri[2].rhw = 1.0f;
    tri[2].color = D3DCOLOR_XRGB(160, 80, 255);

    g_dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    g_dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    g_dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    g_dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    g_dev->SetFVF(D3DFVF_SCREENVERTEX);

    hr = g_dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, tri, sizeof(ScreenVertex));

    g_dev->EndScene();
    g_dev->SetRenderTarget(0, nullptr);

    return SUCCEEDED(hr) ? 0 : (jint)hr;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_mcdx9_nativebridge_D3D9Native_nReadback(
        JNIEnv* env, jclass /*cls*/, jobject outBuf) {

    if (g_dev == nullptr || g_rtSurf == nullptr || g_sysSurf == nullptr) {
        return -1;
    }

    void* dst = env->GetDirectBufferAddress(outBuf);
    if (dst == nullptr) {
        logLine("[offscreen] readback FAIL: buffer is not direct");
        return -2;
    }
    jlong cap = env->GetDirectBufferCapacity(outBuf);
    jlong need = (jlong)g_ow * g_oh * 4;
    if (cap < need) {
        logLine("[offscreen] readback FAIL: buffer too small %lld < %lld",
                (long long)cap, (long long)need);
        return -3;
    }

    HRESULT hr = g_dev->GetRenderTargetData(g_rtSurf, g_sysSurf);
    if (FAILED(hr)) {
        logLine("[offscreen] GetRenderTargetData FAILED hr=0x%08X", (unsigned)hr);
        return (jint)hr;
    }

    D3DLOCKED_RECT lr;
    hr = g_sysSurf->LockRect(&lr, nullptr, D3DLOCK_READONLY);
    if (FAILED(hr)) {
        logLine("[offscreen] LockRect FAILED hr=0x%08X", (unsigned)hr);
        return (jint)hr;
    }

    // 关键：pitch 不一定等于 width*4，D3D9 会按 4 字节或更大对齐。
    // 直接 memcpy 一整块会得到斜着错位的花屏，看起来像"DX 渲染坏了"，其实是拷贝写错了。
    const int rowBytes = g_ow * 4;
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)lr.pBits;
    for (int y = 0; y < g_oh; y++) {
        memcpy(d + (size_t)y * rowBytes, s + (size_t)y * lr.Pitch, (size_t)rowBytes);
    }

    g_sysSurf->UnlockRect();
    return 0;
}

extern "C" JNIEXPORT void JNICALL
Java_com_mcdx9_nativebridge_D3D9Native_nDestroyOffscreen(JNIEnv* /*env*/, jclass /*cls*/) {
    releaseOffscreen();
    logLine("[offscreen] released");
}

// ---------------------------------------------------------------
// 清理
// ---------------------------------------------------------------

extern "C" JNIEXPORT void JNICALL
Java_com_mcdx9_nativebridge_D3D9Native_nShutdown(JNIEnv* /*env*/, jclass /*cls*/) {
    releaseOffscreen();
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
    if (g_d3d) { g_d3d->Release(); g_d3d = nullptr; }
    logLine("[shutdown] released, total present = %d", g_presentCount);
}

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        logLine("=== mcdx9_native loaded ===");
    }
    return TRUE;
}