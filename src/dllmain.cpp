#include <windows.h>
#include <d3d9.h>
#include <cstdio>

namespace {
HMODULE g_realD3D9 = nullptr;
using Direct3DCreate9Fn = IDirect3D9*(WINAPI*)(UINT);
Direct3DCreate9Fn g_realDirect3DCreate9 = nullptr;

using EndSceneFn = HRESULT(WINAPI*)(IDirect3DDevice9*);
EndSceneFn g_origEndScene = nullptr;

bool EnsureRealD3D9() {
    if (g_realD3D9) {
        return true;
    }
    char sysDir[MAX_PATH]{};
    UINT len = GetSystemDirectoryA(sysDir, MAX_PATH);
    if (len == 0 || len + 10 >= MAX_PATH) {
        return false;
    }
    lstrcatA(sysDir, "\\d3d9.dll");
    g_realD3D9 = LoadLibraryA(sysDir);
    if (!g_realD3D9) {
        return false;
    }
    g_realDirect3DCreate9 = reinterpret_cast<Direct3DCreate9Fn>(
        GetProcAddress(g_realD3D9, "Direct3DCreate9"));
    return g_realDirect3DCreate9 != nullptr;
}

HRESULT WINAPI HookedEndScene(IDirect3DDevice9* device) {
    // Test overlay: green 24x24 square in top-left corner to verify render hook.
    D3DRECT marker{20, 20, 44, 44};
    device->Clear(1, &marker, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 255, 128), 0.0f, 0);
    return g_origEndScene(device);
}

bool InstallEndSceneHook() {
    if (!EnsureRealD3D9()) {
        return false;
    }
    IDirect3D9* d3d = g_realDirect3DCreate9(D3D_SDK_VERSION);
    if (!d3d) {
        return false;
    }

    WNDCLASSA wc{};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "SMBCoopDummyD3D9";
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPEDWINDOW,
                              0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);

    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = hwnd;

    IDirect3DDevice9* dummyDevice = nullptr;
    HRESULT hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
                                   D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dummyDevice);
    if (FAILED(hr) || !dummyDevice) {
        if (hwnd) DestroyWindow(hwnd);
        UnregisterClassA(wc.lpszClassName, wc.hInstance);
        d3d->Release();
        return false;
    }

    void** vtable = *reinterpret_cast<void***>(dummyDevice);
    constexpr size_t kEndSceneIndex = 42;
    DWORD oldProtect = 0;
    if (VirtualProtect(&vtable[kEndSceneIndex], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        g_origEndScene = reinterpret_cast<EndSceneFn>(vtable[kEndSceneIndex]);
        vtable[kEndSceneIndex] = reinterpret_cast<void*>(&HookedEndScene);
        VirtualProtect(&vtable[kEndSceneIndex], sizeof(void*), oldProtect, &oldProtect);
    }

    dummyDevice->Release();
    DestroyWindow(hwnd);
    UnregisterClassA(wc.lpszClassName, wc.hInstance);
    d3d->Release();
    return g_origEndScene != nullptr;
}

DWORD WINAPI InitThread(LPVOID) {
    AllocConsole();
    FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    std::printf("[smb-coop] d3d9.dll proxy loaded!\n");
    if (InstallEndSceneHook()) {
        std::printf("[smb-coop] EndScene hook installed.\n");
    } else {
        std::printf("[smb-coop] Failed to install EndScene hook.\n");
    }
    return 0;
}
} // namespace

extern "C" IDirect3D9* WINAPI ProxyDirect3DCreate9(UINT sdkVersion) {
    if (!EnsureRealD3D9()) {
        return nullptr;
    }
    return g_realDirect3DCreate9(sdkVersion);
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        HANDLE thread = CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
        if (thread) {
            CloseHandle(thread);
        }
    } else if (reason == DLL_PROCESS_DETACH && g_realD3D9) {
        FreeLibrary(g_realD3D9);
        g_realD3D9 = nullptr;
    }
    return TRUE;
}
