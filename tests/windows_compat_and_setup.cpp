#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include "../source/AltTabRecovery.h"
#include "../source/CompatKeyboardHook.h"
#include "../source/SetupScreenOptions.h"

namespace
{
    LRESULT CALLBACK KeyboardProcedure(int, WPARAM, LPARAM) { return 1; }
    void NativeMethod() {}

    void TestNativeCheckWithOverlay()
    {
        std::array<void*, 27> draw{}, device{};
        const auto native = GetModuleHandleW(nullptr);
        const auto foreign = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "Sleep"));
        device[9] = reinterpret_cast<void*>(&NativeMethod);
        draw[26] = foreign; // Steam overlay: TestCooperativeLevel replaced, native device.
        auto drawTable = draw.data(), deviceTable = device.data();
        std::array<uint8_t, 0x50> context{};
        const auto deviceObject = &deviceTable;
        const auto drawObject = &drawTable;
        std::memcpy(context.data() + 0x40, &deviceObject, sizeof(deviceObject));
        std::memcpy(context.data() + 0x48, &drawObject, sizeof(drawObject));
        assert(AltTabRecovery::UsesNativeModules(context.data(), native, native));
        device[9] = foreign; // A graphics wrapper supplies its own device.
        assert(!AltTabRecovery::UsesNativeModules(context.data(), native, native));
    }

    void TestKeyboardHookFilter()
    {
        // Only a low-level keyboard hook installed by AcGenral.dll is wrapped.
        const auto caller = reinterpret_cast<const void*>(&TestKeyboardHookFilter);
        assert(CompatKeyboardHook::Filter(WH_KEYBOARD_LL, KeyboardProcedure, caller) == KeyboardProcedure);
        assert(CompatKeyboardHook::Filter(WH_MOUSE_LL, KeyboardProcedure, caller) == KeyboardProcedure);
        assert(CompatKeyboardHook::g_compatHook == nullptr);
        assert(CompatKeyboardHook::Describe().find("no Windows key block") == 0);
    }

    void TestSensitivitySteps()
    {
        float value = 0.1f;
        assert(SetupScreenOptions::StepSensitivity(value, -1) == 0.1f);
        int steps = 0;
        for (; value < 32.0f && steps < 100; ++steps)
        {
            const float next = SetupScreenOptions::StepSensitivity(value, 1);
            assert(next > value && std::fabs(SetupScreenOptions::StepSensitivity(next, -1) - value) < 0.001f);
            value = next;
        }
        assert(value == 32.0f && steps < 100 && SetupScreenOptions::StepSensitivity(value, 1) == 32.0f);
    }
}

int main()
{
    TestNativeCheckWithOverlay();
    TestKeyboardHookFilter();
    TestSensitivitySteps();
    std::puts("Overlay-safe native check, keyboard hook filter and sensitivity step tests passed.");
}
