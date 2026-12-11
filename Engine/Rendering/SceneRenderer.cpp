#include "Rendering/SceneRenderer.h"
#include "Graphics/GL.h"
#include "Graphics/Assets.h"
#include "Graphics/Framebuffer.h"
#include "Core/Log.h"
#include <cmath>
#include <limits>
#include <algorithm>
#include <unordered_map>

namespace BE {
namespace SceneRenderer {

// ---- Shadow map (one for the sun) ----------------------------------------------
namespace {
    int kShadowSize = 2048;
    unsigned int g_shadowFbo = 0, g_shadowTex = 0;

    void EnsureShadowMap(int size)
    {
        if (g_shadowFbo && size == kShadowSize) return;
        if (g_shadowFbo) { glDeleteFramebuffers(1, &g_shadowFbo); glDeleteTextures(1, &g_shadowTex); g_shadowFbo = g_shadowTex = 0; }
        kShadowSize = size;
        glGenTextures(1, &g_shadowTex);
        glBindTexture(GL_TEXTURE_2D, g_shadowTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        const float white[4] = { 1, 1, 1, 1 };   // outside the map = lit
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, white);
        glGenFramebuffers(1, &g_shadowFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g_shadowFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_shadowTex, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            Log::Error("Shadow map framebuffer is incomplete - shadows disabled");
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    struct Item { IRenderable* r; Brick* b; };
}

static void RenderShadowMap(const std::vector<Item>& items, const RenderView& rv, LightEnvironment& lights)
{
    int size = lights.shadowMapSize;
    if (size != 1024 && size != 2048 && size != 4096) size = 2048;
    EnsureShadowMap(size);

    // Keep shadows sharp near the camera: the map covers a box around the
    // point in front of the camera, sized by the light's Shadow Distance.
    mat4 invView = glm::inverse(rv.view);
    vec3 camForward = -vec3(invView[2]);
    float d = lights.shadowDistance;
    vec3 center = rv.cameraPosition + camForward * (d * 0.4f);
    float texel = (2.0f * d) / (float)kShadowSize;
    vec3 dir = glm::normalize(lights.sunDir);
    vec3 up = std::fabs(dir.y) > 0.99f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    mat4 lightView = glm::lookAt(center - dir * d * 2.0f, center, up);
    // snap to whole texels so shadows don't shimmer while the camera moves
    vec4 c = lightView * vec4(center, 1.0f);
    vec2 snap = glm::floor(vec2(c) / texel) * texel - vec2(c);
    lightView = glm::translate(mat4(1.0f), vec3(snap, 0.0f)) * lightView;
    mat4 lightProj = glm::ortho(-d, d, -d, d, 0.01f, d * 4.0f);
    lights.lightViewProj = lightProj * lightView;
    lights.shadowTexture = g_shadowTex;

    GLint prevFbo = 0, prevViewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    glBindFramebuffer(GL_FRAMEBUFFER, g_shadowFbo);
    glViewport(0, 0, kShadowSize, kShadowSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);   // thin/open meshes cast shadows from both sides
    ShadowContext sc{ lights.lightViewProj };
    for (const Item& it : items)
        if (!it.r->IsTransparent()) it.r->RenderShadow(sc);

    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
}

// ---- 4) Post-processing: Scene Settings draws its effects, we copy the result back ----
static std::unordered_map<const Framebuffer*, mat4> g_prevViewProj;   // per view, for motion blur

static void RunPostProcess(IEnvironmentSource& env, const RenderView& rv)
{
    const Framebuffer& fb = *rv.target;
    PostProcessContext ctx;
    ctx.sceneColor = fb.ColorTexture();
    ctx.sceneDepth = fb.DepthTexture();
    ctx.width = fb.Width();
    ctx.height = fb.Height();
    ctx.view = rv.view;
    ctx.projection = rv.projection;
    ctx.cameraPosition = rv.cameraPosition;
    ctx.time = rv.time;
    mat4 viewProj = rv.projection * rv.view;
    auto it = g_prevViewProj.find(&fb);
    ctx.previousViewProj = it != g_prevViewProj.end() ? it->second : viewProj;
    g_prevViewProj[&fb] = viewProj;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    PostFX::BeginRun();
    PostTarget result;
    if (env.RenderPostProcess(ctx, result) && result.fbo) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, result.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb.Handle());
        glBlitFramebuffer(0, 0, result.width, result.height, 0, 0, fb.Width(), fb.Height(), GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    fb.Bind();                         // back to the view (the editor draws gizmos on top)
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}

static ExtraPass g_worldUIPass = nullptr;
void SetWorldUIPass(ExtraPass pass) { g_worldUIPass = pass; }

void Render(const Scene& scene, const RenderView& rv)
{
    NextRenderPass();
    std::vector<Brick*> bricks = scene.AllBricks();

    // Lights + everything that draws + the scene environment (Scene Settings)
    LightEnvironment lights;
    std::vector<Item> items;
    IEnvironmentSource* env = nullptr;
    for (Brick* b : bricks) {
        if (!b->IsActiveInHierarchy()) continue;
        for (auto& c : b->GetComponents()) {
            if (!c->enabled) continue;
            if (auto* l = dynamic_cast<ILightSource*>(c.get())) l->AddToLighting(lights);
            if (auto* r = dynamic_cast<IRenderable*>(c.get())) items.push_back({ r, b });
            if (!env) env = dynamic_cast<IEnvironmentSource*>(c.get());
        }
    }
    if (env) {
        if (env->WantsBake()) {
            vec3 sky, equator, ground;
            if (BakeSkyAmbient(*env, lights, sky, equator, ground)) env->OnBaked(sky, equator, ground);
        }
        env->ApplyEnvironment(lights);
    }

    // 1) Shadow map from the sun
    if (lights.haveSun && lights.sunShadows && !rv.wireframe) RenderShadowMap(items, rv, lights);
    else lights.sunShadows = false;

    vec4 clear = (env && rv.drawSky && !env->HasSky()) ? env->BackgroundColor() : rv.clearColor;
    glClearColor(clear.r, clear.g, clear.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Sky first, behind everything
    if (env && rv.drawSky && env->HasSky() && !rv.wireframe) {
        SkyContext sc;
        sc.inverseViewProj = InverseViewProj(rv.projection, rv.view);
        sc.cameraPosition = rv.cameraPosition;
        sc.sunDirection = lights.sunDir;
        sc.sunColor = lights.haveSun ? lights.sunColor : vec3(0.0f);
        sc.time = rv.time;
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        env->RenderSky(sc);
        glDepthMask(GL_TRUE);
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glPolygonMode(GL_FRONT_AND_BACK, rv.wireframe ? GL_LINE : GL_FILL);

    RenderContext ctx{ rv, lights };
    UploadFrameBlock(ctx);              // camera, lights, fog, shadows: once for this view, shared by every object

    // 2) Opaque, grouped by shader + material (bricks sharing a .mat are drawn together)
    std::vector<Item> transparent, opaque;
    for (const Item& it : items) (it.r->IsTransparent() ? transparent : opaque).push_back(it);
    std::stable_sort(opaque.begin(), opaque.end(), [](const Item& a, const Item& b) { return a.r->SortKey() < b.r->SortKey(); });
    for (const Item& it : opaque) it.r->Render(ctx);

    // 3) Transparent: lower layer first; inside a layer, far-to-near
    if (!transparent.empty()) {
        std::stable_sort(transparent.begin(), transparent.end(), [&](const Item& a, const Item& b) {
            int la = a.r->TransparencyLayer(), lb = b.r->TransparencyLayer();
            if (la != lb) return la < lb;
            float da = glm::length(a.b->WorldPosition() - rv.cameraPosition);
            float db = glm::length(b.b->WorldPosition() - rv.cameraPosition);
            return da > db;
        });
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        for (const Item& it : transparent) it.r->Render(ctx);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_CULL_FACE);

    // World-space UI layers (drawn by the editor)
    if (g_worldUIPass && !rv.wireframe) g_worldUIPass(scene, ctx);

    glActiveTexture(GL_TEXTURE0);
    glUseProgram(0);

    // 4) Post-processing (Scene Settings > Use Post Processing)
    if (env && rv.target && rv.postProcess && !rv.wireframe && env->WantsPostProcess()) RunPostProcess(*env, rv);
}

// ---- Baking: look at the sky in 6 directions and average it into 3 ambient colors ----
bool BakeSkyAmbient(IEnvironmentSource& env, const LightEnvironment& lights, vec3& sky, vec3& equator, vec3& ground)
{
    if (!env.HasSky()) return false;
    const int N = 32;
    GLint prevFbo = 0, prevViewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    Framebuffer fb;
    fb.Resize(N, N);
    const vec3 dirs[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
    const vec3 ups[6]  = { {0,1,0}, {0,1,0}, {0,0,-1}, {0,0,1}, {0,1,0}, {0,1,0} };
    mat4 proj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    std::vector<unsigned char> px((size_t)N * N * 4);
    vec3 sum[3] = { vec3(0.0f), vec3(0.0f), vec3(0.0f) };
    float weight[3] = { 0, 0, 0 };

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    for (int f = 0; f < 6; ++f) {
        mat4 view = glm::lookAt(vec3(0.0f), dirs[f], ups[f]);
        SkyContext sc;
        sc.inverseViewProj = InverseViewProj(proj, view);
        sc.sunDirection = lights.sunDir;
        sc.sunColor = lights.haveSun ? lights.sunColor : vec3(0.0f);
        fb.Bind();
        glClear(GL_COLOR_BUFFER_BIT);
        env.RenderSky(sc);
        glReadPixels(0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        mat4 inv = InverseViewProj(proj, view);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                vec4 p = inv * vec4((x + 0.5f) / N * 2.0f - 1.0f, (y + 0.5f) / N * 2.0f - 1.0f, 1.0f, 1.0f);
                vec3 d = glm::normalize(vec3(p) / p.w);
                const unsigned char* c = &px[((size_t)y * N + x) * 4];
                vec3 linear = glm::pow(vec3(c[0], c[1], c[2]) / 255.0f, vec3(2.2f));   // sky output is gamma-encoded
                float wSky = std::max(d.y, 0.0f), wGround = std::max(-d.y, 0.0f), wEq = 1.0f - std::fabs(d.y);
                sum[0] += linear * wSky;    weight[0] += wSky;
                sum[1] += linear * wEq;     weight[1] += wEq;
                sum[2] += linear * wGround; weight[2] += wGround;
            }
    }
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);

    sky     = weight[0] > 0 ? sum[0] / weight[0] : vec3(0.0f);
    equator = weight[1] > 0 ? sum[1] / weight[1] : vec3(0.0f);
    ground  = weight[2] > 0 ? sum[2] / weight[2] : vec3(0.0f);
    Log::Info("Baked environment lighting: sky (%.2f %.2f %.2f)  horizon (%.2f %.2f %.2f)  ground (%.2f %.2f %.2f)",
              sky.r, sky.g, sky.b, equator.r, equator.g, equator.b, ground.r, ground.g, ground.b);
    return true;
}

ICameraSource* FindMainCamera(const Scene& scene)
{
    ICameraSource* best = nullptr;
    for (Brick* b : scene.AllBricks()) {
        if (!b->IsActiveInHierarchy()) continue;
        for (auto& c : b->GetComponents()) {
            if (!c->enabled) continue;
            if (auto* cam = dynamic_cast<ICameraSource*>(c.get()))
                if (cam->StreamTarget().empty() && (!best || cam->CameraDepth() > best->CameraDepth())) best = cam;
        }
    }
    return best;
}

void RenderStreamCameras(const Scene& scene, double time, bool playing)
{
    for (Brick* b : scene.AllBricks()) {
        if (!b->IsActiveInHierarchy()) continue;
        for (auto& c : b->GetComponents()) {
            auto* cam = dynamic_cast<ICameraSource*>(c.get());
            if (!cam || !c->enabled) continue;
            std::string target = cam->StreamTarget();
            if (target.empty()) continue;
            StreamTexture* st = Assets::GetStreamTexture(target);
            if (!st) continue;
            float fps = cam->FrameRate();            // the camera's own Frame Rate wins...
            if (fps <= 0.0f) fps = st->frameRate;    // ...else the Stream Texture's (0 = every frame)
            if (fps > 0.0f && time - st->lastStreamTime < 1.0 / fps) continue;   // not time for a new frame yet
            st->lastStreamTime = time;

            int w = cam->ResolutionWidth()  > 0 ? cam->ResolutionWidth()  : st->width;
            int h = cam->ResolutionHeight() > 0 ? cam->ResolutionHeight() : st->height;
            Framebuffer& fb = st->BeginStream(w, h);
            CameraView cv = cam->GetCameraView((float)fb.Width() / (float)fb.Height());
            RenderView rv;
            rv.view = cv.view;
            rv.projection = cv.projection;
            rv.cameraPosition = cv.position;
            rv.clearColor = cv.clearColor;
            rv.drawSky = cv.drawSky;
            rv.time = playing ? scene.Time() : 0.0f;
            rv.target = &fb;
            Render(scene, rv);
            st->EndStream();
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

Brick* Pick(const Scene& scene, const Ray& ray)
{
    Brick* best = nullptr;
    float bestDist = std::numeric_limits<float>::max();

    for (Brick* b : scene.AllBricks()) {
        if (!b->IsActiveInHierarchy() || b->hideInExplorer) continue;
        bool hasPickable = false;
        for (auto& c : b->GetComponents()) {
            auto* p = dynamic_cast<IPickable*>(c.get());
            if (!p || !c->enabled) continue;
            hasPickable = true;
            float d;
            if (p->Raycast(ray, d) && d < bestDist) { bestDist = d; best = b; }
        }
        if (hasPickable) continue;

        // Bricks without a mesh (empty, camera, light): small clickable sphere
        vec3 center = b->WorldPosition();
        vec3 oc = ray.origin - center;
        float bq = glm::dot(oc, ray.direction);
        float cq = glm::dot(oc, oc) - 0.3f * 0.3f;
        float disc = bq * bq - cq;
        if (disc < 0.0f) continue;
        float t = -bq - std::sqrt(disc);
        if (t > 0.0f && t < bestDist) { bestDist = t; best = b; }
    }
    return best;
}

void DrawGizmos(const Scene& scene, const Brick* selected)
{
    for (Brick* b : scene.AllBricks()) {
        if (!b->IsActiveInHierarchy()) continue;
        bool isSelected = (b == selected);
        for (auto& c : b->GetComponents())
            if (auto* g = dynamic_cast<IGizmoSource*>(c.get())) g->DrawGizmos(isSelected);
    }
}

void Shutdown()
{
    if (g_shadowFbo) glDeleteFramebuffers(1, &g_shadowFbo);
    if (g_shadowTex) glDeleteTextures(1, &g_shadowTex);
    g_shadowFbo = g_shadowTex = 0;
    ReleaseShadowCasterShaders();
    PostFX::ReleaseAll();
    g_prevViewProj.clear();
}

} // namespace SceneRenderer
} // namespace BE
