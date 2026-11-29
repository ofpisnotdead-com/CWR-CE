#include <PoseidonGL33/EngineGL33.hpp>
#include <PoseidonGL33/GL33BindCache.hpp>
#include <PoseidonGL33/GL33DecalArray.hpp>
#include <PoseidonGL33/TextureGL33.hpp>
#include <Poseidon/Graphics/Core/MipmapLayout.hpp>

#include <string>
#include <vector>

using namespace Poseidon;

namespace
{
int MaxArrayLayers()
{
    static int maxLayers = 0;
    if (!maxLayers)
    {
        GLint v = 0;
        glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &v);
        maxLayers = v > 0 ? v : 256;
    }
    return maxLayers;
}
} // namespace

bool EngineGL33::ReadFrameShape(TextureGL33* tex, DecalFrameShape& shape)
{
    if (!tex)
        return false;
    tex->LoadHeaders();
    if (!tex->_src || tex->_nMipmaps <= 0)
        return false;
    shape.width = tex->_mipmaps[0]._w;
    shape.height = tex->_mipmaps[0]._h;
    shape.levels = tex->_nMipmaps;
    shape.format = UploadFormatForTextureGL33(tex->_mipmaps[0].DstFormat(), false);
    shape.interpolated = tex->_interpolate != nullptr;
    return true;
}

bool EngineGL33::IsNormalScreenShader(int specFlags)
{
    const render::RenderPassDescriptor d =
        render::BuildRenderPassDescriptor(render::SplitLegacy(specFlags), PassContext(PipelineVertexInput::Screen));
    return d.shader == render::ShaderFamily::Normal;
}

EngineGL33::DecalLayerGL33 EngineGL33::FindDecalLayer(TextureGL33* frame, int specFlags)
{
    DecalLayerGL33 found;
    if (!frame)
        return found;

    auto stacked = _stackedTextures.find(frame);
    if (stacked != _stackedTextures.end() && stacked->second.name == frame->Name())
    {
        if (IsNormalScreenShader(specFlags))
        {
            found.texture = stacked->second.texture;
            found.layer = stacked->second.layer;
        }
        return found;
    }

    if (!frame->IsAnimated())
        return found;
    const int count = frame->AnimationLength();
    TextureGL33* first = static_cast<TextureGL33*>(frame->GetAnimation(0));
    if (count < 2 || !first)
        return found;

    const std::string key = first->Name();
    auto it = _decalArrays.find(key);
    if (it == _decalArrays.end())
        it = _decalArrays.emplace(key, BuildDecalArray(frame)).first;
    if (!it->second || !IsNormalScreenShader(specFlags))
        return found;

    for (int i = 0; i < count; i++)
    {
        if (frame->GetAnimation(i) == frame)
        {
            found.texture = it->second;
            found.layer = i;
            break;
        }
    }
    return found;
}

unsigned int EngineGL33::StampDecalLayer(TLVertex* vertices, int count, const MipInfo& mip, int specFlags)
{
    const DecalLayerGL33 stack =
        _decalRun ? FindDecalLayer(static_cast<TextureGL33*>(mip._texture), specFlags) : DecalLayerGL33{};
    for (int i = 0; i < count; i++)
    {
        vertices[i].t1.u = static_cast<float>(stack.layer);
        vertices[i].t1.v = 0;
    }
    return stack.texture;
}

unsigned int EngineGL33::BuildDecalArray(TextureGL33* frame)
{
    const int count = frame->AnimationLength();
    std::vector<TextureGL33*> frames(count);
    std::vector<DecalFrameShape> shapes(count);
    for (int i = 0; i < count; i++)
    {
        frames[i] = static_cast<TextureGL33*>(frame->GetAnimation(i));
        if (!ReadFrameShape(frames[i], shapes[i]))
            return 0;
    }
    if (!CanStackDecalFrames(shapes.data(), count, MaxArrayLayers()))
        return 0;
    return BuildTextureArray(frames);
}

void EngineGL33::RegisterTextureStack(Texture* const* textures, int count)
{
    std::vector<TextureGL33*> candidates;
    std::vector<DecalFrameShape> shapes;
    for (int i = 0; i < count; i++)
    {
        TextureGL33* tex = static_cast<TextureGL33*>(textures[i]);
        if (!tex)
            continue;
        auto known = _stackedTextures.find(tex);
        if (known != _stackedTextures.end() && known->second.name == tex->Name())
            continue;
        DecalFrameShape shape;
        if (!ReadFrameShape(tex, shape))
            continue;
        candidates.push_back(tex);
        shapes.push_back(shape);
    }

    for (const auto& group : GroupStackableTextures(shapes, MaxArrayLayers()))
    {
        std::vector<TextureGL33*> layers;
        for (int index : group)
            layers.push_back(candidates[static_cast<size_t>(index)]);
        const unsigned int array = BuildTextureArray(layers);
        if (!array)
            continue;
        _stackArrays.push_back(array);
        for (size_t layer = 0; layer < layers.size(); layer++)
            _stackedTextures[layers[layer]] = {layers[layer]->Name(), array, static_cast<int>(layer)};
    }
}

unsigned int EngineGL33::BuildTextureArray(const std::vector<TextureGL33*>& layers)
{
    DecalFrameShape shape;
    if (layers.empty() || !ReadFrameShape(layers[0], shape))
        return 0;
    const int count = static_cast<int>(layers.size());
    const PacFormat format = static_cast<PacFormat>(shape.format);
    TextureDescGL33 desc;
    InitGLPixelFormat(desc, format, true);

    GLuint array = 0;
    glGenTextures(1, &array);
    GL33Bind::ActiveUnit(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, array);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    for (int level = 0; level < shape.levels; level++)
    {
        const int lw = shape.width >> level, lh = shape.height >> level;
        const auto lay = render::mipmap::ComputeLayout(format, lw, lh);
        if (desc.compressed)
            glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY, level, desc.internalFormat, lw, lh, count, 0,
                                   lay.dataSize * count, nullptr);
        else
            glTexImage3D(GL_TEXTURE_2D_ARRAY, level, desc.internalFormat, lw, lh, count, 0, desc.pixelFormat,
                         desc.pixelType, nullptr);
    }

    std::vector<char> buf;
    for (int layer = 0; layer < count; layer++)
    {
        TextureGL33* tex = layers[layer];
        for (int level = 0; level < shape.levels; level++)
        {
            PacLevelMem mip = tex->_mipmaps[level];
            if (mip.DstFormat() != format)
                mip.SetDestFormat(format, 8);
            const auto lay = render::mipmap::ComputeLayout(format, mip._w, mip._h);
            if (static_cast<int>(buf.size()) < lay.dataSize)
                buf.resize(lay.dataSize);
            tex->_src->GetMipmapData(buf.data(), mip, level);
            if (desc.compressed)
                glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, layer, mip._w, mip._h, 1,
                                          desc.internalFormat, lay.dataSize, buf.data());
            else
                glTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, layer, mip._w, mip._h, 1, desc.pixelFormat,
                                desc.pixelType, buf.data());
        }
    }

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, shape.levels - 1);
    if (format == PacAI88)
    {
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_SWIZZLE_R, GL_RED);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_SWIZZLE_G, GL_RED);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_SWIZZLE_B, GL_RED);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_SWIZZLE_A, GL_GREEN);
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return array;
}

void EngineGL33::ReleaseDecalArrays()
{
    for (const auto& entry : _decalArrays)
    {
        if (entry.second)
            glDeleteTextures(1, &entry.second);
    }
    _decalArrays.clear();
    for (unsigned int array : _stackArrays)
        glDeleteTextures(1, &array);
    _stackArrays.clear();
    _stackedTextures.clear();
}
