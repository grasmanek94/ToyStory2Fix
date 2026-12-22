#pragma once

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>
#ifdef _MSC_VER
#include <intrin.h>
#define TOY2FIX_RETURN_ADDRESS() _ReturnAddress()
#else
#define TOY2FIX_RETURN_ADDRESS() __builtin_return_address(0)
#endif

namespace CompatKeyboardHook
{
    // Windows applies its own IgnoreAltTab compatibility fix to toy2.exe. AcGenral.dll
    // installs a WH_KEYBOARD_LL hook that swallows Alt+Tab, Alt+Esc, Ctrl+Esc and the
    // Windows keys, so the game never loses focus. Let that hook run, but pass on every
    // key it tries to swallow. Hooks from DirectInput, overlays or other code are untouched.
    using SetHook = HHOOK(WINAPI*)(int, HOOKPROC, HINSTANCE, DWORD);

    inline SetHook g_setHookA = nullptr;
    inline SetHook g_setHookW = nullptr;
    inline HOOKPROC g_compatHook = nullptr;

    inline LRESULT CALLBACK PassKeys(int code, WPARAM message, LPARAM data)
    {
        const auto result = g_compatHook(code, message, data);
        return code >= 0 && result != 0 ? CallNextHookEx(nullptr, code, message, data) : result;
    }

    // Modules that installed a low-level keyboard hook, for the log.
    inline char g_installers[4][32]{};
    inline volatile LONG g_installerCount = 0;

    inline std::string ModuleName(const void* address)
    {
        HMODULE module = nullptr;
        char path[MAX_PATH]{};
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCSTR>(address), &module) || GetModuleFileNameA(module, path, MAX_PATH) == 0)
        {
            return {};
        }
        const auto separator = std::strrchr(path, '\\');
        return separator != nullptr ? separator + 1 : path;
    }

    inline HOOKPROC Filter(int id, HOOKPROC procedure, const void* caller)
    {
        if (id != WH_KEYBOARD_LL || procedure == nullptr)
            return procedure;
        // Identify the shim by the code that calls SetWindowsHookEx. The procedure it
        // passes is not always inside AcGenral.dll itself.
        const auto name = ModuleName(caller);
        const auto index = InterlockedIncrement(&g_installerCount) - 1;
        if (index < 4)
            lstrcpynA(g_installers[index], name.c_str(), sizeof(g_installers[index]));
        if (g_compatHook != nullptr || lstrcmpiA(name.c_str(), "AcGenral.dll") != 0)
            return procedure;
        g_compatHook = procedure;
        return PassKeys;
    }

    inline HHOOK WINAPI SetHookA(int id, HOOKPROC procedure, HINSTANCE module, DWORD thread)
    {
        return g_setHookA(id, Filter(id, procedure, TOY2FIX_RETURN_ADDRESS()), module, thread);
    }

    inline HHOOK WINAPI SetHookW(int id, HOOKPROC procedure, HINSTANCE module, DWORD thread)
    {
        return g_setHookW(id, Filter(id, procedure, TOY2FIX_RETURN_ADDRESS()), module, thread);
    }

    inline std::string Describe()
    {
        std::string text = g_compatHook != nullptr ? "Windows key block found and bypassed" : "no Windows key block found";
        text += "; keyboard hooks from:";
        const LONG count = g_installerCount < 4 ? g_installerCount : 4;
        for (LONG index = 0; index < count; ++index)
            text += std::string(" ") + (g_installers[index][0] != 0 ? g_installers[index] : "unknown");
        return text;
    }

    // Uses the MOV EDI,EDI entry and the five padding bytes Windows reserves for hotpatching.
    inline bool HotPatch(void* function, void* replacement, SetHook& original)
    {
        const auto entry = static_cast<uint8_t*>(function);
        if (entry == nullptr || entry[0] != 0x8B || entry[1] != 0xFF)
            return false;
        for (int index = 1; index <= 5; ++index)
        {
            if (entry[-index] != 0xCC && entry[-index] != 0x90)
                return false;
        }
        DWORD protection = 0;
        if (!VirtualProtect(entry - 5, 7, PAGE_EXECUTE_READWRITE, &protection))
            return false;
        original = reinterpret_cast<SetHook>(entry + 2);
        const auto offset = static_cast<int32_t>(static_cast<uint8_t*>(replacement) - entry);
        entry[-5] = 0xE9;
        std::memcpy(entry - 4, &offset, sizeof(offset));
        const uint16_t shortJump = 0xF9EB; // JMP to the five-byte jump above.
        *reinterpret_cast<volatile uint16_t*>(entry) = shortJump;
        DWORD ignored = 0;
        VirtualProtect(entry - 5, 7, protection, &ignored);
        FlushInstructionCache(GetCurrentProcess(), entry - 5, 7);
        return true;
    }

    inline bool Install()
    {
        const auto user32 = GetModuleHandleA("user32.dll");
        if (user32 == nullptr)
            return false;
        const bool ansi = HotPatch(reinterpret_cast<void*>(GetProcAddress(user32, "SetWindowsHookExA")),
            reinterpret_cast<void*>(&SetHookA), g_setHookA);
        const bool wide = HotPatch(reinterpret_cast<void*>(GetProcAddress(user32, "SetWindowsHookExW")),
            reinterpret_cast<void*>(&SetHookW), g_setHookW);
        return ansi && wide;
    }
}
