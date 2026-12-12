// =============================================================================
//  AmbientOcclusion.glsl  -  Post Processing > Ambient Occlusion.
//  Pass 0 looks around each pixel in the depth buffer: the more nearby surfaces
//  hide it, the darker it gets. Pass 1 blurs that and darkens the picture.
// =============================================================================

#type vertex
#version 330 core
out vec2 vUV;
void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);   // one triangle covering the screen
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}

#type fragment
#version 330 core
#include "Include/BrickPost.glsl"
in vec2 vUV;
out vec4 FragColor;

uniform int       pp_Pass;
uniform float     pp_AORadius;       // meters
uniform float     pp_AOIntensity;
uniform sampler2D pp_AOTexture;

const int SAMPLES = 16;

float ComputeAO()
{
    if (texture(pp_Depth, vUV).r >= 1.0) return 1.0;            // sky
    vec3 P = PP_ViewPos(vUV);
    vec3 N = normalize(cross(dFdx(P), dFdy(P)));
    if (dot(N, P) > 0.0) N = -N;                                  // face the camera
    vec3 T = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0.0, 1.0, 0.0)) : cross(N, vec3(1.0, 0.0, 0.0)));
    vec3 B = cross(N, T);
    float spin = PP_Hash(floor(vUV * pp_Resolution)) * 6.2831853;
    float occlusion = 0.0;
    for (int i = 0; i < SAMPLES; ++i) {
        float t = (float(i) + 0.5) / float(SAMPLES);
        float a = spin + float(i) * 2.3999632;                    // golden angle spiral
        float r = sqrt(t);
        vec3 h = vec3(cos(a) * r, sin(a) * r, sqrt(max(0.0, 1.0 - t)));   // point in the half-sphere
        float scale = mix(0.15, 1.0, t * t);
        vec3 S = P + (T * h.x + B * h.y + N * h.z) * pp_AORadius * scale;
        vec4 clip = pp_Projection * vec4(S, 1.0);
        vec2 suv = clip.xy / clip.w * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.y < 0.0 || suv.x > 1.0 || suv.y > 1.0) continue;
        float sceneZ = PP_ViewPos(suv).z;
        float rangeCheck = smoothstep(0.0, 1.0, pp_AORadius / max(abs(P.z - sceneZ), 1e-4));
        occlusion += (sceneZ >= S.z + 0.02 ? 1.0 : 0.0) * rangeCheck;
    }
    return 1.0 - occlusion / float(SAMPLES);
}

void main()
{
    if (pp_Pass == 0) { FragColor = vec4(vec3(ComputeAO()), 1.0); return; }
    // 4x4 blur of the occlusion (hides the noise), then darken
    float ao = 0.0;
    for (int x = -2; x < 2; ++x)
        for (int y = -2; y < 2; ++y)
            ao += texture(pp_AOTexture, vUV + (vec2(x, y) + 0.5) * pp_TexelSize).r;
    ao = pow(clamp(ao / 16.0, 0.0, 1.0), pp_AOIntensity);
    FragColor = vec4(texture(pp_Source, vUV).rgb * ao, 1.0);
}
