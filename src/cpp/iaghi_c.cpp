// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#include <iaghi/iaghi.h>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

#include <utility>

import auxid;
import auxid.capi;
import iaghi;
import iaghi.utils;

AU_PROFILE(trusted, "the border to C: it checks every pointer for null, and believes what iaghi.h asks of the caller, "
                    "such as that a list has as many elements as its count says");

namespace capi = au::capi;
using au::Status;

struct IaghiError
{
  Status status;
  au::String message;
};

struct IaghiDevice
{
  iaghi::Device value;
};

// Belongs to a frame, or to one call of iaghi_device_execute().
struct AU_LIFETIME(a) IaghiCommands
{
  iaghi::Commands *AU_IN(a) target = nullptr;
  // A mistake that only the C API can make, such as an unknown number for an enum.
  au::Option<au::Error> error{};
};

struct IaghiFrame
{
  iaghi::Frame value;
  IaghiCommands commands{};
};

namespace
{
  static_assert(static_cast<au::i32>(Status::Ok) == IAGHI_STATUS_OK);
  static_assert(static_cast<au::i32>(Status::InvalidArgument) == IAGHI_STATUS_INVALID_ARGUMENT);
  static_assert(static_cast<au::i32>(Status::OutOfMemory) == IAGHI_STATUS_OUT_OF_MEMORY);
  static_assert(static_cast<au::i32>(Status::IoError) == IAGHI_STATUS_IO_ERROR);
  static_assert(static_cast<au::i32>(Status::Unsupported) == IAGHI_STATUS_UNSUPPORTED);
  static_assert(static_cast<au::i32>(Status::ParseError) == IAGHI_STATUS_PARSE_ERROR);
  static_assert(static_cast<au::i32>(Status::LimitExceeded) == IAGHI_STATUS_LIMIT_EXCEEDED);
  static_assert(static_cast<au::i32>(Status::ValidationFailed) == IAGHI_STATUS_VALIDATION_FAILED);
  static_assert(static_cast<au::i32>(Status::Cancelled) == IAGHI_STATUS_CANCELLED);
  static_assert(static_cast<au::i32>(Status::Internal) == IAGHI_STATUS_INTERNAL);
  static_assert(static_cast<au::i32>(Status::NotFound) == IAGHI_STATUS_NOT_FOUND);
  static_assert(static_cast<au::i32>(Status::Timeout) == IAGHI_STATUS_TIMEOUT);
  static_assert(static_cast<au::i32>(Status::Closed) == IAGHI_STATUS_CLOSED);
  static_assert(static_cast<au::i32>(Status::PermissionDenied) == IAGHI_STATUS_PERMISSION_DENIED);
  static_assert(static_cast<au::i32>(Status::AlreadyExists) == IAGHI_STATUS_ALREADY_EXISTS);
  static_assert(static_cast<au::i32>(Status::InvalidState) == IAGHI_STATUS_INVALID_STATE);
  static_assert(static_cast<au::i32>(Status::Failed) == IAGHI_STATUS_FAILED);

  auto report(const au::Error &error, IaghiError **out_error) -> IaghiStatus
  {
    const Status status = error.status();
    if (out_error != nullptr)
      *out_error = capi::make_handle<IaghiError>(
          IaghiError{status, error.message.has_value() ? error.message->clone() : error.describe()});
    return static_cast<IaghiStatus>(status);
  }

  // Every function starts with this, so that nobody reads what was there before.
  template<typename T> auto clear(T *out) -> void
  {
    if (out != nullptr)
      *out = T{};
  }

  auto null_argument(au::StringView name, IaghiError **out_error) -> IaghiStatus
  {
    return report(au::Error::with_status(Status::InvalidArgument, au::String::format("{} is NULL", name)), out_error);
  }

  // Gives the value to the caller in a handle, or reports the error.
  template<typename Handle, typename Value>
  auto hand_over(au::Result<Value> &&result, Handle **out, IaghiError **out_error) -> IaghiStatus
  {
    if (result.is_err())
      return report(result.unwrap_err(), out_error);
    *out = capi::make_handle<Handle>(std::move(result).unwrap());
    return IAGHI_STATUS_OK;
  }

  [[maybe_unused]] auto text_of(const char *text) -> au::StringView
  {
    return text == nullptr ? au::StringView() : au::StringView(text);
  }

  // The library logs, and only threads that Auxid knows have a logger. The threads of a C program are set up here,
  // once.
  auto prepare_thread() -> void
  {
    thread_local bool is_ready = false;
    if (is_ready)
      return;
    is_ready = true;
    if (!au::auxid::is_thread_initialized())
      au::auxid::initialize_worker_thread();
  }

  static_assert(static_cast<int>(iaghi::ImageUsage::Sampled) == IAGHI_IMAGE_USAGE_SAMPLED);
  static_assert(static_cast<int>(iaghi::ImageUsage::Storage) == IAGHI_IMAGE_USAGE_STORAGE);
  static_assert(static_cast<int>(iaghi::ImageUsage::ColorTarget) == IAGHI_IMAGE_USAGE_COLOR_TARGET);
  static_assert(static_cast<int>(iaghi::ImageUsage::DepthTarget) == IAGHI_IMAGE_USAGE_DEPTH_TARGET);
  static_assert(static_cast<int>(iaghi::ImageUsage::TransferSrc) == IAGHI_IMAGE_USAGE_TRANSFER_SRC);
  static_assert(static_cast<int>(iaghi::ImageUsage::TransferDst) == IAGHI_IMAGE_USAGE_TRANSFER_DST);
  static_assert(static_cast<int>(iaghi::Format::Undefined) == IAGHI_FORMAT_UNDEFINED);
  static_assert(static_cast<int>(iaghi::Format::R8Unorm) == IAGHI_FORMAT_R8_UNORM);
  static_assert(static_cast<int>(iaghi::Format::R8G8B8A8Unorm) == IAGHI_FORMAT_R8G8B8A8_UNORM);
  static_assert(static_cast<int>(iaghi::Format::R8G8B8A8Srgb) == IAGHI_FORMAT_R8G8B8A8_SRGB);
  static_assert(static_cast<int>(iaghi::Format::B8G8R8A8Srgb) == IAGHI_FORMAT_B8G8R8A8_SRGB);
  static_assert(static_cast<int>(iaghi::Format::B8G8R8A8Unorm) == IAGHI_FORMAT_B8G8R8A8_UNORM);
  static_assert(static_cast<int>(iaghi::Format::R32Uint) == IAGHI_FORMAT_R32_UINT);
  static_assert(static_cast<int>(iaghi::Format::R32Float) == IAGHI_FORMAT_R32_FLOAT);
  static_assert(static_cast<int>(iaghi::Format::R32G32Float) == IAGHI_FORMAT_R32G32_FLOAT);
  static_assert(static_cast<int>(iaghi::Format::R32G32B32Float) == IAGHI_FORMAT_R32G32B32_FLOAT);
  static_assert(static_cast<int>(iaghi::Format::R32G32B32A32Float) == IAGHI_FORMAT_R32G32B32A32_FLOAT);
  static_assert(static_cast<int>(iaghi::Format::D16Unorm) == IAGHI_FORMAT_D16_UNORM);
  static_assert(static_cast<int>(iaghi::Format::D16UnormS8Uint) == IAGHI_FORMAT_D16_UNORM_S8_UINT);
  static_assert(static_cast<int>(iaghi::Format::D24UnormS8Uint) == IAGHI_FORMAT_D24_UNORM_S8_UINT);
  static_assert(static_cast<int>(iaghi::Format::D32Sfloat) == IAGHI_FORMAT_D32_SFLOAT);
  static_assert(static_cast<int>(iaghi::Format::D32SfloatS8Uint) == IAGHI_FORMAT_D32_SFLOAT_S8_UINT);
  static_assert(static_cast<int>(iaghi::Format::Bc1RgbUnormBlock) == IAGHI_FORMAT_BC1_RGB_UNORM_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc1RgbSrgbBlock) == IAGHI_FORMAT_BC1_RGB_SRGB_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc1RgbaUnormBlock) == IAGHI_FORMAT_BC1_RGBA_UNORM_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc1RgbaSrgbBlock) == IAGHI_FORMAT_BC1_RGBA_SRGB_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc2UnormBlock) == IAGHI_FORMAT_BC2_UNORM_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc2SrgbBlock) == IAGHI_FORMAT_BC2_SRGB_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc3UnormBlock) == IAGHI_FORMAT_BC3_UNORM_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc3SrgbBlock) == IAGHI_FORMAT_BC3_SRGB_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc5UnormBlock) == IAGHI_FORMAT_BC5_UNORM_BLOCK);
  static_assert(static_cast<int>(iaghi::Format::Bc5SnormBlock) == IAGHI_FORMAT_BC5_SNORM_BLOCK);
  static_assert(static_cast<int>(iaghi::ImageType::Image2D) == IAGHI_IMAGE_TYPE_IMAGE_2D);
  static_assert(static_cast<int>(iaghi::ImageType::Image3D) == IAGHI_IMAGE_TYPE_IMAGE_3D);
  static_assert(static_cast<int>(iaghi::ImageType::Cube) == IAGHI_IMAGE_TYPE_CUBE);
  static_assert(static_cast<int>(iaghi::ImageType::Array2D) == IAGHI_IMAGE_TYPE_ARRAY_2D);
  static_assert(static_cast<int>(iaghi::ShaderStage::Vertex) == IAGHI_SHADER_STAGE_VERTEX);
  static_assert(static_cast<int>(iaghi::ShaderStage::Fragment) == IAGHI_SHADER_STAGE_FRAGMENT);
  static_assert(static_cast<int>(iaghi::ShaderStage::Compute) == IAGHI_SHADER_STAGE_COMPUTE);
  static_assert(static_cast<int>(iaghi::BufferUsage::Vertex) == IAGHI_BUFFER_USAGE_VERTEX);
  static_assert(static_cast<int>(iaghi::BufferUsage::Index) == IAGHI_BUFFER_USAGE_INDEX);
  static_assert(static_cast<int>(iaghi::BufferUsage::StaticUniform) == IAGHI_BUFFER_USAGE_STATIC_UNIFORM);
  static_assert(static_cast<int>(iaghi::BufferUsage::StaticStorage) == IAGHI_BUFFER_USAGE_STATIC_STORAGE);
  static_assert(static_cast<int>(iaghi::BufferUsage::FrameBoundUniform) == IAGHI_BUFFER_USAGE_FRAME_BOUND_UNIFORM);
  static_assert(static_cast<int>(iaghi::BufferUsage::FrameBoundStorage) == IAGHI_BUFFER_USAGE_FRAME_BOUND_STORAGE);
  static_assert(static_cast<int>(iaghi::BufferUsage::DynamicOffsetUniform) ==
                IAGHI_BUFFER_USAGE_DYNAMIC_OFFSET_UNIFORM);
  static_assert(static_cast<int>(iaghi::BufferUsage::DynamicOffsetStorage) ==
                IAGHI_BUFFER_USAGE_DYNAMIC_OFFSET_STORAGE);
  static_assert(static_cast<int>(iaghi::BufferUsage::TransferSrc) == IAGHI_BUFFER_USAGE_TRANSFER_SRC);
  static_assert(static_cast<int>(iaghi::BufferUsage::TransferDst) == IAGHI_BUFFER_USAGE_TRANSFER_DST);
  static_assert(static_cast<int>(iaghi::BufferUsage::Indirect) == IAGHI_BUFFER_USAGE_INDIRECT);
  static_assert(static_cast<int>(iaghi::ResourceState::Undefined) == IAGHI_RESOURCE_STATE_UNDEFINED);
  static_assert(static_cast<int>(iaghi::ResourceState::GeneralRead) == IAGHI_RESOURCE_STATE_GENERAL_READ);
  static_assert(static_cast<int>(iaghi::ResourceState::GeneralWrite) == IAGHI_RESOURCE_STATE_GENERAL_WRITE);
  static_assert(static_cast<int>(iaghi::ResourceState::ColorTarget) == IAGHI_RESOURCE_STATE_COLOR_TARGET);
  static_assert(static_cast<int>(iaghi::ResourceState::DepthTarget) == IAGHI_RESOURCE_STATE_DEPTH_TARGET);
  static_assert(static_cast<int>(iaghi::ResourceState::Present) == IAGHI_RESOURCE_STATE_PRESENT);
  static_assert(static_cast<int>(iaghi::BindingType::UniformBuffer) == IAGHI_BINDING_TYPE_UNIFORM_BUFFER);
  static_assert(static_cast<int>(iaghi::BindingType::StorageBuffer) == IAGHI_BINDING_TYPE_STORAGE_BUFFER);
  static_assert(static_cast<int>(iaghi::BindingType::DynamicUniformBuffer) ==
                IAGHI_BINDING_TYPE_DYNAMIC_UNIFORM_BUFFER);
  static_assert(static_cast<int>(iaghi::BindingType::DynamicStorageBuffer) ==
                IAGHI_BINDING_TYPE_DYNAMIC_STORAGE_BUFFER);
  static_assert(static_cast<int>(iaghi::BindingType::SampledImage) == IAGHI_BINDING_TYPE_SAMPLED_IMAGE);
  static_assert(static_cast<int>(iaghi::BindingType::StorageImage) == IAGHI_BINDING_TYPE_STORAGE_IMAGE);
  static_assert(static_cast<int>(iaghi::BindingType::Sampler) == IAGHI_BINDING_TYPE_SAMPLER);
  static_assert(static_cast<int>(iaghi::BindingType::CombinedImageSampler) ==
                IAGHI_BINDING_TYPE_COMBINED_IMAGE_SAMPLER);
  static_assert(static_cast<int>(iaghi::InputRate::Vertex) == IAGHI_INPUT_RATE_VERTEX);
  static_assert(static_cast<int>(iaghi::InputRate::Instance) == IAGHI_INPUT_RATE_INSTANCE);
  static_assert(static_cast<int>(iaghi::PolygonMode::Fill) == IAGHI_POLYGON_MODE_FILL);
  static_assert(static_cast<int>(iaghi::PolygonMode::Line) == IAGHI_POLYGON_MODE_LINE);
  static_assert(static_cast<int>(iaghi::PolygonMode::Point) == IAGHI_POLYGON_MODE_POINT);
  static_assert(static_cast<int>(iaghi::CullMode::None) == IAGHI_CULL_MODE_NONE);
  static_assert(static_cast<int>(iaghi::CullMode::Back) == IAGHI_CULL_MODE_BACK);
  static_assert(static_cast<int>(iaghi::CullMode::Front) == IAGHI_CULL_MODE_FRONT);
  static_assert(static_cast<int>(iaghi::BlendMode::Opaque) == IAGHI_BLEND_MODE_OPAQUE);
  static_assert(static_cast<int>(iaghi::BlendMode::Alpha) == IAGHI_BLEND_MODE_ALPHA);
  static_assert(static_cast<int>(iaghi::BlendMode::Premultiplied) == IAGHI_BLEND_MODE_PREMULTIPLIED);
  static_assert(static_cast<int>(iaghi::BlendMode::Additive) == IAGHI_BLEND_MODE_ADDITIVE);
  static_assert(static_cast<int>(iaghi::BlendMode::Multiply) == IAGHI_BLEND_MODE_MULTIPLY);
  static_assert(static_cast<int>(iaghi::BlendMode::Modulate) == IAGHI_BLEND_MODE_MODULATE);
  static_assert(static_cast<int>(iaghi::PrimitiveType::PointList) == IAGHI_PRIMITIVE_TYPE_POINT_LIST);
  static_assert(static_cast<int>(iaghi::PrimitiveType::LineList) == IAGHI_PRIMITIVE_TYPE_LINE_LIST);
  static_assert(static_cast<int>(iaghi::PrimitiveType::LineStrip) == IAGHI_PRIMITIVE_TYPE_LINE_STRIP);
  static_assert(static_cast<int>(iaghi::PrimitiveType::TriangleList) == IAGHI_PRIMITIVE_TYPE_TRIANGLE_LIST);
  static_assert(static_cast<int>(iaghi::PrimitiveType::TriangleStrip) == IAGHI_PRIMITIVE_TYPE_TRIANGLE_STRIP);
  static_assert(static_cast<int>(iaghi::IndexType::U16) == IAGHI_INDEX_TYPE_U16);
  static_assert(static_cast<int>(iaghi::IndexType::U32) == IAGHI_INDEX_TYPE_U32);

  template<typename C, typename Cpp> auto give(au::Result<Cpp> &&result, C *out, IaghiError **out_error) -> IaghiStatus
  {
    if (result.is_err())
      return report(result.unwrap_err(), out_error);
    *out = C{result.unwrap().value};
    return IAGHI_STATUS_OK;
  }

  auto done(const au::Result<void> &result, IaghiError **out_error) -> IaghiStatus
  {
    return result.is_ok() ? IAGHI_STATUS_OK : report(result.unwrap_err(), out_error);
  }

  auto bytes(const void *data, au::u64 size) -> au::Span<const au::u8>
  {
    return au::Span<const au::u8>(static_cast<const au::u8 *>(data), data == nullptr ? 0 : size);
  }

  auto writable_bytes(void *data, au::u64 size) -> au::Span<au::u8>
  {
    return au::Span<au::u8>(static_cast<au::u8 *>(data), data == nullptr ? 0 : size);
  }

  template<typename T> auto list(const T *data, au::u32 count) -> au::Span<const T>
  {
    return au::Span<const T>(data, data == nullptr ? 0 : count);
  }

  // C can pass any number for an enum. The numbers go from 0 to the last one.
  template<typename Enum> auto to_enum(au::i32 value, Enum last, au::StringView name) -> au::Result<Enum>
  {
    if (value < 0 || value > static_cast<au::i32>(last))
      return au::fail(Status::InvalidArgument, "{} has the unknown value {}", name, value);
    return static_cast<Enum>(value);
  }

  template<typename Enum> auto to_flags(au::u32 value, au::u32 all, au::StringView name) -> au::Result<Enum>
  {
    if ((value & ~all) != 0)
      return au::fail(Status::InvalidArgument, "{} has unknown bits: {:#x}", name, value);
    return static_cast<Enum>(value);
  }

  auto to_format(IaghiFormat value) -> au::Result<iaghi::Format>
  {
    return to_enum(value, iaghi::Format::Bc5SnormBlock, "the format");
  }

  auto to_stages(IaghiShaderStage value) -> au::Result<iaghi::ShaderStage>
  {
    return to_flags<iaghi::ShaderStage>(
        value, IAGHI_SHADER_STAGE_VERTEX | IAGHI_SHADER_STAGE_FRAGMENT | IAGHI_SHADER_STAGE_COMPUTE, "the stage");
  }

  auto to_state(IaghiResourceState value) -> au::Result<iaghi::ResourceState>
  {
    return to_enum(value, iaghi::ResourceState::Present, "the resource state");
  }

  // What the caller's header knows, or the defaults for NULL.
  template<typename T> auto read_options(const T *in, const T &defaults) -> au::Result<T>
  {
    if (in == nullptr)
      return defaults;
    T out;
    if (!capi::read_struct(in, out))
      return au::fail(Status::InvalidArgument, "struct_size is not set: get the options from their _init function");
    return out;
  }

  auto create_device(const IaghiDeviceOptions *in) -> au::Result<iaghi::Device>
  {
    const auto options = AU_TRY(read_options(in, iaghi_device_options_init()));
    return iaghi::Device::create({
        .app_name = text_of(options.app_name),
        .has_validation = options.has_validation,
        .width = options.width,
        .height = options.height,
        .surface = {.create = options.create_surface, .user_data = options.user_data},
        .max_uniform_buffer_count = options.max_uniform_buffer_count,
        .max_storage_buffer_count = options.max_storage_buffer_count,
        .max_sampled_image_count = options.max_sampled_image_count,
        .max_storage_image_count = options.max_storage_image_count,
        .max_sampler_count = options.max_sampler_count,
    });
  }

  auto create_buffer(iaghi::Device &device, const IaghiBufferOptions *in) -> au::Result<iaghi::Buffer>
  {
    const auto options = AU_TRY(read_options(in, iaghi_buffer_options_init()));
    return device.create_buffer({
        .size = options.size,
        .usage = AU_TRY(to_flags<iaghi::BufferUsage>(options.usage, 0x7FF, "the buffer usage")),
        .is_cpu_visible = options.is_cpu_visible,
        .data = bytes(options.data, options.data_size),
        .name = text_of(options.name),
    });
  }

  auto create_image(iaghi::Device &device, const IaghiImageOptions *in) -> au::Result<iaghi::Image>
  {
    const auto options = AU_TRY(read_options(in, iaghi_image_options_init()));
    return device.create_image({
        .width = options.width,
        .height = options.height,
        .depth = options.depth,
        .layer_count = options.layer_count,
        .mip_level_count = options.mip_level_count,
        .format = AU_TRY(to_format(options.format)),
        .type = AU_TRY(to_enum(options.type, iaghi::ImageType::Array2D, "the image type")),
        .usage = AU_TRY(to_flags<iaghi::ImageUsage>(options.usage, 0x3F, "the image usage")),
        .name = text_of(options.name),
    });
  }

  auto create_sampler(iaghi::Device &device, const IaghiSamplerOptions *in) -> au::Result<iaghi::Sampler>
  {
    const auto options = AU_TRY(read_options(in, iaghi_sampler_options_init()));
    return device.create_sampler(
        {.is_linear = options.is_linear, .is_repeating = options.is_repeating, .name = text_of(options.name)});
  }

  auto create_binding_layout(iaghi::Device &device, au::Span<const IaghiBindingLayoutEntry> in)
      -> au::Result<iaghi::BindingLayout>
  {
    au::Vec<iaghi::BindingLayoutEntry> entries;
    entries.reserve(in.size());
    for (const IaghiBindingLayoutEntry &entry : in)
      entries.push_back({
          .binding = entry.binding,
          .count = entry.count,
          .stages = AU_TRY(to_stages(entry.stages)),
          .type = AU_TRY(to_enum(entry.type, iaghi::BindingType::CombinedImageSampler, "the binding type")),
          .is_bindless = entry.is_bindless,
          .is_read_only = entry.is_read_only,
          .is_depth_image = entry.is_depth_image,
      });
    return device.create_binding_layout(entries);
  }

  auto to_layouts(const IaghiBindingLayout *data, au::u32 count) -> au::Vec<iaghi::BindingLayout>
  {
    au::Vec<iaghi::BindingLayout> layouts;
    layouts.reserve(count);
    for (const IaghiBindingLayout layout : list(data, count))
      layouts.push_back({layout.value});
    return layouts;
  }

  auto to_ranges(const IaghiPushConstantRange *data, au::u32 count) -> au::Result<au::Vec<iaghi::PushConstantRange>>
  {
    au::Vec<iaghi::PushConstantRange> ranges;
    ranges.reserve(count);
    for (const IaghiPushConstantRange &range : list(data, count))
      ranges.push_back({.offset = range.offset, .size = range.size, .stages = AU_TRY(to_stages(range.stages))});
    return ranges;
  }

  auto create_graphics_pipeline(iaghi::Device &device, const IaghiGraphicsPipelineOptions *in)
      -> au::Result<iaghi::Pipeline>
  {
    const auto options = AU_TRY(read_options(in, iaghi_graphics_pipeline_options_init()));
    au::Vec<iaghi::Format> color_formats;
    for (const IaghiFormat format : list(options.color_formats, options.color_format_count))
      color_formats.push_back(AU_TRY(to_format(format)));
    au::Vec<iaghi::VertexBinding> vertex_bindings;
    for (const IaghiVertexBinding &binding : list(options.vertex_bindings, options.vertex_binding_count))
      vertex_bindings.push_back(
          {.binding = binding.binding,
           .stride = binding.stride,
           .input_rate = AU_TRY(to_enum(binding.input_rate, iaghi::InputRate::Instance, "the input rate"))});
    au::Vec<iaghi::VertexAttribute> vertex_attributes;
    for (const IaghiVertexAttribute &attribute : list(options.vertex_attributes, options.vertex_attribute_count))
      vertex_attributes.push_back({.location = attribute.location,
                                   .binding = attribute.binding,
                                   .format = AU_TRY(to_format(attribute.format)),
                                   .offset = attribute.offset});
    const auto layouts = to_layouts(options.binding_layouts, options.binding_layout_count);
    const auto ranges = AU_TRY(to_ranges(options.push_constant_ranges, options.push_constant_range_count));
    return device.create_graphics_pipeline({
        .vertex_shader = {options.vertex_shader.value},
        .fragment_shader = {options.fragment_shader.value},
        .color_formats = color_formats,
        .depth_format = AU_TRY(to_format(options.depth_format)),
        .has_depth_test = options.has_depth_test,
        .cull_mode = AU_TRY(to_enum(options.cull_mode, iaghi::CullMode::Front, "the cull mode")),
        .blend_mode = AU_TRY(to_enum(options.blend_mode, iaghi::BlendMode::Modulate, "the blend mode")),
        .polygon_mode = AU_TRY(to_enum(options.polygon_mode, iaghi::PolygonMode::Point, "the polygon mode")),
        .primitive_type =
            AU_TRY(to_enum(options.primitive_type, iaghi::PrimitiveType::TriangleStrip, "the primitive type")),
        .binding_layouts = layouts,
        .vertex_bindings = vertex_bindings,
        .vertex_attributes = vertex_attributes,
        .push_constant_ranges = ranges,
    });
  }

  auto create_compute_pipeline(iaghi::Device &device, const IaghiComputePipelineOptions *in)
      -> au::Result<iaghi::Pipeline>
  {
    const auto options = AU_TRY(read_options(in, iaghi_compute_pipeline_options_init()));
    const auto layouts = to_layouts(options.binding_layouts, options.binding_layout_count);
    const auto ranges = AU_TRY(to_ranges(options.push_constant_ranges, options.push_constant_range_count));
    return device.create_compute_pipeline(
        {.compute_shader = {options.compute_shader.value}, .binding_layouts = layouts, .push_constant_ranges = ranges});
  }

  auto begin_render_pass(iaghi::Commands &commands, const IaghiRenderPassOptions *in) -> au::Result<void>
  {
    const auto options = AU_TRY(read_options(in, iaghi_render_pass_options_init()));
    au::Vec<iaghi::ColorAttachment> colors;
    for (const IaghiColorAttachment &color : list(options.colors, options.color_count))
      colors.push_back(
          {.image = {color.image.value},
           .clear_color = {color.clear_color[0], color.clear_color[1], color.clear_color[2], color.clear_color[3]},
           .is_cleared = color.is_cleared,
           .is_stored = color.is_stored});
    iaghi::RenderPassOptions pass{.width = options.width, .height = options.height, .colors = colors};
    if (options.depth != nullptr)
      pass.depth = iaghi::DepthAttachment{.image = {options.depth->image.value},
                                          .clear_depth = options.depth->clear_depth,
                                          .is_cleared = options.depth->is_cleared,
                                          .is_stored = options.depth->is_stored};
    commands.begin_render_pass(pass);
    return {};
  }

  auto record_barrier(iaghi::Commands &commands, au::Span<const IaghiBufferBarrier> in_buffers,
                      au::Span<const IaghiImageBarrier> in_images) -> au::Result<void>
  {
    au::Vec<iaghi::BufferBarrier> buffers;
    for (const IaghiBufferBarrier &barrier : in_buffers)
      buffers.push_back({.buffer = {barrier.buffer.value},
                         .before = AU_TRY(to_state(barrier.before)),
                         .after = AU_TRY(to_state(barrier.after))});
    au::Vec<iaghi::ImageBarrier> images;
    for (const IaghiImageBarrier &barrier : in_images)
      images.push_back({.image = {barrier.image.value},
                        .before = AU_TRY(to_state(barrier.before)),
                        .after = AU_TRY(to_state(barrier.after)),
                        .first_mip_level = barrier.first_mip_level,
                        .mip_level_count = barrier.mip_level_count,
                        .first_layer = barrier.first_layer,
                        .layer_count = barrier.layer_count});
    commands.barrier(buffers, images);
    return {};
  }

  // Whether to go on, which is not so after a mistake.
  auto is_recording(const IaghiCommands &commands) -> bool
  {
    return commands.target != nullptr && !commands.error.has_value();
  }

  // Keeps the first mistake.
  auto keep(IaghiCommands &commands, au::Result<void> &&result) -> void
  {
    if (result.is_err() && !commands.target->error().has_value())
      commands.error = std::move(result).unwrap_err();
  }

  auto read_rgba_options(const IaghiRgbaImageOptions *in) -> au::Result<iaghi::utils::RgbaImageOptions>
  {
    const auto options = AU_TRY(read_options(in, iaghi_rgba_image_options_init()));
    return iaghi::utils::RgbaImageOptions{.format = AU_TRY(to_format(options.format)),
                                          .has_mip_maps = options.has_mip_maps,
                                          .name = text_of(options.name)};
  }
} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Version, status and errors

uint32_t iaghi_version(void)
{
  return IAGHI_HEADER_VERSION;
}

IaghiStatus iaghi_check_version(uint32_t header_version)
{
  return capi::is_compatible(header_version, IAGHI_HEADER_VERSION) ? IAGHI_STATUS_OK : IAGHI_STATUS_UNSUPPORTED;
}

const char *iaghi_status_name(IaghiStatus status)
{
  return au::status_name(static_cast<Status>(status));
}

IaghiStatus iaghi_error_get_status(const IaghiError *error)
{
  return error == nullptr ? IAGHI_STATUS_OK : static_cast<IaghiStatus>(error->status);
}

IaghiText iaghi_error_get_message(const IaghiError *error)
{
  return error == nullptr ? IaghiText{"", 0} : capi::to_c_text<IaghiText>(error->message);
}

AU_NEEDS_TRUSTED("the handle is null, or came from this library and is not used again")

void iaghi_error_destroy(IaghiError *error)
{
  capi::destroy_handle(error);
}

void iaghi_set_panic_hook(IaghiPanicHook hook)
{
  au::set_panic_hook(hook);
}

// ---------------------------------------------------------------------------------------------------------------------
// Values

bool iaghi_format_is_depth(IaghiFormat format)
{
  const auto known = to_format(format);
  return known.is_ok() ? iaghi::is_depth_format(known.unwrap()) : false;
}

bool iaghi_format_is_compressed(IaghiFormat format)
{
  const auto known = to_format(format);
  return known.is_ok() ? iaghi::is_compressed_format(known.unwrap()) : false;
}

uint32_t iaghi_format_get_block_size(IaghiFormat format)
{
  const auto known = to_format(format);
  return known.is_ok() ? iaghi::get_compressed_format_block_size(known.unwrap()) : 0;
}

uint32_t iaghi_format_get_byte_size(IaghiFormat format)
{
  const auto known = to_format(format);
  return known.is_ok() ? iaghi::get_format_byte_size(known.unwrap()) : 0;
}

uint32_t iaghi_mip_level_count_of(uint32_t width, uint32_t height, uint32_t depth)
{
  return iaghi::mip_level_count_of(width, height, depth);
}

// ---------------------------------------------------------------------------------------------------------------------
// Device

IaghiStatus iaghi_device_create(const IaghiDeviceOptions *options, IaghiDevice **out_device, IaghiError **out_error)
{
  prepare_thread();
  clear(out_device);
  clear(out_error);
  if (out_device == nullptr)
    return null_argument("out_device", out_error);
  return hand_over(create_device(options), out_device, out_error);
}

AU_NEEDS_TRUSTED("the handle is null, or came from this library and is not used again")

void iaghi_device_destroy(IaghiDevice *device)
{
  prepare_thread();
  capi::destroy_handle(device);
}

void iaghi_device_wait_idle(IaghiDevice *device)
{
  prepare_thread();
  if (device != nullptr)
    device->value.wait_idle();
}

IaghiStatus iaghi_device_resize(IaghiDevice *device, uint32_t width, uint32_t height, IaghiError **out_error)
{
  prepare_thread();
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  return done(device->value.resize(width, height), out_error);
}

IaghiSize iaghi_device_get_screen_size(const IaghiDevice *device)
{
  if (device == nullptr)
    return IaghiSize{};
  const auto size = device->value.screen_size();
  return IaghiSize{size.width, size.height};
}

IaghiFormat iaghi_device_get_screen_format(const IaghiDevice *device)
{
  return device == nullptr ? IAGHI_FORMAT_UNDEFINED : static_cast<IaghiFormat>(device->value.screen_format());
}

IaghiFormat iaghi_device_get_screen_depth_format(const IaghiDevice *device)
{
  return device == nullptr ? IAGHI_FORMAT_UNDEFINED : static_cast<IaghiFormat>(device->value.screen_depth_format());
}

uint32_t iaghi_device_get_frame_count(const IaghiDevice *device)
{
  return device == nullptr ? 0 : device->value.frame_count();
}

IaghiStatus iaghi_device_read_screen(IaghiDevice *device, void *buffer, uint64_t size, IaghiError **out_error)
{
  prepare_thread();
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (buffer == nullptr)
    return null_argument("buffer", out_error);
  return done(device->value.read_screen_into(writable_bytes(buffer, size)), out_error);
}

// ---------------------------------------------------------------------------------------------------------------------
// What a device makes

IaghiStatus iaghi_device_create_buffer(IaghiDevice *device, const IaghiBufferOptions *options, IaghiBuffer *out_buffer,
                                       IaghiError **out_error)
{
  prepare_thread();
  clear(out_buffer);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_buffer == nullptr)
    return null_argument("out_buffer", out_error);
  return give(create_buffer(device->value, options), out_buffer, out_error);
}

bool iaghi_device_destroy_buffer(IaghiDevice *device, IaghiBuffer buffer)
{
  prepare_thread();
  return device != nullptr && device->value.destroy_buffer({buffer.value});
}

IaghiStatus iaghi_device_write_buffer(IaghiDevice *device, IaghiBuffer buffer, const void *data, uint64_t size,
                                      uint64_t offset, IaghiError **out_error)
{
  prepare_thread();
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (data == nullptr)
    return null_argument("data", out_error);
  return done(device->value.write_buffer({buffer.value}, bytes(data, size), offset), out_error);
}

IaghiStatus iaghi_device_read_buffer(IaghiDevice *device, IaghiBuffer buffer, void *data, uint64_t size,
                                     uint64_t offset, IaghiError **out_error)
{
  prepare_thread();
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (data == nullptr)
    return null_argument("data", out_error);
  return done(device->value.read_buffer_into({buffer.value}, writable_bytes(data, size), offset), out_error);
}

IaghiStatus iaghi_device_create_image(IaghiDevice *device, const IaghiImageOptions *options, IaghiImage *out_image,
                                      IaghiError **out_error)
{
  prepare_thread();
  clear(out_image);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_image == nullptr)
    return null_argument("out_image", out_error);
  return give(create_image(device->value, options), out_image, out_error);
}

bool iaghi_device_destroy_image(IaghiDevice *device, IaghiImage image)
{
  prepare_thread();
  return device != nullptr && device->value.destroy_image({image.value});
}

IaghiStatus iaghi_device_upload_image(IaghiDevice *device, IaghiImage image, const void *texels, uint64_t size,
                                      bool makes_mip_maps, IaghiError **out_error)
{
  prepare_thread();
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (texels == nullptr)
    return null_argument("texels", out_error);
  return done(device->value.upload_image({image.value}, bytes(texels, size), makes_mip_maps), out_error);
}

IaghiStatus iaghi_device_create_sampler(IaghiDevice *device, const IaghiSamplerOptions *options,
                                        IaghiSampler *out_sampler, IaghiError **out_error)
{
  prepare_thread();
  clear(out_sampler);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_sampler == nullptr)
    return null_argument("out_sampler", out_error);
  return give(create_sampler(device->value, options), out_sampler, out_error);
}

bool iaghi_device_destroy_sampler(IaghiDevice *device, IaghiSampler sampler)
{
  prepare_thread();
  return device != nullptr && device->value.destroy_sampler({sampler.value});
}

IaghiStatus iaghi_device_create_shader_from_spirv(IaghiDevice *device, const uint32_t *code, uint32_t word_count,
                                                  IaghiShaderStage stage, IaghiShader *out_shader,
                                                  IaghiError **out_error)
{
  prepare_thread();
  clear(out_shader);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (code == nullptr)
    return null_argument("code", out_error);
  if (out_shader == nullptr)
    return null_argument("out_shader", out_error);
  const auto stages = to_stages(stage);
  if (stages.is_err())
    return report(stages.unwrap_err(), out_error);
  return give(device->value.create_shader_from_spirv(list(code, word_count), stages.unwrap()), out_shader, out_error);
}

bool iaghi_device_destroy_shader(IaghiDevice *device, IaghiShader shader)
{
  prepare_thread();
  return device != nullptr && device->value.destroy_shader({shader.value});
}

IaghiStatus iaghi_device_create_binding_layout(IaghiDevice *device, const IaghiBindingLayoutEntry *entries,
                                               uint32_t entry_count, IaghiBindingLayout *out_layout,
                                               IaghiError **out_error)
{
  prepare_thread();
  clear(out_layout);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_layout == nullptr)
    return null_argument("out_layout", out_error);
  return give(create_binding_layout(device->value, list(entries, entry_count)), out_layout, out_error);
}

bool iaghi_device_destroy_binding_layout(IaghiDevice *device, IaghiBindingLayout layout)
{
  prepare_thread();
  return device != nullptr && device->value.destroy_binding_layout({layout.value});
}

IaghiStatus iaghi_device_create_descriptor_table(IaghiDevice *device, IaghiBindingLayout layout, bool is_frame_bound,
                                                 IaghiDescriptorTable *out_table, IaghiError **out_error)
{
  prepare_thread();
  clear(out_table);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_table == nullptr)
    return null_argument("out_table", out_error);
  return give(device->value.create_descriptor_table({layout.value}, {.is_frame_bound = is_frame_bound}), out_table,
              out_error);
}

bool iaghi_device_destroy_descriptor_table(IaghiDevice *device, IaghiDescriptorTable table)
{
  prepare_thread();
  return device != nullptr && device->value.destroy_descriptor_table({table.value});
}

IaghiStatus iaghi_device_update_descriptor_table(IaghiDevice *device, IaghiDescriptorTable table,
                                                 const IaghiDescriptorUpdate *updates, uint32_t update_count,
                                                 IaghiError **out_error)
{
  prepare_thread();
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  au::Vec<iaghi::DescriptorUpdate> changes;
  changes.reserve(update_count);
  for (const IaghiDescriptorUpdate &update : list(updates, update_count))
    changes.push_back({.binding = update.binding,
                       .array_element = update.array_element,
                       .buffer = {update.buffer.value},
                       .buffer_offset = update.buffer_offset,
                       .buffer_range = update.buffer_range,
                       .image = {update.image.value},
                       .sampler = {update.sampler.value}});
  return done(device->value.update_descriptor_table({table.value}, changes), out_error);
}

IaghiStatus iaghi_device_create_graphics_pipeline(IaghiDevice *device, const IaghiGraphicsPipelineOptions *options,
                                                  IaghiPipeline *out_pipeline, IaghiError **out_error)
{
  prepare_thread();
  clear(out_pipeline);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_pipeline == nullptr)
    return null_argument("out_pipeline", out_error);
  return give(create_graphics_pipeline(device->value, options), out_pipeline, out_error);
}

IaghiStatus iaghi_device_create_compute_pipeline(IaghiDevice *device, const IaghiComputePipelineOptions *options,
                                                 IaghiPipeline *out_pipeline, IaghiError **out_error)
{
  prepare_thread();
  clear(out_pipeline);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_pipeline == nullptr)
    return null_argument("out_pipeline", out_error);
  return give(create_compute_pipeline(device->value, options), out_pipeline, out_error);
}

bool iaghi_device_destroy_pipeline(IaghiDevice *device, IaghiPipeline pipeline)
{
  prepare_thread();
  return device != nullptr && device->value.destroy_pipeline({pipeline.value});
}

// ---------------------------------------------------------------------------------------------------------------------
// Frames

IaghiStatus iaghi_device_begin_frame(IaghiDevice *device, IaghiFrame **out_frame, IaghiError **out_error)
{
  prepare_thread();
  clear(out_frame);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_frame == nullptr)
    return null_argument("out_frame", out_error);
  auto begun = device->value.begin_frame();
  if (begun.is_err())
    return report(begun.unwrap_err(), out_error);
  auto frame = std::move(begun).unwrap();
  if (!frame.has_value())
    return IAGHI_STATUS_OK;
  *out_frame = capi::make_handle<IaghiFrame>(std::move(*frame));
  (*out_frame)->commands.target = &(*out_frame)->value;
  return IAGHI_STATUS_OK;
}

IaghiCommands *iaghi_frame_get_commands(IaghiFrame *frame)
{
  return frame == nullptr ? nullptr : &frame->commands;
}

uint32_t iaghi_frame_get_index(const IaghiFrame *frame)
{
  return frame == nullptr ? 0 : frame->value.index();
}

AU_NEEDS_TRUSTED("the handle is null, or came from this library and is not used again")

IaghiStatus iaghi_frame_end(IaghiFrame *frame, IaghiError **out_error)
{
  prepare_thread();
  clear(out_error);
  if (frame == nullptr)
    return null_argument("frame", out_error);
  const auto ended = std::move(frame->value).end();
  const IaghiStatus status =
      frame->commands.error.has_value() ? report(*frame->commands.error, out_error) : done(ended, out_error);
  capi::destroy_handle(frame);
  return status;
}

IaghiStatus iaghi_device_execute(IaghiDevice *device, IaghiRecord record, void *user_data, IaghiError **out_error)
{
  prepare_thread();
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (record == nullptr)
    return null_argument("record", out_error);
  IaghiCommands recorder;
  const auto executed = device->value.execute([&](iaghi::Commands &commands) {
    recorder.target = &commands;
    record(&recorder, user_data);
  });
  return recorder.error.has_value() ? report(*recorder.error, out_error) : done(executed, out_error);
}

// ---------------------------------------------------------------------------------------------------------------------
// Commands

IaghiStatus iaghi_commands_check(const IaghiCommands *commands, IaghiError **out_error)
{
  clear(out_error);
  if (commands == nullptr || commands->target == nullptr)
    return null_argument("commands", out_error);
  if (commands->error.has_value())
    return report(*commands->error, out_error);
  const auto &error = commands->target->error();
  return error.has_value() ? report(*error, out_error) : IAGHI_STATUS_OK;
}

void iaghi_commands_begin_render_pass(IaghiCommands *commands, const IaghiRenderPassOptions *options)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    keep(*commands, begin_render_pass(*commands->target, options));
}

void iaghi_commands_end_render_pass(IaghiCommands *commands)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->end_render_pass();
}

void iaghi_commands_bind_pipeline(IaghiCommands *commands, IaghiPipeline pipeline)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->bind_pipeline({pipeline.value});
}

void iaghi_commands_bind_descriptor_table(IaghiCommands *commands, uint32_t set_index, IaghiDescriptorTable table,
                                          const uint32_t *offsets, uint32_t offset_count)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->bind_descriptor_table(set_index, {table.value}, list(offsets, offset_count));
}

void iaghi_commands_bind_vertex_buffer(IaghiCommands *commands, uint32_t binding, IaghiBuffer buffer, uint64_t offset)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->bind_vertex_buffer(binding, {buffer.value}, offset);
}

void iaghi_commands_bind_index_buffer(IaghiCommands *commands, IaghiBuffer buffer, IaghiIndexType type, uint64_t offset)
{
  prepare_thread();
  if (commands == nullptr || !is_recording(*commands))
    return;
  const auto known = to_enum(type, iaghi::IndexType::U32, "the index type");
  if (known.is_ok())
    commands->target->bind_index_buffer({buffer.value}, known.unwrap(), offset);
  else
    keep(*commands, au::fail(known.unwrap_err().status(), "{}", known.unwrap_err().describe()));
}

void iaghi_commands_push_constants(IaghiCommands *commands, const void *data, uint32_t size, uint32_t offset)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->push_constants(bytes(data, size), offset);
}

void iaghi_commands_set_viewport(IaghiCommands *commands, float x, float y, float width, float height)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->set_viewport(x, y, width, height);
}

void iaghi_commands_set_scissor(IaghiCommands *commands, int32_t x, int32_t y, int32_t width, int32_t height)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->set_scissor(x, y, width, height);
}

void iaghi_commands_draw(IaghiCommands *commands, uint32_t vertex_count, uint32_t instance_count, uint32_t first_vertex,
                         uint32_t first_instance)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->draw(vertex_count, instance_count, first_vertex, first_instance);
}

void iaghi_commands_draw_indexed(IaghiCommands *commands, uint32_t index_count, uint32_t instance_count,
                                 uint32_t first_index, int32_t base_vertex, uint32_t first_instance)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->draw_indexed(index_count, instance_count, first_index, base_vertex, first_instance);
}

void iaghi_commands_draw_indirect(IaghiCommands *commands, IaghiBuffer buffer, uint64_t offset, uint32_t draw_count,
                                  uint32_t stride)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->draw_indirect({buffer.value}, offset, draw_count, stride);
}

void iaghi_commands_draw_indexed_indirect(IaghiCommands *commands, IaghiBuffer buffer, uint64_t offset,
                                          uint32_t draw_count, uint32_t stride)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->draw_indexed_indirect({buffer.value}, offset, draw_count, stride);
}

void iaghi_commands_dispatch(IaghiCommands *commands, uint32_t group_count_x, uint32_t group_count_y,
                             uint32_t group_count_z)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->dispatch(group_count_x, group_count_y, group_count_z);
}

void iaghi_commands_copy_buffer(IaghiCommands *commands, IaghiBuffer source, IaghiBuffer destination, uint64_t size,
                                uint64_t source_offset, uint64_t destination_offset)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    commands->target->copy_buffer({source.value}, {destination.value}, size, source_offset, destination_offset);
}

void iaghi_commands_barrier(IaghiCommands *commands, const IaghiBufferBarrier *buffers, uint32_t buffer_count,
                            const IaghiImageBarrier *images, uint32_t image_count)
{
  prepare_thread();
  if (commands != nullptr && is_recording(*commands))
    keep(*commands, record_barrier(*commands->target, list(buffers, buffer_count), list(images, image_count)));
}

// ---------------------------------------------------------------------------------------------------------------------
// Utilities

IaghiStatus iaghi_utils_create_image_from_rgba(IaghiDevice *device, uint32_t width, uint32_t height, const void *texels,
                                               uint64_t size, const IaghiRgbaImageOptions *options,
                                               IaghiImage *out_image, IaghiError **out_error)
{
  prepare_thread();
  clear(out_image);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (texels == nullptr)
    return null_argument("texels", out_error);
  if (out_image == nullptr)
    return null_argument("out_image", out_error);
  const auto wanted = read_rgba_options(options);
  if (wanted.is_err())
    return report(wanted.unwrap_err(), out_error);
  return give(iaghi::utils::create_image_from_rgba(device->value, width, height, bytes(texels, size), wanted.unwrap()),
              out_image, out_error);
}

IaghiStatus iaghi_utils_load_image(IaghiDevice *device, const char *path, const IaghiRgbaImageOptions *options,
                                   IaghiImage *out_image, IaghiError **out_error)
{
  prepare_thread();
  clear(out_image);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (path == nullptr)
    return null_argument("path", out_error);
  if (out_image == nullptr)
    return null_argument("out_image", out_error);
  const auto wanted = read_rgba_options(options);
  if (wanted.is_err())
    return report(wanted.unwrap_err(), out_error);
  return give(iaghi::utils::load_image(device->value, path, wanted.unwrap()), out_image, out_error);
}

IaghiStatus iaghi_utils_create_checkerboard_image(IaghiDevice *device, IaghiImage *out_image, IaghiError **out_error)
{
  prepare_thread();
  clear(out_image);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (out_image == nullptr)
    return null_argument("out_image", out_error);
  return give(iaghi::utils::create_checkerboard_image(device->value), out_image, out_error);
}

IaghiStatus iaghi_utils_create_shader_from_glsl(IaghiDevice *device, const char *code, IaghiShaderStage stage,
                                                IaghiShader *out_shader, IaghiError **out_error)
{
  prepare_thread();
  clear(out_shader);
  clear(out_error);
  if (device == nullptr)
    return null_argument("device", out_error);
  if (code == nullptr)
    return null_argument("code", out_error);
  if (out_shader == nullptr)
    return null_argument("out_shader", out_error);
  const auto stages = to_stages(stage);
  if (stages.is_err())
    return report(stages.unwrap_err(), out_error);
  return give(iaghi::utils::create_shader_from_glsl(device->value, code, stages.unwrap()), out_shader, out_error);
}
