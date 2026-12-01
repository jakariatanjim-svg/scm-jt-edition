// ==WindhawkMod==
// @id              special-context-menu-jt
// @name            Special Context Menu + JT Edition
// @description     Show the full Windows 11 and Nilesoft Shell context menu with one right-click.
// @version         1.0.0
// @author          Jakaria Tanjim
// @github          https://github.com/jakariatanjim-svg
// @homepage        https://github.com/jakariatanjim-svg/scm-jt-edition
// @include         explorer.exe
// @architecture    x86-64
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# SCM JT Edition

## Special Context Menu + JT Edition

**One right-click. Everything visible.**

A Windows 11 Explorer enhancement that brings the full context menu forward
without extra clicks or keyboard shortcuts.

### Features

- **Full context menu:** bypasses the Windows 11 modern-menu presenter so the
  classic/extended context menu can be shown directly.
- **Nilesoft Shell support:** automatically simulates Left Shift during an
  Explorer right-click so menu entries configured to require Shift can appear.
- **No extra steps:** no need to choose "Show More Options" or physically hold
  Left Shift.
- **Optional Shift automation:** Automatic Left Shift can be disabled in the
  Windhawk mod settings.

### Requirements

- Windows 11, 64-bit.
- Windhawk.
- Nilesoft Shell for its custom menu entries.

### Settings

- **Automatic Left Shift** — temporarily simulates Left Shift for Explorer
  right-clicks. Enabled by default.

### Notes

Some Windows Explorer hooks use undocumented internal interfaces and may need
updates after major Windows updates. The Explorer tree mini-menu hook is
best-effort; availability can vary between Windows builds.

Project: https://github.com/jakariatanjim-svg/scm-jt-edition
Author: Jakaria Tanjim
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- autoLeftShift: true
  $name: Automatic Left Shift
  $description: Temporarily simulate Left Shift during Explorer right-click to reveal Shift-only Nilesoft Shell items.
*/
// ==/WindhawkModSettings==

#include <windhawk_utils.h>
#include <shlwapi.h>

// ============================================================
// Configuration
// ============================================================

static volatile LONG g_autoLeftShift = TRUE;

void LoadSettings() {
    InterlockedExchange(
        &g_autoLeftShift,
        Wh_GetIntSetting(L"autoLeftShift") != 0
    );
}

// ============================================================
// Windows 11 modern context menu suppression
// ============================================================

using IUnknownQueryService_t =
    HRESULT(WINAPI*)(
        IUnknown* punk,
        REFGUID guidService,
        REFIID riid,
        void** ppvOut
    );

IUnknownQueryService_t g_originalQueryService = nullptr;

constexpr GUID kContextMenuService = {
    0xb306c5b1,
    0xb4f2,
    0x473c,
    {0xb6, 0xff, 0x70, 0x1b, 0x24, 0x6c, 0xe2, 0xd2}
};

constexpr GUID kModernMenuInterface1 = {
    0x706461d1,
    0xac5f,
    0x4730,
    {0xbf, 0xe3, 0xca, 0xc6, 0xca, 0xd5, 0xef, 0x5e}
};

constexpr GUID kModernMenuInterface2 = {
    0x37a472f7,
    0x63cf,
    0x4ccf,
    {0xa8, 0x8b, 0x52, 0x31, 0xa3, 0xc7, 0xd8, 0xb6}
};

HRESULT WINAPI IUnknownQueryServiceHook(
    IUnknown* punk,
    REFGUID guidService,
    REFIID riid,
    void** ppvOut
) {
    if (IsEqualGUID(guidService, kContextMenuService) &&
        (IsEqualGUID(riid, kModernMenuInterface1) ||
         IsEqualGUID(riid, kModernMenuInterface2))) {

        Wh_Log(L"Blocking Windows 11 modern context menu presenter");

        if (ppvOut) {
            *ppvOut = nullptr;
        }

        return E_FAIL;
    }

    return g_originalQueryService(
        punk,
        guidService,
        riid,
        ppvOut
    );
}

// ============================================================
// Windows 11 Explorer tree mini-menu suppression
// ============================================================

using ShouldShowMiniMenu_t =
    bool(WINAPI*)(void* pThis, void* treeItem);

ShouldShowMiniMenu_t g_originalShouldShowMiniMenu = nullptr;

bool WINAPI ShouldShowMiniMenuHook(
    void* pThis,
    void* treeItem
) {
    Wh_Log(L"Blocking Explorer mini context menu");
    return false;
}

void HookExplorerFrameSymbols() {
    HMODULE module = LoadLibraryExW(
        L"explorerframe.dll",
        nullptr,
        LOAD_LIBRARY_SEARCH_SYSTEM32
    );

    if (!module) {
        Wh_Log(L"Unable to load explorerframe.dll");
        return;
    }

    WindhawkUtils::SYMBOL_HOOK hooks[] = {
        {
            {
                LR"(private: bool __cdecl CNscTree::ShouldShowMiniMenu(struct _TREEITEM *))"
            },
            &g_originalShouldShowMiniMenu,
            ShouldShowMiniMenuHook,
            false
        }
    };

    if (!WindhawkUtils::HookSymbols(
            module,
            hooks,
            ARRAYSIZE(hooks)
        )) {
        Wh_Log(L"Explorer mini-menu symbol hook unavailable");
    }
}

// ============================================================
// Automatic Left Shift for Nilesoft Shell
// ============================================================

static constexpr ULONG_PTR kShiftInjectionTag =
    0x4A54434D;

static constexpr UINT kShiftReleaseDelay = 450;
static constexpr UINT kShiftFailsafeDelay = 10000;

HHOOK g_mouseHook = nullptr;

HANDLE g_hookThread = nullptr;
HANDLE g_hookReadyEvent = nullptr;
HANDLE g_hookStopEvent = nullptr;

volatile LONG g_hookInstallSucceeded = FALSE;

bool g_syntheticShiftDown = false;
bool g_currentClickUsesSyntheticShift = false;

UINT_PTR g_shiftReleaseTimer = 0;

// ------------------------------------------------------------
// Check whether the right-click target belongs to this
// Explorer process.
// ------------------------------------------------------------

bool IsExplorerWindowAt(POINT point) {
    HWND hwnd = WindowFromPoint(point);

    while (hwnd) {
        DWORD processId = 0;

        GetWindowThreadProcessId(
            hwnd,
            &processId
        );

        if (processId == GetCurrentProcessId()) {
            return true;
        }

        hwnd = GetParent(hwnd);
    }

    return false;
}

// ------------------------------------------------------------
// Check physical Shift state.
// ------------------------------------------------------------

bool IsPhysicalShiftDown() {
    return
        (GetAsyncKeyState(VK_LSHIFT) & 0x8000) ||
        (GetAsyncKeyState(VK_RSHIFT) & 0x8000);
}

// ------------------------------------------------------------
// Send synthetic Left Shift key down.
// ------------------------------------------------------------

void PressSyntheticShift() {
    if (g_syntheticShiftDown) {
        return;
    }

    INPUT input = {};

    input.type = INPUT_KEYBOARD;
    input.ki.wVk = VK_LSHIFT;
    input.ki.dwExtraInfo = kShiftInjectionTag;

    if (SendInput(1, &input, sizeof(input)) == 1) {
        g_syntheticShiftDown = true;
        Wh_Log(L"Automatic Left Shift activated");
    } else {
        Wh_Log(L"Failed to simulate Left Shift down");
    }
}

// ------------------------------------------------------------
// Send synthetic Left Shift key up.
// ------------------------------------------------------------

void ReleaseSyntheticShift() {
    if (!g_syntheticShiftDown) {
        return;
    }

    INPUT input = {};

    input.type = INPUT_KEYBOARD;
    input.ki.wVk = VK_LSHIFT;
    input.ki.dwFlags = KEYEVENTF_KEYUP;
    input.ki.dwExtraInfo = kShiftInjectionTag;

    g_syntheticShiftDown = false;

    if (SendInput(1, &input, sizeof(input)) != 1) {
        Wh_Log(L"Failed to simulate Left Shift up");
    } else {
        Wh_Log(L"Automatic Left Shift released");
    }
}

// ------------------------------------------------------------
// Release timer.
// ------------------------------------------------------------

void CALLBACK ShiftReleaseTimerProc(
    HWND,
    UINT,
    UINT_PTR timerId,
    DWORD
) {
    if (g_shiftReleaseTimer == timerId) {
        KillTimer(nullptr, timerId);
        g_shiftReleaseTimer = 0;
    }

    ReleaseSyntheticShift();
}

void ArmShiftReleaseTimer(UINT delay) {
    if (g_shiftReleaseTimer) {
        KillTimer(nullptr, g_shiftReleaseTimer);
        g_shiftReleaseTimer = 0;
    }

    g_shiftReleaseTimer = SetTimer(
        nullptr,
        0,
        delay,
        ShiftReleaseTimerProc
    );

    if (!g_shiftReleaseTimer) {
        Wh_Log(L"Unable to create Shift release timer");
        ReleaseSyntheticShift();
    }
}

// ------------------------------------------------------------
// Low-level mouse hook.
// ------------------------------------------------------------

LRESULT CALLBACK LowLevelMouseProc(
    int nCode,
    WPARAM wParam,
    LPARAM lParam
) {
    if (nCode == HC_ACTION) {
        const MSLLHOOKSTRUCT* mouse =
            reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);

        // Ignore injected mouse events.
        if (!(mouse->flags & LLMHF_INJECTED)) {

            if (wParam == WM_RBUTTONDOWN) {

                g_currentClickUsesSyntheticShift = false;

                if (InterlockedCompareExchange(
                        &g_autoLeftShift,
                        0,
                        0
                    ) &&
                    IsExplorerWindowAt(mouse->pt)) {

                    // Respect a real Shift press.
                    if (!g_syntheticShiftDown &&
                        !IsPhysicalShiftDown()) {
                        PressSyntheticShift();
                    }

                    if (g_syntheticShiftDown) {
                        g_currentClickUsesSyntheticShift = true;

                        // Safety timer in case the mouse-up
                        // event never arrives.
                        ArmShiftReleaseTimer(
                            kShiftFailsafeDelay
                        );
                    }
                }
            }

            else if (wParam == WM_RBUTTONUP) {

                if (g_currentClickUsesSyntheticShift) {
                    g_currentClickUsesSyntheticShift = false;

                    // Keep Shift pressed briefly while
                    // Explorer and Nilesoft build the menu.
                    ArmShiftReleaseTimer(
                        kShiftReleaseDelay
                    );
                }
            }
        }
    }

    return CallNextHookEx(
        g_mouseHook,
        nCode,
        wParam,
        lParam
    );
}

// ============================================================
// Dedicated mouse hook message thread
// ============================================================

DWORD WINAPI MouseHookThreadProc(LPVOID) {
    MSG msg;

    // Create this thread's message queue.
    PeekMessageW(
        &msg,
        nullptr,
        WM_USER,
        WM_USER,
        PM_NOREMOVE
    );

    HMODULE hookModule = nullptr;

    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&LowLevelMouseProc),
            &hookModule
        )) {

        Wh_Log(L"Unable to get Windhawk module handle");

        InterlockedExchange(
            &g_hookInstallSucceeded,
            FALSE
        );

        SetEvent(g_hookReadyEvent);
        return 1;
    }

    g_mouseHook = SetWindowsHookExW(
        WH_MOUSE_LL,
        LowLevelMouseProc,
        hookModule,
        0
    );

    InterlockedExchange(
        &g_hookInstallSucceeded,
        g_mouseHook != nullptr
    );

    SetEvent(g_hookReadyEvent);

    if (!g_mouseHook) {
        Wh_Log(
            L"SetWindowsHookEx failed: %u",
            GetLastError()
        );
        return 1;
    }

    Wh_Log(L"Explorer right-click hook installed");

    HANDLE waitHandles[] = {
        g_hookStopEvent
    };

    bool running = true;

    while (running) {
        DWORD result = MsgWaitForMultipleObjects(
            ARRAYSIZE(waitHandles),
            waitHandles,
            FALSE,
            INFINITE,
            QS_ALLINPUT
        );

        if (result == WAIT_OBJECT_0) {
            break;
        }

        if (result == WAIT_OBJECT_0 + ARRAYSIZE(waitHandles)) {
            while (PeekMessageW(
                &msg,
                nullptr,
                0,
                0,
                PM_REMOVE
            )) {
                if (msg.message == WM_QUIT) {
                    running = false;
                    break;
                }

                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }

        else if (result == WAIT_FAILED) {
            Wh_Log(L"Mouse hook message wait failed");
            break;
        }
    }

    // Cleanup on shutdown.
    if (g_shiftReleaseTimer) {
        KillTimer(nullptr, g_shiftReleaseTimer);
        g_shiftReleaseTimer = 0;
    }

    ReleaseSyntheticShift();

    if (g_mouseHook) {
        UnhookWindowsHookEx(g_mouseHook);
        g_mouseHook = nullptr;
    }

    Wh_Log(L"Explorer right-click hook removed");

    return 0;
}

// ============================================================
// Mouse hook lifecycle
// ============================================================

bool StartMouseHook() {
    g_hookReadyEvent = CreateEventW(
        nullptr,
        TRUE,
        FALSE,
        nullptr
    );

    g_hookStopEvent = CreateEventW(
        nullptr,
        TRUE,
        FALSE,
        nullptr
    );

    if (!g_hookReadyEvent || !g_hookStopEvent) {
        Wh_Log(L"Unable to create mouse hook events");
        return false;
    }

    g_hookThread = CreateThread(
        nullptr,
        0,
        MouseHookThreadProc,
        nullptr,
        0,
        nullptr
    );

    if (!g_hookThread) {
        Wh_Log(L"Unable to create mouse hook thread");
        return false;
    }

    DWORD waitResult = WaitForSingleObject(
        g_hookReadyEvent,
        5000
    );

    if (waitResult != WAIT_OBJECT_0 ||
        !InterlockedCompareExchange(
            &g_hookInstallSucceeded,
            0,
            0
        )) {

        Wh_Log(L"Mouse hook installation failed");
        return false;
    }

    return true;
}

void StopMouseHook() {
    if (g_hookStopEvent) {
        SetEvent(g_hookStopEvent);
    }

    if (g_hookThread) {
        WaitForSingleObject(
            g_hookThread,
            INFINITE
        );

        CloseHandle(g_hookThread);
        g_hookThread = nullptr;
    }

    if (g_hookReadyEvent) {
        CloseHandle(g_hookReadyEvent);
        g_hookReadyEvent = nullptr;
    }

    if (g_hookStopEvent) {
        CloseHandle(g_hookStopEvent);
        g_hookStopEvent = nullptr;
    }
}

// ============================================================
// Windhawk lifecycle
// ============================================================

BOOL Wh_ModInit() {
    Wh_Log(L"======================================");
    Wh_Log(L"SCM JT Edition - Special Context Menu");
    Wh_Log(L"Version 1.0.0");
    Wh_Log(L"======================================");

    LoadSettings();

    // Best-effort handling for Explorer's tree mini-menu.
    HookExplorerFrameSymbols();

    // Install automatic Left Shift handling.
    if (!StartMouseHook()) {
        StopMouseHook();
        return FALSE;
    }

    // Load the system Shell Core module.
    HMODULE shcoreModule = LoadLibraryExW(
        L"shcore.dll",
        nullptr,
        LOAD_LIBRARY_SEARCH_SYSTEM32
    );

    if (!shcoreModule) {
        Wh_Log(L"Unable to load shcore.dll");
        StopMouseHook();
        return FALSE;
    }

    auto queryService =
        reinterpret_cast<IUnknownQueryService_t>(
            GetProcAddress(
                shcoreModule,
                "IUnknown_QueryService"
            )
        );

    if (!queryService) {
        Wh_Log(L"IUnknown_QueryService export not found");
        StopMouseHook();
        return FALSE;
    }

    if (!Wh_SetFunctionHook(
            reinterpret_cast<void*>(queryService),
            reinterpret_cast<void*>(IUnknownQueryServiceHook),
            reinterpret_cast<void**>(&g_originalQueryService)
        )) {

        Wh_Log(L"Failed to install context menu hook");
        StopMouseHook();
        return FALSE;
    }

    Wh_Log(L"SCM JT Edition initialized successfully");

    return TRUE;
}

void Wh_ModUninit() {
    Wh_Log(L"Unloading SCM JT Edition");

    // Remove the global mouse hook before unloading.
    StopMouseHook();

    Wh_Log(L"SCM JT Edition unloaded");
}

void Wh_ModSettingsChanged() {
    Wh_Log(L"Settings changed");

    LoadSettings();
}
