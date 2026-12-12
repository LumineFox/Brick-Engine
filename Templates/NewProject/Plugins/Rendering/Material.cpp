#include "Rendering/Material.h"
#include "Core/Files.h"
#include "Rendering/RenderHooks.h"
#include "Scene/Scene.h"
#include "Graphics/Assets.h"
#include "Graphics/Texture.h"
#include "Graphics/Shader.h"
#include "Graphics/GL.h"
#include "Core/JsonReflect.h"
#include "Core/Log.h"
#include <sstream>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <memory>
#include <unordered_map>
#include <chrono>

namespace BE {

// ============================== shared .mat files ==============================
namespace MaterialFiles {
struct Entry { std::unique_ptr<Material> material; std::filesystem::file_time_type time; };
static std::unordered_map<std::string, Entry> g_files;
static std::unordered_map<std::string, bool>  g_failed;

static bool ReadInto(Material& m, const std::string& path)
{
    std::string inText_;   // the game archive first (built games), then the disk
    bool inFound_ = Files::ReadAll(path, inText_);
    std::istringstream in(inText_);
    if (!inFound_) return false;
    try { Json j = Json::parse(in); JsonReader r(j); m.ReflectData(r); return true; }
    catch (const std::exception& e) { Log::Error("Material file %s: %s", path.c_str(), e.what()); return false; }
}

Material* Get(const std::string& path)
{
    if (path.empty()) return nullptr;
    // look for edits about twice a second (not on every draw)
    static auto lastCheck = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    bool check = now - lastCheck > std::chrono::milliseconds(500);
    if (check) { lastCheck = now; g_failed.clear(); }

    auto it = g_files.find(path);
    if (it != g_files.end()) {
        if (check) {
            std::error_code ec;
            auto t = std::filesystem::last_write_time(path, ec);
            if (!ec && t != it->second.time) { it->second.time = t; ReadInto(*it->second.material, path); }
        }
        return it->second.material.get();
    }
    if (g_failed.count(path)) return nullptr;
    auto m = std::make_unique<Material>();
    if (!ReadInto(*m, path)) { g_failed[path] = true; Log::Warn("Can't read material file %s", path.c_str()); return nullptr; }
    std::error_code ec;
    Entry& e = g_files[path];
    e.time = std::filesystem::last_write_time(path, ec);
    e.material = std::move(m);
    return e.material.get();
}

static bool Write(const std::string& path, Material& m)
{
    Json j = Json::object();
    j["format"] = path.size() > 5 && path.compare(path.size() - 5, 5, ".pmat") == 0 ? "ParticleMaterial" : "Material";
    JsonWriter w(j);
    m.ReflectData(w);
    return Files::WriteAtomic(path, j.dump(2) + "\n");      // all or nothing
}

bool Save(const std::string& path)
{
    auto it = g_files.find(path);
    if (it == g_files.end()) return false;
    bool ok = Write(path, *it->second.material);
    std::error_code ec;
    it->second.time = std::filesystem::last_write_time(path, ec);   // our own write: don't reload it
    return ok;
}

bool Create(const std::string& path, const Material* from)
{
    Material m;
    if (from) { m.shaderPath = from->shaderPath; m.blendMode = from->blendMode; m.transparencyLayer = from->transparencyLayer; m.values = from->values; m.textures = from->textures; }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    return Write(path, m);
}
} // namespace MaterialFiles

const Material* Material::Resolved() const
{
    if (!materialFile.empty())
        if (const Material* shared = MaterialFiles::Get(materialFile)) return shared;
    return this;
}

Shader* Material::GetShader(bool skinned) const { return Assets::GetShader(Resolved()->shaderPath, skinned); }

uint64_t Material::SortKey(bool skinned) const
{
    const Material* m = Resolved();
    uint64_t shaderBits = (uint64_t)(uintptr_t)GetShader(skinned) & 0xFFFFFFFFull;
    uint64_t matBits = (uint64_t)(uintptr_t)m & 0xFFFFFFFFull;
    return (shaderBits << 32) | matBits;     // grouped by shader, then by material
}

void Material::MakeUnique()
{
    if (materialFile.empty()) return;
    if (const Material* shared = MaterialFiles::Get(materialFile)) {
        shaderPath = shared->shaderPath; blendMode = shared->blendMode; transparencyLayer = shared->transparencyLayer;
        values = shared->values; textures = shared->textures;
    }
    materialFile.clear();
}

bool Material::SaveAsFile(const std::string& path)
{
    if (!MaterialFiles::Create(path, Resolved())) return false;
    materialFile = path;
    return true;
}

vec4 Material::GetValue(const std::string& uniform, const vec4& fallback) const
{
    auto it = values.find(uniform);
    return it != values.end() ? it->second : fallback;
}

// Empty texture slot -> a neutral 1x1 texture chosen by the uniform's name
static Texture* DefaultTextureFor(const std::string& uniform)
{
    std::string n = uniform;
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (n.find("normal") != std::string::npos) return Texture::FlatNormal();
    if (n.find("emiss") != std::string::npos) return Texture::Black();   // no glow
    if (n.find("particle") != std::string::npos) return Texture::SoftParticle();   // particle shaders: a soft dot
    // height: white = "high everywhere" = no parallax offset
    return Texture::White();
}

// Skips setting up the same material + shader twice in a row during one render
// (bricks sharing a .mat are drawn one after another, see SortKey).
static const Material* s_lastMaterial = nullptr;
static unsigned int    s_lastProgram = 0;
static unsigned int    s_lastPass = 0;

void Material::Apply(const Material* m, Shader* shader)
{
    if (m) m = m->Resolved();
    if (m && shader->Program() == s_lastProgram && m == s_lastMaterial && RenderPassIndex() == s_lastPass) return;
    ApplyValues(shader, m ? &m->values : nullptr, m ? &m->textures : nullptr, m ? m->blendMode : Opaque);
    s_lastMaterial = m; s_lastProgram = shader->Program(); s_lastPass = RenderPassIndex();
}

void Material::ApplyValues(Shader* shader, const std::map<std::string, vec4>* values,
                           const std::map<std::string, std::string>* textures, int blendMode)
{
    s_lastMaterial = nullptr;          // texture units are about to change
    int unit = kFirstMaterialTextureUnit;
    for (const ShaderProperty& p : shader->Properties()) {
        if (p.type == ShaderProperty::Texture) {
            bool bound = false;
            if (textures) {
                auto it = textures->find(p.name);
                if (it != textures->end() && !it->second.empty())
                    bound = Assets::BindTexture(it->second, unit);   // an image or a Stream Texture (.stex)
            }
            if (!bound) DefaultTextureFor(p.name)->Bind(unit);
            shader->SetInt(p.name.c_str(), unit);
            ++unit;
            continue;
        }
        vec4 v = p.defaultValue;
        if (values) { auto it = values->find(p.name); if (it != values->end()) v = it->second; }
        switch (p.type) {
            case ShaderProperty::Float: shader->SetFloat(p.name.c_str(), v.x); break;
            case ShaderProperty::Vec2:  shader->SetVec2(p.name.c_str(), vec2(v)); break;
            case ShaderProperty::Vec3:  shader->SetVec3(p.name.c_str(), vec3(v)); break;
            default:                    shader->SetVec4(p.name.c_str(), v); break;
        }
    }
    shader->SetInt("be_BlendMode", blendMode);
    if (blendMode >= Transparent) SetBlendState(blendMode);
}

void Material::SetBlendState(int mode)
{
    if (mode == Additive)      glBlendFunc(GL_SRC_ALPHA, GL_ONE);         // adds light: black = invisible
    else if (mode == Multiply) glBlendFunc(GL_DST_COLOR, GL_ZERO);        // darkens: white = invisible
    else                       glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Material::Reflect(Reflector& r)
{
    bool inspector = !r.IsLoading() && !r.IsSaving();
    if (inspector && !GetBrick() && !materialFile.empty()) {     // the File Inspector editing a .mat
        if (Material* shared = MaterialFiles::Get(materialFile)) {
            bool before = r.changed; r.changed = false;
            shared->ReflectData(r);
            if (r.changed) MaterialFiles::Save(materialFile);
            r.changed = before || r.changed;
        }
        return;
    }
    r.Asset("Material File", materialFile, ".mat;.pmat");
    if (inspector && !materialFile.empty()) {
        Material* shared = MaterialFiles::Get(materialFile);
        if (!shared) { r.Info("Can't read that material file."); return; }
        int users = 0;
        if (Scene* s = GetScene())
            for (Brick* b : s->AllBricks()) if (auto* m = b->GetComponent<Material>()) if (m->materialFile == materialFile) ++users;
        r.Info((std::string("Shared material: ") + std::to_string(users) + (users == 1 ? " brick uses" : " bricks use") +
                " it. Changes here change the file and every brick using it.").c_str());
        bool before = r.changed;
        r.changed = false;
        shared->ReflectData(r);
        if (r.changed) MaterialFiles::Save(materialFile);
        r.changed = before || r.changed;
        if (r.Button("Make Unique (stop sharing)")) { MakeUnique(); r.changed = true; }
        return;
    }
    ReflectData(r);
    if (inspector && r.Button("Save as Material File")) {
        std::string name = GetBrick() ? GetBrick()->name : std::string("Material");
        for (auto& c : name) if (!std::isalnum((unsigned char)c) && c != '_' && c != '-') c = '_';
        std::string path = "Assets/Materials/" + name + ".mat";
        for (int i = 2; std::filesystem::exists(path); ++i) path = "Assets/Materials/" + name + "_" + std::to_string(i) + ".mat";
        if (SaveAsFile(path)) { Log::Info("Saved %s - drag it onto other bricks to share it", path.c_str()); r.changed = true; }
    }
}

void Material::ReflectData(Reflector& r)
{
    r.Asset("Shader", shaderPath, ".glsl");
    r.Enum("Blend Mode", blendMode, { "Opaque", "Cutout (alpha test)", "Transparent", "Additive (glow)", "Multiply (darken)" });
    if (blendMode >= Transparent || r.IsLoading() || r.IsSaving())
        r.Field("Transparency Layer", transparencyLayer, Tooltip("Transparent objects on higher layers draw over lower ones"));

    if (r.IsLoading()) {
        r.Properties("Values", values, {});
        r.Textures("Textures", textures, {});
    } else {
        Shader* shader = Assets::GetShader(shaderPath, false);
        r.Properties("Values", values, shader->Properties());
        r.Textures("Textures", textures, shader->Properties());
    }
}

REGISTER_COMPONENT(Material, "Rendering/Material")

} // namespace BE
