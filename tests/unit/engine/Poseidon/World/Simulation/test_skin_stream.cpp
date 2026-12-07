#include <catch2/catch_test_macros.hpp>
#include <Poseidon/Graphics/Rendering/Shape/Shape.hpp>
#include <Poseidon/World/Simulation/Animation/SkinStream.hpp>

#include <string>
#include <vector>

using namespace Poseidon;

// skinVertex() compiled from the shader source, against just enough GLSL types.
namespace glsl
{
using uint = unsigned int;

struct vec3
{
    float x, y, z;
    explicit vec3(double v) : x(static_cast<float>(v)), y(static_cast<float>(v)), z(static_cast<float>(v)) {}
    vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    vec3& operator+=(const vec3& o)
    {
        x += o.x, y += o.y, z += o.z;
        return *this;
    }
};

inline vec3 operator*(float w, const vec3& v)
{
    return vec3(w * v.x, w * v.y, w * v.z);
}

inline float dot(const vec3& a, const vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

struct vec4
{
    vec3 xyz{0.0};
    float w = 0;
    float operator[](int i) const { return i == 0 ? xyz.x : i == 1 ? xyz.y : i == 2 ? xyz.z : w; }
};

struct uvec4
{
    uint v[4] = {};
    uint operator[](int i) const { return v[i]; }
};

vec4 skinFace[SkinFaceGroups];
vec4 skinBone[3 * SkinPaletteSlots];
uvec4 skinBones;
vec4 skinWeights;
uint skinFaceGroups;

POSEIDON_SKIN_VERTEX_FUNCTION(vec3&)
} // namespace glsl

namespace
{
void SkinVertexReference(const SkinVertex& v, const SkinBoneRows* palette, const Vector3* faceOffsets, Vector3Par p0,
                         Vector3Par n0, Vector3& p, Vector3& n)
{
    for (int i = 0; i < SkinPaletteSlots; i++)
    {
        for (int r = 0; r < 3; r++)
        {
            const float* row = palette[i].row[r];
            glsl::skinBone[i * 3 + r].xyz = glsl::vec3(row[0], row[1], row[2]);
            glsl::skinBone[i * 3 + r].w = row[3];
        }
    }
    for (int g = 0; g < SkinFaceGroups; g++)
        glsl::skinFace[g].xyz = glsl::vec3(faceOffsets[g][0], faceOffsets[g][1], faceOffsets[g][2]);
    for (int k = 0; k < 4; k++)
        glsl::skinBones.v[k] = v.bone[k];
    glsl::skinWeights.xyz = glsl::vec3(v.weight[0], v.weight[1], v.weight[2]);
    glsl::skinWeights.w = v.weight[3];
    glsl::skinFaceGroups = v.faceGroups;

    glsl::vec3 sp(0.0), sn(0.0);
    glsl::skinVertex(glsl::vec3(p0[0], p0[1], p0[2]), glsl::vec3(n0[0], n0[1], n0[2]), sp, sn);
    p = Vector3(sp.x, sp.y, sp.z);
    n = Vector3(sn.x, sn.y, sn.z);
}

constexpr int kBones = 6;

// Twelve vertices with 0..5 bone influences each, so normalization caps some
// at four and leaves one vertex unweighted.
Ref<LODShapeWithShadow> MakeSkinnedShape(Ref<Skeleton>& skeleton, WeightInfo& weights, bool oneBonePerVertex)
{
    constexpr int n = 12;
    Shape* level = new Shape();
    level->Init(n);
    for (int i = 0; i < n; i++)
    {
        level->SetPos(i) = Vector3(0.3f * i - 1.0f, 0.1f * (i % 5), 0.7f - 0.05f * i * i);
        Vector3 norm(0.2f * (i % 3) - 0.2f, 1.0f, 0.1f * i);
        norm.Normalize();
        level->SetNorm(i) = norm;
    }

    std::vector<std::vector<SelInfo>> points(kBones);
    for (int i = 0; i < n; i++)
    {
        if (oneBonePerVertex)
        {
            points[i % kBones].emplace_back(static_cast<VertexIndex>(i), static_cast<byte>(255));
            continue;
        }
        const int influences = i % kBones;
        for (int k = 0; k < influences; k++)
        {
            const int bone = (i + k) % kBones;
            points[bone].emplace_back(static_cast<VertexIndex>(i),
                                      static_cast<byte>(30 + (40 + 37 * k + 11 * i) % 200));
        }
    }

    skeleton = new Skeleton("skinTest");
    for (int b = 0; b < kBones; b++)
    {
        const std::string name = "bone" + std::to_string(b);
        skeleton->NewBone(name.c_str());
        level->AddNamedSel(
            NamedSelection(name.c_str(), points[b].data(), static_cast<int>(points[b].size()), nullptr, 0));
    }

    Ref<LODShapeWithShadow> lod = new LODShapeWithShadow();
    lod->AddShape(level, 1.0f);
    skeleton->Prepare(lod, weights);
    return lod;
}

Matrix4 MakeBone(int b)
{
    return Matrix4(1.0f + 0.1f * b, -0.15f * b, 0.1f, 0.5f * b, 0.2f * b, 0.9f, -0.2f * b, -0.25f * b, -0.1f, 0.05f * b,
                   1.1f, 0.125f + b);
}

bool Near(Vector3Par a, Vector3Par b)
{
    return (a - b).Size() < 1e-4f;
}

void CheckReferenceMatchesCpuSkinning(bool oneBonePerVertex)
{
    Ref<Skeleton> skeleton;
    WeightInfo weights;
    Ref<LODShapeWithShadow> lod = MakeSkinnedShape(skeleton, weights, oneBonePerVertex);
    Shape* level = lod->Level(0);
    REQUIRE(weights[0].IsSimple() == oneBonePerVertex);

    MATRIX_4_ARRAY(bones, 128);
    bones.Resize(kBones);
    for (int b = 0; b < kBones; b++)
        bones[b] = MakeBone(b);
    AnimationRT::ApplyMatrices(weights, lod, 0, bones);
    REQUIRE(level->OriginalPosValid());

    AutoArray<SkinVertex> stream;
    REQUIRE(BuildSkinStream(weights[0], level->NVertex(), kBones, stream));
    SkinBoneRows palette[SkinPaletteSlots];
    REQUIRE(PackSkinPalette(bones, kBones, palette) == kBones + 1);
    const Vector3 noFace[SkinFaceGroups] = {};

    int moved = 0;
    for (int i = 0; i < level->NVertex(); i++)
    {
        Vector3 pos, norm;
        SkinVertexReference(stream[i], palette, noFace, level->OrigPos(i), level->OrigNorm(i), pos, norm);
        CHECK(Near(pos, level->Pos(i)));
        CHECK(Near(norm, level->Norm(i)));
        if (!Near(level->Pos(i), level->OrigPos(i)))
            moved++;
    }
    CHECK(moved >= level->NVertex() - 2);
}
} // namespace

TEST_CASE("Skin stream reproduces CPU skinning with up to four bones per vertex", "[simulation][skinning]")
{
    CheckReferenceMatchesCpuSkinning(false);
}

TEST_CASE("Skin stream reproduces CPU skinning of one bone per vertex", "[simulation][skinning]")
{
    CheckReferenceMatchesCpuSkinning(true);
}

TEST_CASE("Unweighted vertices bind fully to the identity entry", "[simulation][skinning]")
{
    Ref<Skeleton> skeleton;
    WeightInfo weights;
    Ref<LODShapeWithShadow> lod = MakeSkinnedShape(skeleton, weights, false);
    REQUIRE(weights[0][0].Size() == 0);

    AutoArray<SkinVertex> stream;
    REQUIRE(BuildSkinStream(weights[0], lod->Level(0)->NVertex(), kBones, stream));
    CHECK(stream[0].bone[0] == kBones);
    CHECK(stream[0].weight[0] == 128);
    CHECK(stream[0].weight[1] == 0);

    for (int i = 1; i < stream.Size(); i++)
    {
        int sum = 0;
        for (int k = 0; k < 4; k++)
            sum += stream[i].weight[k];
        CHECK(sum == 128);
    }
}

TEST_CASE("Skin stream rejects bones past the palette", "[simulation][skinning]")
{
    Ref<Skeleton> skeleton;
    WeightInfo weights;
    Ref<LODShapeWithShadow> lod = MakeSkinnedShape(skeleton, weights, false);

    AutoArray<SkinVertex> stream;
    CHECK_FALSE(BuildSkinStream(weights[0], lod->Level(0)->NVertex(), kBones - 1, stream));
    CHECK_FALSE(BuildSkinStream(weights[0], lod->Level(0)->NVertex(), SkinPaletteSlots, stream));
}

TEST_CASE("Face groups add their offsets after skinning", "[simulation][skinning]")
{
    Ref<Skeleton> skeleton;
    WeightInfo weights;
    Ref<LODShapeWithShadow> lod = MakeSkinnedShape(skeleton, weights, false);
    Shape* level = lod->Level(0);

    MATRIX_4_ARRAY(bones, 128);
    bones.Resize(kBones);
    for (int b = 0; b < kBones; b++)
        bones[b] = MakeBone(b);
    AnimationRT::ApplyMatrices(weights, lod, 0, bones);

    const SelInfo lipPoints[] = {SelInfo(3, 255), SelInfo(4, 255), SelInfo(7, 255)};
    const SelInfo mouthPoints[] = {SelInfo(4, 255), SelInfo(9, 255)};
    const NamedSelection lip("lip", lipPoints, 3, nullptr, 0);
    const NamedSelection mouth("mouth", mouthPoints, 2, nullptr, 0);
    Vector3 offsets[SkinFaceGroups] = {};
    offsets[1] = Vector3(0, -0.02f, 0);
    offsets[6] = Vector3(0.01f, 0, 0.003f);
    for (int i = 0; i < lip.Size(); i++)
        level->SetPos(lip[i]) += offsets[1];
    for (int i = 0; i < mouth.Size(); i++)
        level->SetPos(mouth[i]) += offsets[6];

    AutoArray<SkinVertex> stream;
    REQUIRE(BuildSkinStream(weights[0], level->NVertex(), kBones, stream));
    MarkFaceGroup(stream, lip, 1);
    MarkFaceGroup(stream, mouth, 6);
    CHECK(stream[4].faceGroups == ((1u << 1) | (1u << 6)));
    CHECK(stream[5].faceGroups == 0);

    SkinBoneRows palette[SkinPaletteSlots];
    PackSkinPalette(bones, kBones, palette);
    for (int i = 0; i < level->NVertex(); i++)
    {
        Vector3 pos, norm;
        SkinVertexReference(stream[i], palette, offsets, level->OrigPos(i), level->OrigNorm(i), pos, norm);
        CHECK(Near(pos, level->Pos(i)));
    }
}

TEST_CASE("Palette entries hold the bone transform as three rows", "[simulation][skinning]")
{
    const Matrix4 bone = MakeBone(3);
    const SkinBoneRows rows = PackSkinBone(bone);
    const Vector3 p(0.4f, -1.5f, 2.0f);
    const Vector3 expected = bone * p;
    for (int r = 0; r < 3; r++)
    {
        const float got = rows.row[r][0] * p[0] + rows.row[r][1] * p[1] + rows.row[r][2] * p[2] + rows.row[r][3];
        CHECK(std::abs(got - expected[r]) < 1e-5f);
    }

    MATRIX_4_ARRAY(bones, 128);
    bones.Resize(2);
    bones[0] = bone;
    bones[1] = bone;
    SkinBoneRows palette[SkinPaletteSlots];
    CHECK(PackSkinPalette(bones, 4, palette) == 5);
    for (int slot = 2; slot <= 4; slot++)
    {
        CHECK(palette[slot].row[0][0] == 1.0f);
        CHECK(palette[slot].row[1][1] == 1.0f);
        CHECK(palette[slot].row[2][2] == 1.0f);
        CHECK(palette[slot].row[0][3] == 0.0f);
    }
}
