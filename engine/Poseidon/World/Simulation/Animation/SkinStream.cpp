#include <Poseidon/World/Simulation/Animation/SkinStream.hpp>

namespace Poseidon
{

bool BuildSkinStream(const AnimationRTWeights& weights, int nVertex, int identitySlot, AutoArray<SkinVertex>& out)
{
    if (identitySlot < 0 || identitySlot >= SkinPaletteSlots)
    {
        return false;
    }
    out.Realloc(nVertex);
    out.Resize(nVertex);
    for (int i = 0; i < nVertex; i++)
    {
        SkinVertex& v = out[i];
        v = SkinVertex{};
        const AnimationRTWeight& wg = weights[i];
        if (wg.Size() == 0)
        {
            v.bone[0] = static_cast<uint8_t>(identitySlot);
            v.weight[0] = static_cast<uint8_t>(WeightScale);
            continue;
        }
        for (int k = 0; k < wg.Size(); k++)
        {
            const int bone = wg[k].GetSel();
            if (bone < 0 || bone >= identitySlot)
            {
                return false;
            }
            v.bone[k] = static_cast<uint8_t>(bone);
            v.weight[k] = wg[k]._weight;
        }
    }
    return true;
}

void MarkFaceGroup(AutoArray<SkinVertex>& stream, const NamedSelection& sel, int group)
{
    for (int i = 0; i < sel.Size(); i++)
    {
        const int index = sel[i];
        if (index >= 0 && index < stream.Size())
        {
            stream[index].faceGroups |= static_cast<uint8_t>(1u << group);
        }
    }
}

int PackSkinPalette(const Matrix4Array& bones, int identitySlot, SkinBoneRows* out)
{
    for (int i = 0; i < identitySlot; i++)
    {
        out[i] = PackSkinBone(i < bones.Size() ? bones[i] : MIdentity);
    }
    out[identitySlot] = PackSkinBone(MIdentity);
    return identitySlot + 1;
}

} // namespace Poseidon
