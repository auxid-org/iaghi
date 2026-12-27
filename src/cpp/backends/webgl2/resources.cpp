// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <algorithm>
#include <cstring>
#include <functional>
#include <utility>

// The extensions need the types of the first.
#include <GLES3/gl3.h>

#include <GLES2/gl2ext.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <webgl/webgl2.h>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

module iaghi.webgl2;

import auxid;
import iaghi.types;
import iaghi.backend;

AU_PROFILE(trusted, "it calls the C functions of WebGL, and only Device and Commands use it, which check first");

namespace iaghi::backend
{
  using namespace au;

  namespace
  {
    constexpr u64 STORAGE_ROW_SIZE = WEBGL2_STORAGE_WIDTH * 16;

    [[nodiscard]] auto has_any(BufferUsage usage, BufferUsage flags) -> bool
    {
      return (usage & flags) != BufferUsage{};
    }

    // Makes all of `descs`, or none.
    template<typename Handle, typename Desc, typename Make, typename Destroy>
    auto make_all(Span<const Desc> descs, Span<Handle *const> out, Make make, Destroy destroy) -> Result<void>
    {
      for (usize i = 0; i < descs.size(); ++i)
      {
        auto made = make(descs[i]);
        if (made.is_err())
        {
          for (usize j = 0; j < i; ++j)
          {
            destroy(*out[j]);
            *out[j] = {};
          }
          return fail(std::move(made).unwrap_err());
        }
        *out[i] = made.unwrap();
      }
      return {};
    }

    auto swap_red_and_blue(Span<u8> texels) -> void
    {
      for (usize i = 0; i + 3 < texels.size(); i += 4)
        std::swap(texels[i], texels[i + 2]);
    }

    auto make_buffer(WebGL2Device &device, const BufferDesc &desc) -> Result<Buffer>
    {
      const bool is_storage = has_any(desc.usage, BufferUsage::StaticStorage | BufferUsage::FrameBoundStorage |
                                                      BufferUsage::DynamicOffsetStorage);
      const bool is_uniform = has_any(desc.usage, BufferUsage::StaticUniform | BufferUsage::FrameBoundUniform |
                                                      BufferUsage::DynamicOffsetUniform);
      const bool is_vertex = has_any(desc.usage, BufferUsage::Vertex);
      const bool is_index = has_any(desc.usage, BufferUsage::Index);
      const bool is_indirect = has_any(desc.usage, BufferUsage::Indirect);
      if (is_index && (is_vertex || is_uniform || is_storage))
        return fail(Status::Unsupported, "on WebGL 2, an index buffer cannot be anything else");
      if (is_storage && (is_vertex || is_uniform))
        return fail(Status::Unsupported, "on WebGL 2, a storage buffer cannot be a vertex or uniform buffer");

      WebGL2Buffer buffer;
      buffer.size = desc.size_bytes;
      buffer.allocated_size = (desc.size_bytes + 15) & ~15ULL;
      buffer.target = is_index ? GL_ELEMENT_ARRAY_BUFFER : (is_uniform ? GL_UNIFORM_BUFFER : GL_ARRAY_BUFFER);
      if (is_storage)
      {
        const u64 row_count = (buffer.allocated_size + STORAGE_ROW_SIZE - 1) / STORAGE_ROW_SIZE;
        if (row_count > static_cast<u64>(device.max_texture_size))
          return fail(Status::LimitExceeded, "a storage buffer has at most {} bytes with WebGL 2 here",
                      static_cast<u64>(device.max_texture_size) * STORAGE_ROW_SIZE);
        buffer.allocated_size = row_count * STORAGE_ROW_SIZE;
        glActiveTexture(GL_TEXTURE0);
        glGenTextures(1, &buffer.texture);
        glBindTexture(GL_TEXTURE_2D, buffer.texture);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32UI, WEBGL2_STORAGE_WIDTH, static_cast<GLsizei>(row_count));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      }
      if (is_storage || is_indirect)
        buffer.bytes.resize(static_cast<usize>(buffer.allocated_size), 0u);
      if (is_vertex || is_index || is_uniform || (!is_storage && !is_indirect))
      {
        // The vertex array would remember an index buffer.
        glBindVertexArray(0);
        glGenBuffers(1, &buffer.handle);
        glBindBuffer(buffer.target, buffer.handle);
        glBufferData(buffer.target, static_cast<GLsizeiptr>(buffer.allocated_size), nullptr,
                     desc.cpu_visible ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
      }
      if (auto checked = device.check("making a buffer"); checked.is_err())
      {
        buffer.destroy();
        return fail(std::move(checked).unwrap_err());
      }
      return to_handle<Buffer>(keep(std::move(buffer)));
    }

    [[nodiscard]] auto target_of(ImageType type) -> GLenum
    {
      switch (type)
      {
      case ImageType::Image2D:
        return GL_TEXTURE_2D;
      case ImageType::Image3D:
        return GL_TEXTURE_3D;
      case ImageType::Cube:
        return GL_TEXTURE_CUBE_MAP;
      case ImageType::Array2D:
        return GL_TEXTURE_2D_ARRAY;
      }
      return GL_TEXTURE_2D;
    }

    [[nodiscard]] auto extension_of(Format format) -> const char *
    {
      switch (format)
      {
      case Format::Bc1RgbUnormBlock:
      case Format::Bc1RgbaUnormBlock:
      case Format::Bc2UnormBlock:
      case Format::Bc3UnormBlock:
        return "WEBGL_compressed_texture_s3tc";
      case Format::Bc1RgbSrgbBlock:
      case Format::Bc1RgbaSrgbBlock:
      case Format::Bc2SrgbBlock:
      case Format::Bc3SrgbBlock:
        return "WEBGL_compressed_texture_s3tc_srgb";
      case Format::Bc5UnormBlock:
      case Format::Bc5SnormBlock:
        return "EXT_texture_compression_rgtc";
      default:
        return nullptr;
      }
    }

    auto make_image(WebGL2Device &device, const ImageDesc &desc) -> Result<Image>
    {
      if ((desc.usage & ImageUsage::Storage) != ImageUsage{})
        return fail(Status::Unsupported, "WebGL 2 has no storage images");
      const WebGL2Format format = webgl2_format_of(desc.format);
      if (format.internal == 0)
        return fail(Status::Unsupported, "WebGL 2 has no images of this format");
      if (const char *extension = extension_of(desc.format);
          extension && !emscripten_webgl_enable_extension(device.context, extension))
        return fail(Status::Unsupported, "this GPU has no {}, which the format needs", extension);

      WebGL2Image image{
          .target = target_of(desc.type),
          .format = desc.format,
          .width = desc.width,
          .height = desc.height,
          .depth_or_layers = desc.type == ImageType::Image3D ? desc.depth : desc.array_layers,
          .mip_level_count = desc.mip_levels,
      };
      glActiveTexture(GL_TEXTURE0);
      glGenTextures(1, &image.handle);
      glBindTexture(image.target, image.handle);
      const auto levels = static_cast<GLsizei>(desc.mip_levels);
      const auto width = static_cast<GLsizei>(desc.width);
      const auto height = static_cast<GLsizei>(desc.height);
      if (image.target == GL_TEXTURE_2D || image.target == GL_TEXTURE_CUBE_MAP)
        glTexStorage2D(image.target, levels, format.internal, width, height);
      else
        glTexStorage3D(image.target, levels, format.internal, width, height,
                       static_cast<GLsizei>(image.depth_or_layers));
      // For a shader that reads it without a sampler. Depths and whole numbers cannot be mixed.
      glTexParameteri(image.target, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST);
      glTexParameteri(image.target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      if (auto checked = device.check("making an image"); checked.is_err())
      {
        glDeleteTextures(1, &image.handle);
        return fail(std::move(checked).unwrap_err());
      }
      return to_handle<Image>(keep(image));
    }

    auto upload(WebGL2Device &device, const WebGL2Image &image, const u8 *data, bool generate_mip_maps) -> Result<void>
    {
      const WebGL2Format format = webgl2_format_of(image.format);
      const bool is_flat = image.target == GL_TEXTURE_2D || image.target == GL_TEXTURE_CUBE_MAP;
      const bool is_compressed = iaghi::is_compressed_format(image.format);
      if (!is_compressed && format.layout == 0)
        return fail(Status::Unsupported, "WebGL 2 cannot fill an image of this format");
      const bool makes_mip_maps = generate_mip_maps && image.mip_level_count > 1;
      if (makes_mip_maps && !format.has_mip_map_maker)
        return fail(Status::Unsupported, "WebGL 2 cannot make mip levels for this format");

      glActiveTexture(GL_TEXTURE0);
      glBindTexture(image.target, image.handle);
      const u32 level_count = is_compressed ? image.mip_level_count : 1;
      for (u32 layer = 0; layer < image.depth_or_layers; ++layer)
      {
        for (u32 level = 0; level < level_count; ++level)
        {
          const u32 width = std::max(1u, image.width >> level);
          const u32 height = std::max(1u, image.height >> level);
          const usize size = is_compressed
                                 ? static_cast<usize>((width + 3) / 4) * ((height + 3) / 4) *
                                       iaghi::get_compressed_format_block_size(image.format)
                                 : static_cast<usize>(width) * height * iaghi::get_format_byte_size(image.format);
          const auto w = static_cast<GLsizei>(width);
          const auto h = static_cast<GLsizei>(height);
          const auto l = static_cast<GLint>(level);
          const auto z = static_cast<GLint>(layer);
          const GLenum face =
              image.target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + layer : image.target;
          Vec<u8> swapped;
          const u8 *source = data;
          if (format.is_bgra)
          {
            swapped.resize(size);
            std::memcpy(swapped.data(), data, size);
            swap_red_and_blue(Span<u8>(swapped.data(), swapped.size()));
            source = swapped.data();
          }
          if (is_compressed && is_flat)
            glCompressedTexSubImage2D(face, l, 0, 0, w, h, format.internal, static_cast<GLsizei>(size), source);
          else if (is_compressed)
            glCompressedTexSubImage3D(face, l, 0, 0, z, w, h, 1, format.internal, static_cast<GLsizei>(size), source);
          else if (is_flat)
            glTexSubImage2D(face, l, 0, 0, w, h, format.layout, format.type, source);
          else
            glTexSubImage3D(face, l, 0, 0, z, w, h, 1, format.layout, format.type, source);
          data += size;
        }
      }
      if (makes_mip_maps)
        glGenerateMipmap(image.target);
      return device.check("filling an image");
    }
  } // namespace

  auto webgl2_format_of(Format format) -> WebGL2Format
  {
    switch (format)
    {
    case Format::R8Unorm:
      return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, true};
    case Format::R8G8B8A8Unorm:
      return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, true};
    case Format::R8G8B8A8Srgb:
      return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, true};
    case Format::B8G8R8A8Unorm:
      return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, true, true};
    case Format::B8G8R8A8Srgb:
      return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, true, true};
    case Format::R32Uint:
      return {GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT};
    case Format::R32Float:
      return {GL_R32F, GL_RED, GL_FLOAT};
    case Format::R32G32Float:
      return {GL_RG32F, GL_RG, GL_FLOAT};
    case Format::R32G32B32A32Float:
      return {GL_RGBA32F, GL_RGBA, GL_FLOAT};
    case Format::D16Unorm:
      return {GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT};
    case Format::D32Sfloat:
      return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT};
    case Format::D16UnormS8Uint:
    case Format::D24UnormS8Uint:
      return {GL_DEPTH24_STENCIL8};
    case Format::D32SfloatS8Uint:
      return {GL_DEPTH32F_STENCIL8};
    case Format::Bc1RgbUnormBlock:
    case Format::Bc1RgbaUnormBlock:
      return {GL_COMPRESSED_RGBA_S3TC_DXT1_EXT};
    case Format::Bc1RgbSrgbBlock:
    case Format::Bc1RgbaSrgbBlock:
      return {GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT};
    case Format::Bc2UnormBlock:
      return {GL_COMPRESSED_RGBA_S3TC_DXT3_EXT};
    case Format::Bc2SrgbBlock:
      return {GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT};
    case Format::Bc3UnormBlock:
      return {GL_COMPRESSED_RGBA_S3TC_DXT5_EXT};
    case Format::Bc3SrgbBlock:
      return {GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT};
    case Format::Bc5UnormBlock:
      return {GL_COMPRESSED_RED_GREEN_RGTC2_EXT};
    case Format::Bc5SnormBlock:
      return {GL_COMPRESSED_SIGNED_RED_GREEN_RGTC2_EXT};
    case Format::Undefined:
    case Format::R32G32B32Float:
      return {};
    }
    return {};
  }

  auto WebGL2Buffer::write(u64 offset, Span<const u8> source) -> void
  {
    if (!bytes.empty())
    {
      std::memcpy(bytes.data() + offset, source.data(), source.size());
      const bool was_clean = dirty_begin == dirty_end;
      dirty_begin = was_clean ? offset : std::min(dirty_begin, offset);
      dirty_end = was_clean ? offset + source.size() : std::max(dirty_end, offset + source.size());
    }
    if (handle != 0)
    {
      glBindVertexArray(0);
      glBindBuffer(target, handle);
      glBufferSubData(target, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(source.size()), source.data());
    }
  }

  auto WebGL2Buffer::read(u64 offset, Span<u8> out) const -> void
  {
    if (!bytes.empty())
    {
      std::memcpy(out.data(), bytes.data() + offset, out.size());
      return;
    }
    glBindVertexArray(0);
    glBindBuffer(target, handle);
    glGetBufferSubData(target, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(out.size()), out.data());
  }

  auto WebGL2Buffer::update_texture() -> void
  {
    if (dirty_begin == dirty_end)
      return;
    const u64 first = dirty_begin / STORAGE_ROW_SIZE;
    const u64 last = (dirty_end + STORAGE_ROW_SIZE - 1) / STORAGE_ROW_SIZE;
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, static_cast<GLint>(first), WEBGL2_STORAGE_WIDTH,
                    static_cast<GLsizei>(last - first), GL_RGBA_INTEGER, GL_UNSIGNED_INT,
                    bytes.data() + first * STORAGE_ROW_SIZE);
    dirty_begin = dirty_end = 0;
  }

  auto WebGL2Buffer::destroy() -> void
  {
    glDeleteBuffers(1, &handle);
    glDeleteTextures(1, &texture);
    handle = texture = 0;
  }

  auto WebGL2Backend::create_buffers(Device device, Span<const BufferDesc> descs, Span<Buffer *const> out_handles)
      -> Result<void>
  {
    auto &dev = *reinterpret_cast<WebGL2Device *>(device);
    dev.make_current();
    return make_all(
        descs, out_handles, [&](const BufferDesc &desc) { return make_buffer(dev, desc); },
        [&](Buffer made) { destroy_buffers(device, Span<const Buffer>(&made, 1)); });
  }

  auto WebGL2Backend::destroy_buffers(Device device, Span<const Buffer> handles) -> void
  {
    reinterpret_cast<WebGL2Device *>(device)->make_current();
    for (const Buffer handle : handles)
    {
      if (is_null(handle))
        continue;
      auto *buffer = reinterpret_cast<WebGL2Buffer *>(handle);
      buffer->destroy();
      drop(buffer);
    }
  }

  auto WebGL2Backend::write_buffer(Device device, Buffer buffer, u64 offset, Span<const u8> bytes) -> Result<bool>
  {
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    dev->make_current();
    reinterpret_cast<WebGL2Buffer *>(buffer)->write(offset, bytes);
    AU_TRY_DISCARD(dev->check("writing into a buffer"));
    return true;
  }

  auto WebGL2Backend::read_buffer(Device device, Buffer buffer, u64 offset, Span<u8> out) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGL2Device *>(device);
    dev->make_current();
    reinterpret_cast<const WebGL2Buffer *>(buffer)->read(offset, out);
    return dev->check("reading a buffer");
  }

  auto WebGL2Backend::create_images(Device device, Span<const ImageDesc> descs, Span<Image *const> out_handles)
      -> Result<void>
  {
    auto &dev = *reinterpret_cast<WebGL2Device *>(device);
    dev.make_current();
    return make_all(
        descs, out_handles, [&](const ImageDesc &desc) { return make_image(dev, desc); },
        [&](Image made) { destroy_images(device, Span<const Image>(&made, 1)); });
  }

  auto WebGL2Backend::destroy_images(Device device, Span<const Image> handles) -> void
  {
    reinterpret_cast<WebGL2Device *>(device)->make_current();
    for (const Image handle : handles)
    {
      if (is_null(handle))
        continue;
      auto *image = reinterpret_cast<WebGL2Image *>(handle);
      glDeleteTextures(1, &image->handle);
      drop(image);
    }
  }

  auto WebGL2Backend::upload_image_data(Device device, Span<const Image> handles, Span<const u8 *const> image_data,
                                        bool generate_mip_maps) -> Result<void>
  {
    auto &dev = *reinterpret_cast<WebGL2Device *>(device);
    dev.make_current();
    for (usize i = 0; i < handles.size(); ++i)
      AU_TRY_DISCARD(upload(dev, *reinterpret_cast<const WebGL2Image *>(handles[i]), image_data[i], generate_mip_maps));
    return {};
  }

  auto WebGL2Backend::create_samplers(Device device, Span<const SamplerDesc> descs, Span<Sampler *const> out_handles)
      -> Result<void>
  {
    reinterpret_cast<WebGL2Device *>(device)->make_current();
    for (usize i = 0; i < descs.size(); ++i)
    {
      const bool is_linear = descs[i].linear_filter != 0;
      const GLint wrap = descs[i].repeat_uv ? GL_REPEAT : GL_CLAMP_TO_EDGE;
      WebGL2Sampler sampler;
      glGenSamplers(1, &sampler.handle);
      glSamplerParameteri(sampler.handle, GL_TEXTURE_MAG_FILTER, is_linear ? GL_LINEAR : GL_NEAREST);
      glSamplerParameteri(sampler.handle, GL_TEXTURE_MIN_FILTER,
                          is_linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST);
      glSamplerParameteri(sampler.handle, GL_TEXTURE_WRAP_S, wrap);
      glSamplerParameteri(sampler.handle, GL_TEXTURE_WRAP_T, wrap);
      glSamplerParameteri(sampler.handle, GL_TEXTURE_WRAP_R, wrap);
      *out_handles[i] = to_handle<Sampler>(keep(sampler));
    }
    return {};
  }

  auto WebGL2Backend::destroy_samplers(Device device, Span<const Sampler> handles) -> void
  {
    reinterpret_cast<WebGL2Device *>(device)->make_current();
    for (const Sampler handle : handles)
    {
      if (is_null(handle))
        continue;
      auto *sampler = reinterpret_cast<WebGL2Sampler *>(handle);
      glDeleteSamplers(1, &sampler->handle);
      drop(sampler);
    }
  }
} // namespace iaghi::backend
