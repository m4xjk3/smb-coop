#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
HMODULE g_realD3D9 = nullptr;
using Direct3DCreate9Fn = IDirect3D9*(WINAPI*)(UINT);
Direct3DCreate9Fn g_realDirect3DCreate9 = nullptr;

using EndSceneFn = HRESULT(WINAPI*)(IDirect3DDevice9*);
EndSceneFn g_origEndScene = nullptr;
bool g_hasPeer = false;
float g_peerX = 100.0f;
float g_peerY = 100.0f;

uintptr_t FindBytes(uintptr_t start, size_t size, const void* pattern, size_t len) {
    const auto* base = reinterpret_cast<const unsigned char*>(start);
    const auto* pat = reinterpret_cast<const unsigned char*>(pattern);
    for (size_t i = 0; i + len <= size; ++i) {
        if (std::memcmp(base + i, pat, len) == 0) {
            return start + i;
        }
    }
    return 0;
}

uintptr_t FindRttiVtable(const char* typeName) {
    HMODULE exe = GetModuleHandleA(nullptr);
    if (!exe) return 0;
    auto base = reinterpret_cast<uintptr_t>(exe);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    size_t imgSize = nt->OptionalHeader.SizeOfImage;

    uintptr_t strAddr = FindBytes(base, imgSize, typeName, std::strlen(typeName) + 1);
    if (!strAddr) return 0;
    uintptr_t typeDesc = strAddr - 8; // MSVC x86 TypeDescriptor::name is at +8

    // Scan for RTTICompleteObjectLocator::pTypeDescriptor (at +12)
    for (size_t i = 0; i + 20 <= imgSize; i += 4) {
        auto* p = reinterpret_cast<const DWORD*>(base + i);
        if (p[0] == 0 && p[3] == typeDesc) {
            uintptr_t locator = base + i;
            uintptr_t vtableMinus4 = FindBytes(base, imgSize, &locator, sizeof(locator));
            if (vtableMinus4) {
                return vtableMinus4 + 4;
            }
        }
    }
    return 0;
}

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
    if (g_hasPeer) {
        int px = static_cast<int>(g_peerX);
        int py = static_cast<int>(g_peerY);
        D3DRECT partner{px, py, px + 24, py + 24};
        device->Clear(1, &partner, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 200, 255), 0.0f, 0);
    }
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

char g_logPath[MAX_PATH] = "smb_coop.log";

void InitLogPath(HMODULE hModule) {
    if (GetModuleFileNameA(hModule, g_logPath, MAX_PATH) > 0) {
        char* slash = std::strrchr(g_logPath, '\\');
        if (slash) {
            std::strcpy(slash + 1, "smb_coop.log");
        }
    }
}

void LogLine(const char* fmt, ...) {
    FILE* f = nullptr;
    fopen_s(&f, g_logPath, "a");
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    if (f) {
        va_start(args, fmt);
        std::vfprintf(f, fmt, args);
        va_end(args);
        std::fclose(f);
    }
}

uintptr_t g_vtMeat = 0;
uintptr_t g_vtGMeat = 0;
float g_snap[0x200]{};
bool g_hasSnap = false;

void ScanObjectDiff(const char* label, uintptr_t vtable, float* snap, bool& hasSnap) {
    if (!vtable) {
        LogLine("[smb-coop] No %s vtable.\n", label);
        return;
    }
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    auto addr = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    auto maxAddr = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);

    uintptr_t bestObj = 0;
    MEMORY_BASIC_INFORMATION mbi{};
    while (addr < maxAddr && VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) {
        if (mbi.State == MEM_COMMIT && (mbi.Protect & PAGE_READWRITE) && !(mbi.Protect & PAGE_GUARD)) {
            auto base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
            for (size_t off = 0; off + 0x800 <= mbi.RegionSize; off += 4) {
                if (*reinterpret_cast<const uintptr_t*>(base + off) == vtable) {
                    bestObj = base + off;
                }
            }
        }
        addr = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    }

    if (!bestObj) {
        LogLine("[smb-coop] No %s instance found.\n", label);
        hasSnap = false;
        return;
    }

    if (!hasSnap) {
        for (size_t i = 0; i < 0x200; ++i) {
            snap[i] = *reinterpret_cast<const float*>(bestObj + i * 4);
        }
        hasSnap = true;
        LogLine("[smb-coop] %s snapshot @ 0x%08X.\n", label, static_cast<unsigned>(bestObj));
        return;
    }

    LogLine("[smb-coop] %s diff @ 0x%08X:\n", label, static_cast<unsigned>(bestObj));
    for (size_t i = 1; i < 0x200; ++i) {
        float cur = *reinterpret_cast<const float*>(bestObj + i * 4);
        if (std::isfinite(cur) && std::isfinite(snap[i]) &&
            std::fabs(cur - snap[i]) > 0.05f && std::fabs(cur) < 50000.0f) {
            LogLine("  +0x%03X: %.3f -> %.3f\n", static_cast<unsigned>(i * 4), snap[i], cur);
            snap[i] = cur;
        }
    }
}

float g_snapG[0x200]{};
bool g_hasSnapG = false;

struct FloatCand {
    uintptr_t addr;
    float val;
};
std::vector<FloatCand> g_cands;

void FloatScanReset() {
    g_cands.clear();
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    auto addr = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    auto maxAddr = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    MEMORY_BASIC_INFORMATION mbi{};
    while (addr < maxAddr && VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) {
        if (mbi.State == MEM_COMMIT && (mbi.Protect & PAGE_READWRITE) &&
            !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) && mbi.RegionSize <= 32 * 1024 * 1024) {
            auto base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
            __try {
                for (size_t off = 0; off + 4 <= mbi.RegionSize; off += 4) {
                    float v = *reinterpret_cast<const float*>(base + off);
                    if (std::isfinite(v) && std::fabs(v) > 0.01f && std::fabs(v) < 10000.0f) {
                        g_cands.push_back({base + off, v});
                    }
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
        addr = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    }
    LogLine("[smb-coop] F1: %zu float candidates.\n", g_cands.size());
}

void FloatScanFilter(bool wantIncreased) {
    if (g_cands.empty()) {
        LogLine("[smb-coop] Press F1 first.\n");
        return;
    }
    std::vector<FloatCand> next;
    next.reserve(g_cands.size() / 4 + 1);
    for (const auto& c : g_cands) {
        __try {
            float cur = *reinterpret_cast<const float*>(c.addr);
            if (std::isfinite(cur) && std::fabs(cur) < 10000.0f) {
                if ((wantIncreased && cur > c.val + 0.5f) || (!wantIncreased && cur < c.val - 0.5f)) {
                    next.push_back({c.addr, cur});
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    g_cands.swap(next);
    LogLine("[smb-coop] %s: %zu candidates left.\n",
            wantIncreased ? "F2 (increased)" : "F3 (decreased)", g_cands.size());
    if (g_cands.size() <= 30) {
        for (const auto& c : g_cands) {
            LogLine("  0x%08X = %.3f\n", static_cast<unsigned>(c.addr), c.val);
        }
    }
}
struct SubSnap {
    size_t ptrOff;
    float vals[32];
};
SubSnap g_subSnaps[64]{};
int g_subCount = 0;

bool IsReadablePtr(uintptr_t p) {
    if (p < 0x00400000 || (p & 3) != 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(p), &mbi, sizeof(mbi))) return false;
    return mbi.State == MEM_COMMIT &&
           (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE)) &&
           !(mbi.Protect & PAGE_GUARD) &&
           (p + 0x80 <= reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize);
}

void ScanForMeatBoy(uintptr_t vtable) {
    ScanObjectDiff("DefaultMeatBoy", vtable, g_snap, g_hasSnap);
    ScanObjectDiff("GSuperMeatBoy", g_vtGMeat, g_snapG, g_hasSnapG);

    // Also diff sub-objects pointed to by DefaultMeatBoy (+0x04..+0x200)
    if (!vtable) return;
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    auto addr = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    auto maxAddr = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    uintptr_t bestObj = 0;
    MEMORY_BASIC_INFORMATION mbi{};
    while (addr < maxAddr && VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) {
        if (mbi.State == MEM_COMMIT && (mbi.Protect & PAGE_READWRITE) && !(mbi.Protect & PAGE_GUARD)) {
            auto base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
            for (size_t off = 0; off + 0x200 <= mbi.RegionSize; off += 4) {
                if (*reinterpret_cast<const uintptr_t*>(base + off) == vtable) {
                    bestObj = base + off;
                }
            }
        }
        addr = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    }
    if (!bestObj) return;

    static uintptr_t lastSubObj = 0;
    if (lastSubObj != bestObj) {
        g_subCount = 0;
        lastSubObj = bestObj;
    }

    __try {
        if (g_subCount == 0) {
            for (size_t off = 4; off < 0x200 && g_subCount < 64; off += 4) {
                uintptr_t p = *reinterpret_cast<const uintptr_t*>(bestObj + off);
                if (IsReadablePtr(p)) {
                    g_subSnaps[g_subCount].ptrOff = off;
                    for (int j = 0; j < 32; ++j) {
                        g_subSnaps[g_subCount].vals[j] = *reinterpret_cast<const float*>(p + j * 4);
                    }
                    ++g_subCount;
                }
            }
            LogLine("[smb-coop] Sub-object snapshots saved: %d\n", g_subCount);
        } else {
            LogLine("[smb-coop] Sub-object diffs:\n");
            for (int s = 0; s < g_subCount; ++s) {
                uintptr_t p = *reinterpret_cast<const uintptr_t*>(bestObj + g_subSnaps[s].ptrOff);
                if (!IsReadablePtr(p)) continue;
                for (int j = 0; j < 32; ++j) {
                    float cur = *reinterpret_cast<const float*>(p + j * 4);
                    float old = g_subSnaps[s].vals[j];
                    if (std::isfinite(cur) && std::isfinite(old) &&
                        std::fabs(cur - old) > 0.05f && std::fabs(cur) < 50000.0f) {
                        LogLine("  [+0x%03X]+0x%02X: %.3f -> %.3f\n",
                                static_cast<unsigned>(g_subSnaps[s].ptrOff),
                                static_cast<unsigned>(j * 4), old, cur);
                        g_subSnaps[s].vals[j] = cur;
                    }
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogLine("[smb-coop] Skipped unreadable pointer during scan.\n");
    }
}

SOCKET g_udpSock = INVALID_SOCKET;
sockaddr_in g_peerAddr{};

struct NetPacket {
    uint32_t magic;
    float x;
    float y;
};

void InitUdp() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;
    g_udpSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_udpSock == INVALID_SOCKET) return;

    u_long nonBlocking = 1;
    ioctlsocket(g_udpSock, FIONBIO, &nonBlocking);

    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(27015);
    uint16_t peerPort = 27016;
    if (bind(g_udpSock, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
        local.sin_port = htons(27016);
        peerPort = 27015;
        if (bind(g_udpSock, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
            closesocket(g_udpSock);
            g_udpSock = INVALID_SOCKET;
            return;
        }
    }

    g_peerAddr.sin_family = AF_INET;
    g_peerAddr.sin_port = htons(peerPort);
    inet_pton(AF_INET, "127.0.0.1", &g_peerAddr.sin_addr);
    g_hasPeer = true;
    LogLine("[smb-coop] UDP ready: local=%u peer=127.0.0.1:%u\n",
            ntohs(local.sin_port), peerPort);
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
    g_vtMeat = FindRttiVtable(".?AVDefaultMeatBoy@SMB_1@@");
    g_vtGMeat = FindRttiVtable(".?AVGSuperMeatBoy@SMB_1@@");
    uintptr_t vtGame = FindRttiVtable(".?AVGame@SMB_1@@");
    LogLine("[smb-coop] DefaultMeatBoy vtable: 0x%08X\n", static_cast<unsigned>(g_vtMeat));
    LogLine("[smb-coop] GSuperMeatBoy vtable:  0x%08X\n", static_cast<unsigned>(g_vtGMeat));
    LogLine("[smb-coop] Game vtable:           0x%08X\n", static_cast<unsigned>(vtGame));
    LogLine("[smb-coop] Controls: F1=reset scan, F2=increased (moved right), F3=decreased (moved left).\n");
    InitUdp();

    while (true) {
        if (GetAsyncKeyState(VK_F1) & 1) FloatScanReset();
        if (GetAsyncKeyState(VK_F2) & 1) FloatScanFilter(true);
        if (GetAsyncKeyState(VK_F3) & 1) FloatScanFilter(false);
        if (g_udpSock != INVALID_SOCKET && g_hasPeer) {
            NetPacket pkt{0x534D4243, 120.0f, 120.0f};
            sendto(g_udpSock, reinterpret_cast<const char*>(&pkt), sizeof(pkt), 0,
                   reinterpret_cast<sockaddr*>(&g_peerAddr), sizeof(g_peerAddr));
            NetPacket in{};
            sockaddr_in from{};
            int fromLen = sizeof(from);
            while (recvfrom(g_udpSock, reinterpret_cast<char*>(&in), sizeof(in), 0,
                            reinterpret_cast<sockaddr*>(&from), &fromLen) == sizeof(in)) {
                if (in.magic == 0x534D4243) {
                    g_peerX = in.x;
                    g_peerY = in.y;
                }
            }
        }
        Sleep(16);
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
        InitLogPath(hModule);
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
