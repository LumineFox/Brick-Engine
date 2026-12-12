// =============================================================================
//  Input.h  -  Keyboard / mouse for scripts (like Unity's Input class).
//  In the editor, input reaches the game only while the Game view is focused.
//
//      if (Input::GetKey(Key::W)) ...            // held
//      if (Input::GetKeyDown(Key::Space)) ...    // pressed this frame
//      float x = Input::Horizontal();            // A/D or Left/Right: -1..1
// =============================================================================
#pragma once
#include "Core/Math.h"

namespace BE {

enum class Key {
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Space, Enter, Escape, Tab, Backspace,
    LeftShift, LeftCtrl, LeftAlt,
    Up, Down, Left, Right,
    Count
};

class Input {
public:
    static bool GetKey(Key k);
    static bool GetKeyDown(Key k);
    static bool GetKeyUp(Key k);
    static bool GetMouseButton(int button);       // 0 left, 1 right, 2 middle
    static bool GetMouseButtonDown(int button);
    static vec2 MousePosition();                  // pixels, inside the game view
    static vec2 MouseDelta();
    static float Horizontal();                    // A/D, Left/Right
    static float Vertical();                      // W/S, Up/Down

    // ---- Fed by the editor / player each frame ----
    static void BeginFrame();                     // copies current -> previous
    static void SetKey(Key k, bool down);
    static void SetMouseButton(int button, bool down);
    static void SetMousePosition(const vec2& p);
    static void ReleaseAll();
};

} // namespace BE
