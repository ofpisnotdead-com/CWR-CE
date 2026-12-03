#pragma once

#include <Poseidon/Graphics/Core/SkinData.hpp>
#include <Poseidon/World/Simulation/Animation/RtAnimation.hpp>

namespace Poseidon
{

// Fills one SkinVertex per vertex from the level's normalized bone weights.
// A vertex without weights binds fully to `identitySlot`, the palette entry
// past the skeleton's bones. Fails when a bone does not fit the palette.
bool BuildSkinStream(const AnimationRTWeights& weights, int nVertex, int identitySlot, AutoArray<SkinVertex>& out);

// Sets face group bit `group` on every vertex of `sel`.
void MarkFaceGroup(AutoArray<SkinVertex>& stream, const NamedSelection& sel, int group);

// Packs `identitySlot` bones (identity past the end of `bones`) and the identity
// entry at `identitySlot`; returns the entry count.
int PackSkinPalette(const Matrix4Array& bones, int identitySlot, SkinBoneRows* out);

} // namespace Poseidon
