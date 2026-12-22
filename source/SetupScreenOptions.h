#pragma once

#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

// Extra page for the game's own "Screen Mode Select" window. Tab opens it; the original
// screen, its keys and its drawing stay exactly as they were.
namespace SetupScreenOptions
{
    struct Values
    {
        float mouseSensitivity = 4.0f;
        bool invertMouseY = true; // The ini value true is the usual direction: mouse up looks up.
        bool vsync = true;
    };

    using ApplyFunction = void(*)(const Values&);

    inline WNDPROC g_original = nullptr;
    inline HBITMAP* g_background = nullptr;
    inline ApplyFunction g_apply = nullptr;
    inline Values g_values;
    inline bool g_open = false;
    inline int g_selected = 0;
    constexpr int RowCount = 3;

    // Fine steps where high-DPI mice need them, larger steps where they do not matter.
    inline float StepSensitivity(float value, int direction)
    {
        const auto step = [](float at) { return at < 1.0f ? 0.1f : at < 4.0f ? 0.25f : at < 10.0f ? 0.5f : 1.0f; };
        const float size = step(direction < 0 ? value - 0.01f : value + 0.001f);
        float next = value + static_cast<float>(direction) * size;
        next = static_cast<float>(static_cast<int>(next / size + 0.5f)) * size;
        return std::clamp(next, 0.1f, 32.0f);
    }

    inline void Change(int direction)
    {
        if (g_selected == 0)
            g_values.mouseSensitivity = StepSensitivity(g_values.mouseSensitivity, direction);
        else if (g_selected == 1)
            g_values.invertMouseY = !g_values.invertMouseY;
        else
            g_values.vsync = !g_values.vsync;
        if (g_apply != nullptr)
            g_apply(g_values);
    }

    inline HFONT MakeFont(int height)
    {
        return CreateFontA(height, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "comic sans ms");
    }

    inline void Text(HDC dc, int x, int y, COLORREF color, const std::string& text)
    {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, 0);
        TextOutA(dc, x - 2, y - 2, text.c_str(), static_cast<int>(text.size()));
        TextOutA(dc, x + 2, y + 2, text.c_str(), static_cast<int>(text.size()));
        SetTextColor(dc, color);
        TextOutA(dc, x, y, text.c_str(), static_cast<int>(text.size()));
    }

    struct Layout
    {
        int x, y, big, small, help, line;
    };

    // The game's own proportions, from a 640x480 design scaled to the desktop.
    inline Layout GetLayout()
    {
        const int width = GetSystemMetrics(SM_CXSCREEN);
        const int height = GetSystemMetrics(SM_CYSCREEN);
        const int big = height * 40 / 480;
        return { width * 20 / 640, height * 20 / 480, big, big / 2, big * 5 / 8, big * 3 / 4 };
    }

    inline void DrawHint(HWND window)
    {
        const auto dc = GetDC(window);
        if (dc == nullptr)
            return;
        RECT client{};
        GetClientRect(window, &client);
        const auto layout = GetLayout();
        const auto font = MakeFont(layout.small);
        const auto previous = SelectObject(dc, font);
        Text(dc, layout.x, client.bottom - layout.y - layout.small, RGB(255, 255, 255),
            "Press Tab for mouse and VSync options.");
        SelectObject(dc, previous);
        DeleteObject(font);
        ReleaseDC(window, dc);
    }

    inline void DrawPage(HWND window)
    {
        PAINTSTRUCT paint{};
        const auto screen = BeginPaint(window, &paint);
        if (screen == nullptr)
            return;
        RECT client{};
        GetClientRect(window, &client);
        const auto dc = CreateCompatibleDC(screen);
        const auto canvas = CreateCompatibleBitmap(screen, client.right, client.bottom);
        const auto previousCanvas = SelectObject(dc, canvas);
        FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        if (g_background != nullptr && *g_background != nullptr)
        {
            BITMAP picture{};
            const auto source = CreateCompatibleDC(screen);
            const auto previousPicture = SelectObject(source, *g_background);
            GetObjectA(*g_background, sizeof(picture), &picture);
            StretchBlt(dc, 0, 0, client.right, client.bottom, source, 0, 0, picture.bmWidth, picture.bmHeight, SRCCOPY);
            SelectObject(source, previousPicture);
            DeleteDC(source);
        }

        char sensitivity[32]{};
        std::snprintf(sensitivity, sizeof(sensitivity), "%.2f", g_values.mouseSensitivity);
        const std::string names[RowCount] = { "Mouse Sensitivity", "Mouse Up and Down", "VSync" };
        const std::string values[RowCount] = { sensitivity, g_values.invertMouseY ? "Normal" : "Inverted", g_values.vsync ? "On" : "Off" };
        const std::string help[RowCount][3] = {
            { "Lower it if the camera moves too fast.", "High DPI mice often need less than 1.", "" },
            { "Normal: move the mouse up to look up.", "Inverted: move it down to look up.", "" },
            { "Off can run smoother.", "On stops the picture from tearing.", "" }
        };

        const auto layout = GetLayout();
        const auto bigFont = MakeFont(layout.big);
        const auto smallFont = MakeFont(layout.small);
        const auto helpFont = MakeFont(layout.help);
        const auto previousFont = SelectObject(dc, smallFont);
        int y = layout.y;
        for (int row = 0; row < RowCount; ++row)
        {
            SelectObject(dc, smallFont);
            Text(dc, layout.x, y, RGB(255, 0, 0), names[row]);
            SelectObject(dc, bigFont);
            Text(dc, layout.x, y + layout.small, row == g_selected ? RGB(255, 255, 0) : RGB(136, 136, 0),
                row == g_selected ? "< " + values[row] + " >" : values[row]);
            y += layout.big * 2;
        }
        SelectObject(dc, helpFont);
        for (const auto& text : help[g_selected])
        {
            if (!text.empty())
                Text(dc, layout.x, y, RGB(255, 255, 255), text);
            y += text.empty() ? layout.line / 2 : layout.line;
        }
        Text(dc, layout.x, y, RGB(255, 255, 255), "Arrow keys choose and change.");
        Text(dc, layout.x, y + layout.line, RGB(255, 255, 255), "Press Tab to go back.");
        SelectObject(dc, previousFont);
        DeleteObject(bigFont);
        DeleteObject(smallFont);
        DeleteObject(helpFont);

        BitBlt(screen, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, previousCanvas);
        DeleteObject(canvas);
        DeleteDC(dc);
        EndPaint(window, &paint);
    }

    inline LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_KEYDOWN && (g_open || wParam == VK_TAB))
        {
            switch (wParam)
            {
            case VK_TAB:
                if ((lParam & (1 << 30)) == 0)
                    g_open = !g_open;
                break;
            case VK_ESCAPE:
            case VK_BACK:
            case VK_SPACE:
            case VK_RETURN:
                g_open = false;
                break;
            case VK_UP:
                g_selected = (g_selected + RowCount - 1) % RowCount;
                break;
            case VK_DOWN:
                g_selected = (g_selected + 1) % RowCount;
                break;
            case VK_LEFT:
                Change(-1);
                break;
            case VK_RIGHT:
                Change(1);
                break;
            default:
                return 0;
            }
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (message == WM_PAINT && g_open)
        {
            DrawPage(window);
            return 0;
        }
        const auto result = g_original(window, message, wParam, lParam);
        if (message == WM_PAINT)
            DrawHint(window);
        return result;
    }
}
