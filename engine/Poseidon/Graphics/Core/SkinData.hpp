#pragma once

#include <Poseidon/Foundation/Math/Math3D.hpp>

#include <cstdint>

namespace Poseidon
{

// Per-vertex skin stream. Weights keep the 1/128 units of AnimationRTPair, so
// the shader applies exactly the weights the CPU path applies.
struct SkinVertex
{
    uint8_t bone[4];
    uint8_t weight[4];
    uint8_t faceGroups;
    uint8_t pad[3];
};
static_assert(sizeof(SkinVertex) == 12, "SkinVertex is a 12-byte vertex attribute stream");

constexpr int SkinPaletteSlots = 128;
constexpr int SkinFaceGroups = 8;

// One palette entry: the bone's 3x4 transform as three std140 rows.
struct SkinBoneRows
{
    float row[3][4];
};

inline SkinBoneRows PackSkinBone(const Matrix4& bone)
{
    SkinBoneRows rows;
    for (int r = 0; r < 3; r++)
    {
        rows.row[r][0] = bone.DirectionAside()[r];
        rows.row[r][1] = bone.DirectionUp()[r];
        rows.row[r][2] = bone.Direction()[r];
        rows.row[r][3] = bone.Position()[r];
    }
    return rows;
}

// The vertex skinning of vsTransformSkinned, written in the subset GLSL and C++
// share: SkinGLSL compiles it as GLSL with OUT_VEC3 = `out vec3`, and the unit
// tests compile the same text as C++ against AnimationRT::ApplyMatrices.
#define POSEIDON_SKIN_VERTEX_FUNCTION(OUT_VEC3)                                                        \
    void skinVertex(vec3 p0, vec3 n0, OUT_VEC3 p, OUT_VEC3 n)                                          \
    {                                                                                                  \
        p = vec3(0.0);                                                                                 \
        n = vec3(0.0);                                                                                 \
        for (int k = 0; k < 4; k++)                                                                    \
        {                                                                                              \
            float w = skinWeights[k] * (1.0 / 128.0);                                                  \
            if (w > 0.0)                                                                               \
            {                                                                                          \
                int b = int(skinBones[k]) * 3;                                                         \
                vec4 r0 = skinBone[b];                                                                 \
                vec4 r1 = skinBone[b + 1];                                                             \
                vec4 r2 = skinBone[b + 2];                                                             \
                p += w * vec3(dot(r0.xyz, p0) + r0.w, dot(r1.xyz, p0) + r1.w, dot(r2.xyz, p0) + r2.w); \
                n += w * vec3(dot(r0.xyz, n0), dot(r1.xyz, n0), dot(r2.xyz, n0));                      \
            }                                                                                          \
        }                                                                                              \
        for (int g = 0; g < 8; g++)                                                                    \
        {                                                                                              \
            if ((skinFaceGroups & (1u << uint(g))) != 0u)                                              \
                p += skinFace[g].xyz;                                                                  \
        }                                                                                              \
    }

#define POSEIDON_SKIN_STRINGIFY_(...) #__VA_ARGS__
#define POSEIDON_SKIN_STRINGIFY(...) POSEIDON_SKIN_STRINGIFY_(__VA_ARGS__)

// Skin block (binding 5), the skin stream attributes and skinVertex().
inline constexpr char SkinGLSL[] = R"(
layout(std140) uniform Skin {
    vec4 skinFace[8];
    vec4 skinBone[3 * 128];
};

layout(location = 4) in uvec4 skinBones;
layout(location = 5) in vec4 skinWeights;
layout(location = 6) in uint skinFaceGroups;

)" POSEIDON_SKIN_STRINGIFY(POSEIDON_SKIN_VERTEX_FUNCTION(out vec3)) "\n";

} // namespace Poseidon
