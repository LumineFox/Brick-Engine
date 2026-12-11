#include "Core/Input.h"

namespace BE {

namespace {
    const int kKeys = (int)Key::Count;
    bool g_now[kKeys] = {}, g_prev[kKeys] = {};
    bool g_mouseNow[3] = {}, g_mousePrev[3] = {};
    vec2 g_mouse { 0.0f }, g_mousePrevPos { 0.0f };
}

bool Input::GetKey(Key k)     { return g_now[(int)k]; }
bool Input::GetKeyDown(Key k) { return g_now[(int)k] && !g_prev[(int)k]; }
bool Input::GetKeyUp(Key k)   { return !g_now[(int)k] && g_prev[(int)k]; }
bool Input::GetMouseButton(int b)     { return b >= 0 && b < 3 && g_mouseNow[b]; }
bool Input::GetMouseButtonDown(int b) { return b >= 0 && b < 3 && g_mouseNow[b] && !g_mousePrev[b]; }
vec2 Input::MousePosition() { return g_mouse; }
vec2 Input::MouseDelta()    { return g_mouse - g_mousePrevPos; }

float Input::Horizontal()
{
    float v = 0.0f;
    if (GetKey(Key::D) || GetKey(Key::Right)) v += 1.0f;
    if (GetKey(Key::A) || GetKey(Key::Left))  v -= 1.0f;
    return v;
}

float Input::Vertical()
{
    float v = 0.0f;
    if (GetKey(Key::W) || GetKey(Key::Up))   v += 1.0f;
    if (GetKey(Key::S) || GetKey(Key::Down)) v -= 1.0f;
    return v;
}

void Input::BeginFrame()
{
    for (int i = 0; i < kKeys; ++i) g_prev[i] = g_now[i];
    for (int i = 0; i < 3; ++i) g_mousePrev[i] = g_mouseNow[i];
    g_mousePrevPos = g_mouse;
}

void Input::SetKey(Key k, bool down)          { g_now[(int)k] = down; }
void Input::SetMouseButton(int b, bool down)  { if (b >= 0 && b < 3) g_mouseNow[b] = down; }
void Input::SetMousePosition(const vec2& p)   { g_mouse = p; }
void Input::ReleaseAll()
{
    for (int i = 0; i < kKeys; ++i) g_now[i] = false;
    for (int i = 0; i < 3; ++i) g_mouseNow[i] = false;
}

} // namespace BE
