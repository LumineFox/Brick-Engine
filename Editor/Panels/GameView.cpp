// Game window: what the player sees, through the scene's main Camera.
#include "EditorApp.h"
#include "Rendering/SceneRenderer.h"
#include "Core/Input.h"
#include "UIRenderer.h"
#include "imgui.h"
#include <algorithm>
#include <string>

namespace BE {

void GameViewPanel::Draw(EditorApp& app)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool visible;
    if (app.playerMode) {              // a built game: the picture fills the whole window
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        visible = ImGui::Begin("Game", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking);
        ImGui::PopStyleVar(2);
    } else {
        visible = ImGui::Begin("Game", &app.showGame);
    }
    ImGui::PopStyleVar();
    m_focused = visible && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    if (!visible) { ImGui::End(); return; }

    ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 4 || size.y < 4) { ImGui::End(); return; }
    ImVec2 pos = ImGui::GetCursorScreenPos();

    ICameraSource* cam = SceneRenderer::FindMainCamera(app.scene);
    if (!cam) {
        ImGui::SetCursorPos(ImVec2(size.x * 0.5f - 120, size.y * 0.5f));
        ImGui::TextDisabled("No camera in the scene.  Brick > Camera");
        ImGui::End();
        return;
    }

    // The camera's Resolution (0 = fit the window) and Frame Rate (0 = every frame)
    int resW = cam->ResolutionWidth()  > 0 ? cam->ResolutionWidth()  : (int)size.x;
    int resH = cam->ResolutionHeight() > 0 ? cam->ResolutionHeight() : (int)size.y;
    float fps = cam->FrameRate();
    double now = ImGui::GetTime();
    bool sizeChanged = m_fb.Width() != resW || m_fb.Height() != resH;
    if (fps <= 0.0f || now - m_lastRender >= 1.0 / fps || sizeChanged) {
        m_lastRender = now;
        m_fb.Resize(resW, resH);
        m_fb.Bind();
        CameraView cv = cam->GetCameraView((float)resW / (float)resH);
        RenderView rv;
        rv.view = cv.view;
        rv.projection = cv.projection;
        rv.cameraPosition = cv.position;
        rv.clearColor = cv.clearColor;
        rv.drawSky = cv.drawSky;
        rv.time = app.scene.Time();
        rv.target = &m_fb;
        SceneRenderer::Render(app.scene, rv);
        ImGuiIO& io = ImGui::GetIO();
        Framebuffer::BindDefault((int)(io.DisplaySize.x * io.DisplayFramebufferScale.x),
                                 (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y));
    }

    // Fit the picture in the window, keeping its shape (black bars if needed)
    float scale = std::min(size.x / (float)resW, size.y / (float)resH);
    ImVec2 shown((float)resW * scale, (float)resH * scale);
    ImVec2 offset((size.x - shown.x) * 0.5f, (size.y - shown.y) * 0.5f);
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(0, 0, 0, 255));
    ImGui::SetCursorScreenPos(ImVec2(pos.x + offset.x, pos.y + offset.y));
    ImVec2 imageMin(pos.x + offset.x, pos.y + offset.y);
    ImGui::Image((ImTextureID)(intptr_t)m_fb.ColorTexture(), shown, ImVec2(0, 1), ImVec2(1, 0));
    bool imageHovered = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked()) ImGui::SetWindowFocus();

    // ---- UI layers: screen layers over the picture ----
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        vec2 gameSize((float)resW, (float)resH);
        dl->PushClipRect(imageMin, ImVec2(imageMin.x + shown.x, imageMin.y + shown.y), true);
        for (UILayer* l : app.scene.UI().ScreenLayersInDrawOrder()) {
            if (!l->visible) continue;
            float s = l->ScreenScale(gameSize);
            l->Layout(gameSize / s);
            UIRender::DrawLayer(dl, *l, imageMin, s * scale);
        }
        if (!app.IsPlaying()) {
            app.uiLayers.GameViewEdit(app, imageMin, scale, gameSize, imageHovered);
        } else {
            // Play mode: the mouse on every layer it touches (screen layers + world layers it points at)
            std::vector<UILayerPointer> pointers;
            ImVec2 m = ImGui::GetMousePos();
            vec2 gamePx((m.x - imageMin.x) / scale, (m.y - imageMin.y) / scale);
            bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
            if (imageHovered || down) {
                for (UILayer* l : app.scene.UI().ScreenLayersInDrawOrder())
                    if (l->visible) pointers.push_back({ l, gamePx / l->ScreenScale(gameSize), 0.0f });
                CameraView cv = cam->GetCameraView((float)resW / (float)resH);
                vec2 ndc(gamePx.x / (float)resW * 2.0f - 1.0f, 1.0f - gamePx.y / (float)resH * 2.0f);
                mat4 inv = glm::inverse(cv.projection * cv.view);
                vec4 n = inv * vec4(ndc, -1.0f, 1.0f), f = inv * vec4(ndc, 1.0f, 1.0f);
                vec3 nearP = vec3(n) / n.w, farP = vec3(f) / f.w;
                Ray ray{ nearP, glm::normalize(farP - nearP) };
                for (auto& lp : app.scene.UI().layers) {
                    UILayer* l = lp.get();
                    if (!l->IsWorld() || !l->visible || !l->clickable) continue;
                    UILayerPointer p{ l, vec2(0.0f), 0.0f };
                    if (l->RayToCanvas(app.scene, cv.position, ray, p.point, p.distance)) { l->Layout(l->canvasSize); pointers.push_back(p); }
                }
            }
            app.scene.UI().UpdatePointer(pointers, down);   // a press only counts on an element under the mouse
        }
        dl->PopClipRect();
    }
    if ((cam->ResolutionWidth() > 0 || fps > 0.0f) && !app.playerMode) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 8, pos.y + size.y - ImGui::GetTextLineHeightWithSpacing() - 4));
        ImGui::TextDisabled("%dx%d%s", resW, resH, fps > 0.0f ? (" @ " + std::to_string((int)fps) + " fps").c_str() : "");
    }

    ImVec2 m = ImGui::GetMousePos();
    Input::SetMousePosition(vec2((m.x - pos.x - offset.x) / scale, (m.y - pos.y - offset.y) / scale));   // in game pixels

    if (app.IsPlaying() && !app.playerMode) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 8, pos.y + 6));
        if (m_focused) ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.5f, 1.0f), "Game has keyboard focus");
        else           ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "Click here to give the game keyboard input");
    }
    ImGui::End();
}

} // namespace BE
