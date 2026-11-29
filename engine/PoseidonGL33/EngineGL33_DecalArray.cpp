#include <PoseidonGL33/EngineGL33.hpp>
#include <PoseidonGL33/GL33BindCache.hpp>
#include <PoseidonGL33/GL33DecalArray.hpp>
#include <PoseidonGL33/TextureGL33.hpp>
#include <Poseidon/Graphics/Core/MipmapLayout.hpp>

#include <string>
#include <vector>

using namespace Poseidon;

EngineGL33::DecalLayerGL33 EngineGL33::FindDecalLayer(TextureGL33* frame)
{
    DecalLayerGL33 found;
    if (!frame || !frame->IsAnimated())
        return found;
    const int count = frame->AnimationLength();
    TextureGL33* first = static_cast<TextureGL33*>(frame->GetAnimation(0));
    if (count < 2 || !first)
        return found;

    const std::string key = first->Name();
    auto it = _decalArrays.find(key);
    if (it == _decalArrays.end())
        it = _decalArrays.emplace(key, BuildDecalArray(frame)).first;
    if (!it->second)
        return found;

    for (int i = 0; i < count; i++)
    {
        if (frame->GetAnimation(i) == frame)
        {
            found.texture = it->second;
            found.key = first;
            found.layer = i;
            break;
        }
    }
    return found;
}

unsigned int EngineGL33::BuildDecalArray(TextureGL33* frame)
{
    static int maxLayers = 0;
    if (!maxLayers)
    {
        GLint v = 0;
        glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &v);
        maxLayers = v > 0 ? v : 256;
    }

    const int count = frame->AnimationLength();
    std::vector<TextureGL33*> frames(count);
    std::vector<DecalFrameShape> shapes(count);
    for (int i = 0; i < count; i++)
    {
        TextureGL33* tex = static_cast<TextureGL33*>(frame->GetAnimation(i));
        if (!tex)
            return 0;
        tex->LoadHeaders();
        if (!tex->_src || tex->_nMipmaps <= 0)
            return 0;
        frames[i] = tex;
        shapes[i].width = tex->_mipmaps[0]._w;
        shapes[i].height = tex->_mipmaps[0]._h;
        shapes[i].levels = tex->_nMipmaps;
        shapes[i].format = UploadFormatForTextureGL33(tex->_mipmaps[0].DstFormat(), false);
        shapes[i].interpolated = tex->_interpolate != nullptr;
    }
    if (!CanStackDecalFrames(shapes.data(), count, maxLayers))
        return 0;

    const PacFormat format = static_cast<PacFormat>(shapes[0].format);
    const int width = shapes[0].width, height = shapes[0].height, levels = shapes[0].levels;
    TextureDescGL33 desc;
    InitGLPixelFormat(desc, format, true);

    GLuint array = 0;
    glGenTextures(1, &array);
    GL33Bind::ActiveUnit(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, array);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    for (int level = 0; level < levels; level++)
    {
        const int lw = width >> level, lh = height >> level;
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
        TextureGL33* tex = frames[layer];
        for (int level = 0; level < levels; level++)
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
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, levels - 1);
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
}
