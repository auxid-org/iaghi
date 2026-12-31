/*
 * IAGHI: IA Graphics Hardware Interface
 *
 * Copyright (C) 2026 I-A-S (ias@iasoft.dev)
 * Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
 *
 * This source code is licensed under the Apache License, Version 2.0.
 * A copy of this license is included in the LICENSE file at the root of this project,
 * and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.
 */

/**
 * @file iaghi.hpp
 * @brief IAGHI for C++17 programs of any compiler, header-only on top of iaghi.h.
 *
 * It has the names and the shape of the module `iaghi`, and iaghi::utils has those of `iaghi.utils`. The comments of
 * iaghi.h say what each function does. Lists are passed as a Span, which a std::vector, an array, or a pointer and a
 * size turn into. One file must use either this header or the modules.
 */

#pragma once

#include <iaghi/iaghi.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace iaghi
{
  /** @brief Numbers that mean the same in all libraries of auxid-org. New ones may come. */
  enum class Status : std::int32_t
  {
    Ok = IAGHI_STATUS_OK,
    InvalidArgument = IAGHI_STATUS_INVALID_ARGUMENT,
    OutOfMemory = IAGHI_STATUS_OUT_OF_MEMORY,
    IoError = IAGHI_STATUS_IO_ERROR,
    Unsupported = IAGHI_STATUS_UNSUPPORTED,
    ParseError = IAGHI_STATUS_PARSE_ERROR,
    LimitExceeded = IAGHI_STATUS_LIMIT_EXCEEDED,
    ValidationFailed = IAGHI_STATUS_VALIDATION_FAILED,
    Cancelled = IAGHI_STATUS_CANCELLED,
    Internal = IAGHI_STATUS_INTERNAL,
    NotFound = IAGHI_STATUS_NOT_FOUND,
    Timeout = IAGHI_STATUS_TIMEOUT,
    Closed = IAGHI_STATUS_CLOSED,
    PermissionDenied = IAGHI_STATUS_PERMISSION_DENIED,
    AlreadyExists = IAGHI_STATUS_ALREADY_EXISTS,
    InvalidState = IAGHI_STATUS_INVALID_STATE,
    Failed = IAGHI_STATUS_FAILED,
  };

  /** @brief What went wrong. */
  class Error
  {
public:
    Error(Status status, std::string message) : m_status(status), m_message(std::move(message))
    {
    }

    [[nodiscard]] auto status() const noexcept -> Status
    {
      return m_status;
    }

    /** @brief The name of the status and the text, such as "not_found: ...". */
    [[nodiscard]] auto describe() const -> std::string
    {
      return std::string(iaghi_status_name(static_cast<IaghiStatus>(m_status))) + ": " + m_message;
    }

private:
    Status m_status;
    std::string m_message;
  };

  /** @brief A value or an error, with the names of au::Result. Taking what is not there ends the program. */
  template<typename T> class [[nodiscard]] Result
  {
    using Value = std::conditional_t<std::is_void_v<T>, std::monostate, T>;

public:
    Result(Value value) : m_state(std::in_place_index<0>, std::move(value))
    {
    }

    Result(Error error) : m_state(std::in_place_index<1>, std::move(error))
    {
    }

    [[nodiscard]] auto is_ok() const noexcept -> bool
    {
      return m_state.index() == 0;
    }

    [[nodiscard]] auto is_err() const noexcept -> bool
    {
      return m_state.index() != 0;
    }

    explicit operator bool() const noexcept
    {
      return is_ok();
    }

    /** @brief Moves the value out. */
    auto unwrap() && -> Value
    {
      if (is_err())
        stop("unwrap() of an error");
      return std::move(*std::get_if<0>(&m_state));
    }

    [[nodiscard]] auto unwrap_err() const & -> const Error &
    {
      if (is_ok())
        stop("unwrap_err() of a value");
      return *std::get_if<1>(&m_state);
    }

private:
    [[noreturn]] static auto stop(const char *why) -> void
    {
      std::fprintf(stderr, "iaghi: %s\n", why);
      std::abort();
    }

    std::variant<Value, Error> m_state;
  };

  namespace detail
  {
    template<auto Free> struct Destroy
    {
      template<typename T> auto operator()(T *handle) const noexcept -> void
      {
        Free(handle);
      }
    };

    template<typename T, auto Free> using Handle = std::unique_ptr<T, Destroy<Free>>;

    inline auto to_string(IaghiText text) -> std::string
    {
      return std::string(text.data, static_cast<std::size_t>(text.size));
    }

    inline auto take(IaghiStatus status, IaghiError *error) -> Error
    {
      const Handle<IaghiError, iaghi_error_destroy> owner(error);
      return Error(static_cast<Status>(status), to_string(iaghi_error_get_message(error)));
    }
  } // namespace detail

  /** @brief Shows a list without a copy, such as a std::vector, an array, or a pointer and a size. */
  template<typename T> class Span
  {
public:
    constexpr Span() = default;

    constexpr Span(T *data, std::size_t size) : m_data(data), m_size(size)
    {
    }

    template<std::size_t N> constexpr Span(T (&array)[N]) : m_data(array), m_size(N)
    {
    }

    template<typename List,
             typename = std::enable_if_t<std::is_convertible_v<decltype(std::declval<List &>().data()), T *> &&
                                         std::is_convertible_v<decltype(std::declval<List &>().size()), std::size_t>>>
    constexpr Span(List &&list) : m_data(list.data()), m_size(list.size())
    {
    }

    [[nodiscard]] constexpr auto data() const noexcept -> T *
    {
      return m_data;
    }

    [[nodiscard]] constexpr auto size() const noexcept -> std::size_t
    {
      return m_size;
    }

    [[nodiscard]] constexpr auto empty() const noexcept -> bool
    {
      return m_size == 0;
    }

    [[nodiscard]] constexpr auto begin() const noexcept -> T *
    {
      return m_data;
    }

    [[nodiscard]] constexpr auto end() const noexcept -> T *
    {
      return m_data + m_size;
    }

private:
    T *m_data = nullptr;
    std::size_t m_size = 0;
  };

  /** @brief Image usage flags (sampled, storage, render target, transfer). */
  enum class ImageUsage : std::uint32_t
  {
    Sampled = IAGHI_IMAGE_USAGE_SAMPLED,
    Storage = IAGHI_IMAGE_USAGE_STORAGE,
    ColorTarget = IAGHI_IMAGE_USAGE_COLOR_TARGET,
    DepthTarget = IAGHI_IMAGE_USAGE_DEPTH_TARGET,
    TransferSrc = IAGHI_IMAGE_USAGE_TRANSFER_SRC,
    TransferDst = IAGHI_IMAGE_USAGE_TRANSFER_DST,
  };

  [[nodiscard]] constexpr auto operator|(ImageUsage a, ImageUsage b) -> ImageUsage
  {
    return static_cast<ImageUsage>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
  }

  [[nodiscard]] constexpr auto operator&(ImageUsage a, ImageUsage b) -> ImageUsage
  {
    return static_cast<ImageUsage>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
  }

  /** @brief Texel and block-compressed surface formats. */
  enum class Format : std::int32_t
  {
    Undefined = IAGHI_FORMAT_UNDEFINED,
    R8Unorm = IAGHI_FORMAT_R8_UNORM,
    R8G8B8A8Unorm = IAGHI_FORMAT_R8G8B8A8_UNORM,
    R8G8B8A8Srgb = IAGHI_FORMAT_R8G8B8A8_SRGB,
    B8G8R8A8Srgb = IAGHI_FORMAT_B8G8R8A8_SRGB,
    B8G8R8A8Unorm = IAGHI_FORMAT_B8G8R8A8_UNORM,
    R32Uint = IAGHI_FORMAT_R32_UINT,
    R32Float = IAGHI_FORMAT_R32_FLOAT,
    R32G32Float = IAGHI_FORMAT_R32G32_FLOAT,
    R32G32B32Float = IAGHI_FORMAT_R32G32B32_FLOAT,
    R32G32B32A32Float = IAGHI_FORMAT_R32G32B32A32_FLOAT,
    D16Unorm = IAGHI_FORMAT_D16_UNORM,
    D16UnormS8Uint = IAGHI_FORMAT_D16_UNORM_S8_UINT,
    D24UnormS8Uint = IAGHI_FORMAT_D24_UNORM_S8_UINT,
    D32Sfloat = IAGHI_FORMAT_D32_SFLOAT,
    D32SfloatS8Uint = IAGHI_FORMAT_D32_SFLOAT_S8_UINT,
    Bc1RgbUnormBlock = IAGHI_FORMAT_BC1_RGB_UNORM_BLOCK,
    Bc1RgbSrgbBlock = IAGHI_FORMAT_BC1_RGB_SRGB_BLOCK,
    Bc1RgbaUnormBlock = IAGHI_FORMAT_BC1_RGBA_UNORM_BLOCK,
    Bc1RgbaSrgbBlock = IAGHI_FORMAT_BC1_RGBA_SRGB_BLOCK,
    Bc2UnormBlock = IAGHI_FORMAT_BC2_UNORM_BLOCK,
    Bc2SrgbBlock = IAGHI_FORMAT_BC2_SRGB_BLOCK,
    Bc3UnormBlock = IAGHI_FORMAT_BC3_UNORM_BLOCK,
    Bc3SrgbBlock = IAGHI_FORMAT_BC3_SRGB_BLOCK,
    Bc5UnormBlock = IAGHI_FORMAT_BC5_UNORM_BLOCK,
    Bc5SnormBlock = IAGHI_FORMAT_BC5_SNORM_BLOCK,
  };

  /** @brief Image dimensionality (2D, 3D, cube, array). */
  enum class ImageType : std::int32_t
  {
    Image2D = IAGHI_IMAGE_TYPE_IMAGE_2D,
    Image3D = IAGHI_IMAGE_TYPE_IMAGE_3D,
    Cube = IAGHI_IMAGE_TYPE_CUBE,
    Array2D = IAGHI_IMAGE_TYPE_ARRAY_2D,
  };

  /** @brief Shader pipeline stage mask. */
  enum class ShaderStage : std::uint32_t
  {
    Vertex = IAGHI_SHADER_STAGE_VERTEX,
    Fragment = IAGHI_SHADER_STAGE_FRAGMENT,
    Compute = IAGHI_SHADER_STAGE_COMPUTE,
  };

  [[nodiscard]] constexpr auto operator|(ShaderStage a, ShaderStage b) -> ShaderStage
  {
    return static_cast<ShaderStage>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
  }

  [[nodiscard]] constexpr auto operator&(ShaderStage a, ShaderStage b) -> ShaderStage
  {
    return static_cast<ShaderStage>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
  }

  /** @brief Buffer usage flags (vertex, index, uniform, storage, transfer, indirect). */
  enum class BufferUsage : std::uint32_t
  {
    Vertex = IAGHI_BUFFER_USAGE_VERTEX,
    Index = IAGHI_BUFFER_USAGE_INDEX,
    StaticUniform = IAGHI_BUFFER_USAGE_STATIC_UNIFORM,
    StaticStorage = IAGHI_BUFFER_USAGE_STATIC_STORAGE,
    FrameBoundUniform = IAGHI_BUFFER_USAGE_FRAME_BOUND_UNIFORM,
    FrameBoundStorage = IAGHI_BUFFER_USAGE_FRAME_BOUND_STORAGE,
    DynamicOffsetUniform = IAGHI_BUFFER_USAGE_DYNAMIC_OFFSET_UNIFORM,
    DynamicOffsetStorage = IAGHI_BUFFER_USAGE_DYNAMIC_OFFSET_STORAGE,
    TransferSrc = IAGHI_BUFFER_USAGE_TRANSFER_SRC,
    TransferDst = IAGHI_BUFFER_USAGE_TRANSFER_DST,
    Indirect = IAGHI_BUFFER_USAGE_INDIRECT,
  };

  [[nodiscard]] constexpr auto operator|(BufferUsage a, BufferUsage b) -> BufferUsage
  {
    return static_cast<BufferUsage>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
  }

  [[nodiscard]] constexpr auto operator&(BufferUsage a, BufferUsage b) -> BufferUsage
  {
    return static_cast<BufferUsage>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
  }

  /** @brief Simplified resource state for pipeline barriers (replaces Vulkan access/layout flags). */
  enum class ResourceState : std::int32_t
  {
    Undefined = IAGHI_RESOURCE_STATE_UNDEFINED,
    GeneralRead = IAGHI_RESOURCE_STATE_GENERAL_READ,
    GeneralWrite = IAGHI_RESOURCE_STATE_GENERAL_WRITE,
    ColorTarget = IAGHI_RESOURCE_STATE_COLOR_TARGET,
    DepthTarget = IAGHI_RESOURCE_STATE_DEPTH_TARGET,
    Present = IAGHI_RESOURCE_STATE_PRESENT,
  };

  /** @brief Descriptor binding type for layout entries and updates. */
  enum class BindingType : std::int32_t
  {
    UniformBuffer = IAGHI_BINDING_TYPE_UNIFORM_BUFFER,
    StorageBuffer = IAGHI_BINDING_TYPE_STORAGE_BUFFER,
    DynamicUniformBuffer = IAGHI_BINDING_TYPE_DYNAMIC_UNIFORM_BUFFER,
    DynamicStorageBuffer = IAGHI_BINDING_TYPE_DYNAMIC_STORAGE_BUFFER,
    SampledImage = IAGHI_BINDING_TYPE_SAMPLED_IMAGE,
    StorageImage = IAGHI_BINDING_TYPE_STORAGE_IMAGE,
    Sampler = IAGHI_BINDING_TYPE_SAMPLER,
    CombinedImageSampler = IAGHI_BINDING_TYPE_COMBINED_IMAGE_SAMPLER,
  };

  /** @brief Vertex input rate (per-vertex or per-instance). */
  enum class InputRate : std::int32_t
  {
    Vertex = IAGHI_INPUT_RATE_VERTEX,
    Instance = IAGHI_INPUT_RATE_INSTANCE,
  };

  /** @brief Polygon rasterization mode. */
  enum class PolygonMode : std::int32_t
  {
    Fill = IAGHI_POLYGON_MODE_FILL,
    Line = IAGHI_POLYGON_MODE_LINE,
    Point = IAGHI_POLYGON_MODE_POINT,
  };

  /** @brief Face culling mode for triangles. */
  enum class CullMode : std::int32_t
  {
    None = IAGHI_CULL_MODE_NONE,
    Back = IAGHI_CULL_MODE_BACK,
    Front = IAGHI_CULL_MODE_FRONT,
  };

  /** @brief Fragment color blending preset. */
  enum class BlendMode : std::int32_t
  {
    Opaque = IAGHI_BLEND_MODE_OPAQUE,
    Alpha = IAGHI_BLEND_MODE_ALPHA,
    Premultiplied = IAGHI_BLEND_MODE_PREMULTIPLIED,
    Additive = IAGHI_BLEND_MODE_ADDITIVE,
    Multiply = IAGHI_BLEND_MODE_MULTIPLY,
    Modulate = IAGHI_BLEND_MODE_MODULATE,
  };

  /** @brief Primitive topology for assembly. */
  enum class PrimitiveType : std::int32_t
  {
    PointList = IAGHI_PRIMITIVE_TYPE_POINT_LIST,
    LineList = IAGHI_PRIMITIVE_TYPE_LINE_LIST,
    LineStrip = IAGHI_PRIMITIVE_TYPE_LINE_STRIP,
    TriangleList = IAGHI_PRIMITIVE_TYPE_TRIANGLE_LIST,
    TriangleStrip = IAGHI_PRIMITIVE_TYPE_TRIANGLE_STRIP,
  };

  enum class IndexType : std::int32_t
  {
    U16 = IAGHI_INDEX_TYPE_U16,
    U32 = IAGHI_INDEX_TYPE_U32,
  };

  /** @brief What a device makes is known by a number that can be copied. 0 is none. */
  template<typename Kind> struct Id
  {
    std::uint64_t value = 0;

    [[nodiscard]] constexpr auto is_none() const -> bool
    {
      return value == 0;
    }

    [[nodiscard]] constexpr auto operator==(const Id &other) const -> bool
    {
      return value == other.value;
    }

    [[nodiscard]] constexpr auto operator!=(const Id &other) const -> bool
    {
      return value != other.value;
    }
  };

  using Buffer = Id<struct BufferKind>;
  using Image = Id<struct ImageKind>;
  using Sampler = Id<struct SamplerKind>;
  using Shader = Id<struct ShaderKind>;
  using Pipeline = Id<struct PipelineKind>;
  using BindingLayout = Id<struct BindingLayoutKind>;
  using DescriptorTable = Id<struct DescriptorTableKind>;

  using CreateSurface = IaghiCreateSurface;

  /** @brief In the barriers: up to the end. */
  inline constexpr std::uint32_t ALL_THE_REST = IAGHI_ALL_THE_REST;

  /** @brief What Device::create() makes. */
  struct DeviceOptions
  {
    std::string app_name = "IAGHI";
    /** @brief Turns on the checks of the driver, which are slow. What they find is logged. */
    bool has_validation = false;
    /** @brief Of the window, or of the picture if there is none. */
    std::uint32_t width = 1280;
    std::uint32_t height = 720;
    /** @brief Without one it draws off-screen, and Device::read_screen_into() gives the picture. */
    CreateSurface create_surface = nullptr;
    /** @brief create_surface gets it. */
    void *user_data = nullptr;
    /** @brief How much of each kind can be in all descriptor tables together. */
    std::uint32_t max_uniform_buffer_count = 1000;
    std::uint32_t max_storage_buffer_count = 1000;
    std::uint32_t max_sampled_image_count = 1000;
    std::uint32_t max_storage_image_count = 1000;
    std::uint32_t max_sampler_count = 1000;
  };

  /** @brief A buffer. */
  struct BufferOptions
  {
    /** @brief In bytes. For a frame-bound buffer, of the part for one frame. */
    std::uint64_t size = 0;
    BufferUsage usage = BufferUsage::Vertex;
    /** @brief Whether the CPU can write it without a copy on the GPU, and read it. */
    bool is_cpu_visible = false;
    /** @brief What is in it at the start. Can be shorter than the buffer. */
    Span<const std::uint8_t> data;
    /** @brief For debuggers. */
    std::string name;
  };

  /** @brief An image. */
  struct ImageOptions
  {
    std::uint32_t width = 1;
    std::uint32_t height = 1;
    /** @brief Only for ImageType::Image3D. */
    std::uint32_t depth = 1;
    /** @brief 6 for a cube, and any number for an array. */
    std::uint32_t layer_count = 1;
    std::uint32_t mip_level_count = 1;
    Format format = Format::R8G8B8A8Unorm;
    ImageType type = ImageType::Image2D;
    ImageUsage usage = ImageUsage::Sampled | ImageUsage::TransferSrc | ImageUsage::TransferDst;
    /** @brief For debuggers. */
    std::string name;
  };

  /** @brief How a shader reads an image. */
  struct SamplerOptions
  {
    /** @brief Mixes texels that are next to each other, and otherwise takes the nearest. */
    bool is_linear = true;
    /** @brief Outside of 0 to 1, the image starts again. Otherwise its edge goes on. */
    bool is_repeating = true;
    /** @brief For debuggers. */
    std::string name;
  };

  /** @brief What the functions of iaghi::utils make. */
  struct RgbaImageOptions
  {
    Format format = Format::R8G8B8A8Srgb;
    bool has_mip_maps = true;
    /** @brief For debuggers. */
    std::string name;
  };

  /** @brief One place in a table for a buffer, image or sampler. */
  struct BindingLayoutEntry
  {
    /** @brief The number that the shader uses. */
    std::uint32_t binding = 0;
    /** @brief More than one makes it an array. */
    std::uint32_t count = 1;
    ShaderStage stages = ShaderStage::Fragment;
    BindingType type = BindingType::UniformBuffer;
    /** @brief Elements may be missing if no shader reads them, and may be added while a frame uses the table. */
    bool is_bindless = false;
    bool is_read_only = false;
    /** @brief The image has a depth format, such as a shadow map. WebGPU has to know that, and Vulkan ignores it. */
    bool is_depth_image = false;
  };

  /** @brief How far it is from one vertex, or instance, to the next in a vertex buffer. */
  struct VertexBinding
  {
    std::uint32_t binding = 0;
    std::uint32_t stride = 0;
    InputRate input_rate = InputRate::Vertex;
  };

  /** @brief Where one input of the vertex shader is. */
  struct VertexAttribute
  {
    std::uint32_t location = 0;
    std::uint32_t binding = 0;
    Format format = Format::Undefined;
    std::uint32_t offset = 0;
  };

  /** @brief Offset and size are in bytes. The web has no push constants. */
  struct PushConstantRange
  {
    std::uint32_t offset = 0;
    std::uint32_t size = 0;
    ShaderStage stages = ShaderStage::Vertex;
  };

  /** @brief Puts something in one place of a table. The layout says which of the members it needs, and zeros are none.
   */
  struct DescriptorUpdate
  {
    std::uint32_t binding = 0;
    std::uint32_t array_element = 0;
    Buffer buffer;
    /** @brief The part of the buffer in bytes. A range of 0 goes to the end. */
    std::uint64_t buffer_offset = 0;
    std::uint64_t buffer_range = 0;
    Image image;
    Sampler sampler;
  };

  /** @brief How to draw. */
  struct GraphicsPipelineOptions
  {
    Shader vertex_shader;
    Shader fragment_shader;
    /** @brief Of what it draws on. If there are none, those of the screen. */
    Span<const Format> color_formats;
    /** @brief Of the depth image of the pass. It must also be set if there is one and this pipeline has no depth test.
     * If it is not set, a pipeline for the screen with a depth test gets that of the screen. */
    Format depth_format = Format::Undefined;
    /** @brief Also writes to the depth image. */
    bool has_depth_test = true;
    CullMode cull_mode = CullMode::Back;
    BlendMode blend_mode = BlendMode::Alpha;
    PolygonMode polygon_mode = PolygonMode::Fill;
    PrimitiveType primitive_type = PrimitiveType::TriangleList;
    /** @brief The place in the list is the `set` in the shader. */
    Span<const BindingLayout> binding_layouts;
    Span<const VertexBinding> vertex_bindings;
    Span<const VertexAttribute> vertex_attributes;
    Span<const PushConstantRange> push_constant_ranges;
  };

  /** @brief How to compute. */
  struct ComputePipelineOptions
  {
    Shader compute_shader;
    /** @brief The place in the list is the `set` in the shader. */
    Span<const BindingLayout> binding_layouts;
    Span<const PushConstantRange> push_constant_ranges;
  };

  /** @brief What a pass draws on. */
  struct ColorAttachment
  {
    /** @brief None is the screen. */
    Image image;
    float clear_color[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    /** @brief Otherwise it starts with what is in the image. */
    bool is_cleared = true;
    bool is_stored = true;
  };

  /** @brief Where a pass keeps the depth. */
  struct DepthAttachment
  {
    /** @brief None is the depth image of the screen. */
    Image image;
    float clear_depth = 1.0f;
    bool is_cleared = true;
    bool is_stored = false;
  };

  /** @brief What Commands::begin_render_pass() starts. */
  struct RenderPassOptions
  {
    /** @brief 0 is the size of the screen. */
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Span<const ColorAttachment> colors;
    std::optional<DepthAttachment> depth;
  };

  /** @brief Says that what comes before the barrier uses an image in one way, and what comes after it in another. */
  struct ImageBarrier
  {
    Image image;
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::GeneralRead;
    std::uint32_t first_mip_level = 0;
    std::uint32_t mip_level_count = ALL_THE_REST;
    std::uint32_t first_layer = 0;
    std::uint32_t layer_count = ALL_THE_REST;
  };

  /** @brief The same for all of a buffer. */
  struct BufferBarrier
  {
    Buffer buffer;
    ResourceState before = ResourceState::GeneralWrite;
    ResourceState after = ResourceState::GeneralRead;
  };

  struct DescriptorTableOptions
  {
    /** @brief Has a copy for each frame, which frame-bound buffers need. */
    bool is_frame_bound = false;
  };

  struct Size
  {
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    [[nodiscard]] constexpr auto operator==(const Size &other) const -> bool
    {
      return width == other.width && height == other.height;
    }

    [[nodiscard]] constexpr auto operator!=(const Size &other) const -> bool
    {
      return !(*this == other);
    }
  };

  namespace detail
  {
    // Ids and enums have the same numbers in C.
    inline auto to_c(Buffer id) -> IaghiBuffer
    {
      return IaghiBuffer{id.value};
    }

    inline auto to_c(Image id) -> IaghiImage
    {
      return IaghiImage{id.value};
    }

    inline auto to_c(Sampler id) -> IaghiSampler
    {
      return IaghiSampler{id.value};
    }

    inline auto to_c(Shader id) -> IaghiShader
    {
      return IaghiShader{id.value};
    }

    inline auto to_c(Pipeline id) -> IaghiPipeline
    {
      return IaghiPipeline{id.value};
    }

    inline auto to_c(BindingLayout id) -> IaghiBindingLayout
    {
      return IaghiBindingLayout{id.value};
    }

    inline auto to_c(DescriptorTable id) -> IaghiDescriptorTable
    {
      return IaghiDescriptorTable{id.value};
    }

    inline auto to_c(ImageUsage value) -> IaghiImageUsage
    {
      return static_cast<IaghiImageUsage>(value);
    }

    inline auto to_c(Format value) -> IaghiFormat
    {
      return static_cast<IaghiFormat>(value);
    }

    inline auto to_c(ImageType value) -> IaghiImageType
    {
      return static_cast<IaghiImageType>(value);
    }

    inline auto to_c(ShaderStage value) -> IaghiShaderStage
    {
      return static_cast<IaghiShaderStage>(value);
    }

    inline auto to_c(BufferUsage value) -> IaghiBufferUsage
    {
      return static_cast<IaghiBufferUsage>(value);
    }

    inline auto to_c(ResourceState value) -> IaghiResourceState
    {
      return static_cast<IaghiResourceState>(value);
    }

    inline auto to_c(BindingType value) -> IaghiBindingType
    {
      return static_cast<IaghiBindingType>(value);
    }

    inline auto to_c(InputRate value) -> IaghiInputRate
    {
      return static_cast<IaghiInputRate>(value);
    }

    inline auto to_c(PolygonMode value) -> IaghiPolygonMode
    {
      return static_cast<IaghiPolygonMode>(value);
    }

    inline auto to_c(CullMode value) -> IaghiCullMode
    {
      return static_cast<IaghiCullMode>(value);
    }

    inline auto to_c(BlendMode value) -> IaghiBlendMode
    {
      return static_cast<IaghiBlendMode>(value);
    }

    inline auto to_c(PrimitiveType value) -> IaghiPrimitiveType
    {
      return static_cast<IaghiPrimitiveType>(value);
    }

    inline auto to_c(IndexType value) -> IaghiIndexType
    {
      return static_cast<IaghiIndexType>(value);
    }

    inline auto to_c(const DeviceOptions &value) -> IaghiDeviceOptions
    {
      IaghiDeviceOptions out = iaghi_device_options_init();
      out.app_name = value.app_name.c_str();
      out.has_validation = value.has_validation;
      out.width = value.width;
      out.height = value.height;
      out.create_surface = value.create_surface;
      out.user_data = value.user_data;
      out.max_uniform_buffer_count = value.max_uniform_buffer_count;
      out.max_storage_buffer_count = value.max_storage_buffer_count;
      out.max_sampled_image_count = value.max_sampled_image_count;
      out.max_storage_image_count = value.max_storage_image_count;
      out.max_sampler_count = value.max_sampler_count;
      return out;
    }

    inline auto to_c(const BufferOptions &value) -> IaghiBufferOptions
    {
      IaghiBufferOptions out = iaghi_buffer_options_init();
      out.size = value.size;
      out.usage = to_c(value.usage);
      out.is_cpu_visible = value.is_cpu_visible;
      out.name = value.name.c_str();
      out.data = value.data.data();
      out.data_size = value.data.size();
      return out;
    }

    inline auto to_c(const ImageOptions &value) -> IaghiImageOptions
    {
      IaghiImageOptions out = iaghi_image_options_init();
      out.width = value.width;
      out.height = value.height;
      out.depth = value.depth;
      out.layer_count = value.layer_count;
      out.mip_level_count = value.mip_level_count;
      out.format = to_c(value.format);
      out.type = to_c(value.type);
      out.usage = to_c(value.usage);
      out.name = value.name.c_str();
      return out;
    }

    inline auto to_c(const SamplerOptions &value) -> IaghiSamplerOptions
    {
      IaghiSamplerOptions out = iaghi_sampler_options_init();
      out.is_linear = value.is_linear;
      out.is_repeating = value.is_repeating;
      out.name = value.name.c_str();
      return out;
    }

    inline auto to_c(const RgbaImageOptions &value) -> IaghiRgbaImageOptions
    {
      IaghiRgbaImageOptions out = iaghi_rgba_image_options_init();
      out.format = to_c(value.format);
      out.has_mip_maps = value.has_mip_maps;
      out.name = value.name.c_str();
      return out;
    }

    inline auto to_c(const BindingLayoutEntry &value) -> IaghiBindingLayoutEntry
    {
      IaghiBindingLayoutEntry out = iaghi_binding_layout_entry_init();
      out.binding = value.binding;
      out.count = value.count;
      out.stages = to_c(value.stages);
      out.type = to_c(value.type);
      out.is_bindless = value.is_bindless;
      out.is_read_only = value.is_read_only;
      out.is_depth_image = value.is_depth_image;
      return out;
    }

    inline auto to_c(const VertexBinding &value) -> IaghiVertexBinding
    {
      IaghiVertexBinding out;
      out.binding = value.binding;
      out.stride = value.stride;
      out.input_rate = to_c(value.input_rate);
      return out;
    }

    inline auto to_c(const VertexAttribute &value) -> IaghiVertexAttribute
    {
      IaghiVertexAttribute out;
      out.location = value.location;
      out.binding = value.binding;
      out.format = to_c(value.format);
      out.offset = value.offset;
      return out;
    }

    inline auto to_c(const PushConstantRange &value) -> IaghiPushConstantRange
    {
      IaghiPushConstantRange out;
      out.offset = value.offset;
      out.size = value.size;
      out.stages = to_c(value.stages);
      return out;
    }

    inline auto to_c(const DescriptorUpdate &value) -> IaghiDescriptorUpdate
    {
      IaghiDescriptorUpdate out;
      out.binding = value.binding;
      out.array_element = value.array_element;
      out.buffer = to_c(value.buffer);
      out.buffer_offset = value.buffer_offset;
      out.buffer_range = value.buffer_range;
      out.image = to_c(value.image);
      out.sampler = to_c(value.sampler);
      return out;
    }

    inline auto to_c(const GraphicsPipelineOptions &value) -> IaghiGraphicsPipelineOptions
    {
      IaghiGraphicsPipelineOptions out = iaghi_graphics_pipeline_options_init();
      out.vertex_shader = to_c(value.vertex_shader);
      out.fragment_shader = to_c(value.fragment_shader);
      out.depth_format = to_c(value.depth_format);
      out.has_depth_test = value.has_depth_test;
      out.cull_mode = to_c(value.cull_mode);
      out.blend_mode = to_c(value.blend_mode);
      out.polygon_mode = to_c(value.polygon_mode);
      out.primitive_type = to_c(value.primitive_type);
      return out;
    }

    inline auto to_c(const ComputePipelineOptions &value) -> IaghiComputePipelineOptions
    {
      IaghiComputePipelineOptions out = iaghi_compute_pipeline_options_init();
      out.compute_shader = to_c(value.compute_shader);
      return out;
    }

    inline auto to_c(const ColorAttachment &value) -> IaghiColorAttachment
    {
      IaghiColorAttachment out = iaghi_color_attachment_init();
      out.image = to_c(value.image);
      for (int i = 0; i < 4; ++i)
        out.clear_color[i] = value.clear_color[i];
      out.is_cleared = value.is_cleared;
      out.is_stored = value.is_stored;
      return out;
    }

    inline auto to_c(const DepthAttachment &value) -> IaghiDepthAttachment
    {
      IaghiDepthAttachment out = iaghi_depth_attachment_init();
      out.image = to_c(value.image);
      out.clear_depth = value.clear_depth;
      out.is_cleared = value.is_cleared;
      out.is_stored = value.is_stored;
      return out;
    }

    inline auto to_c(const RenderPassOptions &value) -> IaghiRenderPassOptions
    {
      IaghiRenderPassOptions out = iaghi_render_pass_options_init();
      out.width = value.width;
      out.height = value.height;
      return out;
    }

    inline auto to_c(const ImageBarrier &value) -> IaghiImageBarrier
    {
      IaghiImageBarrier out = iaghi_image_barrier_init();
      out.image = to_c(value.image);
      out.before = to_c(value.before);
      out.after = to_c(value.after);
      out.first_mip_level = value.first_mip_level;
      out.mip_level_count = value.mip_level_count;
      out.first_layer = value.first_layer;
      out.layer_count = value.layer_count;
      return out;
    }

    inline auto to_c(const BufferBarrier &value) -> IaghiBufferBarrier
    {
      IaghiBufferBarrier out = iaghi_buffer_barrier_init();
      out.buffer = to_c(value.buffer);
      out.before = to_c(value.before);
      out.after = to_c(value.after);
      return out;
    }

    template<typename T> auto to_c_list(Span<const T> list)
    {
      std::vector<decltype(to_c(std::declval<const T &>()))> out;
      out.reserve(list.size());
      for (const T &value : list)
        out.push_back(to_c(value));
      return out;
    }

    template<typename T> auto count(const T &list) -> std::uint32_t
    {
      return list.size() > UINT32_MAX ? UINT32_MAX : static_cast<std::uint32_t>(list.size());
    }

    // Turns what a function of iaghi.h returned into a Result.
    inline auto done(IaghiStatus status, IaghiError *error) -> Result<void>
    {
      if (status != IAGHI_STATUS_OK)
        return take(status, error);
      return std::monostate{};
    }

    template<typename Made, typename C> auto made(IaghiStatus status, IaghiError *error, C id) -> Result<Made>
    {
      if (status != IAGHI_STATUS_OK)
        return take(status, error);
      return Made{id.value};
    }

    template<typename T> using ElementOf = std::remove_pointer_t<decltype(std::declval<T &>().data())>;
    template<typename T, typename = void> inline constexpr bool IS_LIST = false;
    template<typename T> inline constexpr bool IS_LIST<T, std::void_t<ElementOf<T>>> = true;
  } // namespace detail

  [[nodiscard]] inline auto is_depth_format(Format format) -> bool
  {
    return iaghi_format_is_depth(detail::to_c(format));
  }

  [[nodiscard]] inline auto is_compressed_format(Format format) -> bool
  {
    return iaghi_format_is_compressed(detail::to_c(format));
  }

  [[nodiscard]] inline auto get_compressed_format_block_size(Format format) -> std::uint32_t
  {
    return iaghi_format_get_block_size(detail::to_c(format));
  }

  [[nodiscard]] inline auto get_format_byte_size(Format format) -> std::uint32_t
  {
    return iaghi_format_get_byte_size(detail::to_c(format));
  }

  [[nodiscard]] inline auto mip_level_count_of(std::uint32_t width, std::uint32_t height, std::uint32_t depth = 1)
      -> std::uint32_t
  {
    return iaghi_mip_level_count_of(width, height, depth);
  }

  /** @brief The memory of a list, an array or a struct, for write_buffer(), upload_image() and BufferOptions::data. */
  template<typename T> [[nodiscard]] auto bytes_of(const T &value) -> Span<const std::uint8_t>
  {
    if constexpr (detail::IS_LIST<const T>)
    {
      using Element = detail::ElementOf<const T>;
      static_assert(std::is_trivially_copyable_v<Element>, "the elements must be plain data");
      return {reinterpret_cast<const std::uint8_t *>(value.data()), value.size() * sizeof(Element)};
    }
    else
    {
      static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>, "only the bytes of plain data");
      return {reinterpret_cast<const std::uint8_t *>(&value), sizeof(T)};
    }
  }

  /** @brief The same for read_buffer_into() and read_screen_into(). */
  template<typename T> [[nodiscard]] auto writable_bytes_of(T &value) -> Span<std::uint8_t>
  {
    if constexpr (detail::IS_LIST<T>)
    {
      using Element = detail::ElementOf<T>;
      static_assert(std::is_trivially_copyable_v<Element> && !std::is_const_v<Element>,
                    "the elements must be plain data");
      return {reinterpret_cast<std::uint8_t *>(value.data()), value.size() * sizeof(Element)};
    }
    else
    {
      static_assert(std::is_trivially_copyable_v<T> && !std::is_const_v<T> && !std::is_pointer_v<T>,
                    "only the bytes of plain data");
      return {reinterpret_cast<std::uint8_t *>(&value), sizeof(T)};
    }
  }

  /**
   * @brief Collects work for the GPU: a Frame, or what Device::execute() gives to its function.
   *
   * After a mistake, such as an id that is gone, the rest is ignored, and Frame::end() or Device::execute() returns the
   * first error.
   */
  class Commands
  {
public:
    Commands(const Commands &) = delete;
    auto operator=(const Commands &) -> Commands & = delete;

    auto begin_render_pass(const RenderPassOptions &options) -> void
    {
      IaghiRenderPassOptions pass = detail::to_c(options);
      const auto colors = detail::to_c_list(options.colors);
      pass.colors = colors.data();
      pass.color_count = detail::count(colors);
      IaghiDepthAttachment depth;
      if (options.depth)
      {
        depth = detail::to_c(*options.depth);
        pass.depth = &depth;
      }
      iaghi_commands_begin_render_pass(m_commands, &pass);
    }

    auto end_render_pass() -> void
    {
      iaghi_commands_end_render_pass(m_commands);
    }

    auto bind_pipeline(Pipeline pipeline) -> void
    {
      iaghi_commands_bind_pipeline(m_commands, detail::to_c(pipeline));
    }

    auto bind_descriptor_table(std::uint32_t set_index, DescriptorTable table, Span<const std::uint32_t> offsets = {})
        -> void
    {
      iaghi_commands_bind_descriptor_table(m_commands, set_index, detail::to_c(table), offsets.data(),
                                           detail::count(offsets));
    }

    auto bind_vertex_buffer(std::uint32_t binding, Buffer buffer, std::uint64_t offset = 0) -> void
    {
      iaghi_commands_bind_vertex_buffer(m_commands, binding, detail::to_c(buffer), offset);
    }

    auto bind_index_buffer(Buffer buffer, IndexType type, std::uint64_t offset = 0) -> void
    {
      iaghi_commands_bind_index_buffer(m_commands, detail::to_c(buffer), detail::to_c(type), offset);
    }

    /** @brief For a number, a struct that looks like the one in the shader, or a list. */
    template<typename T> auto push_constants(const T &value, std::uint32_t offset = 0) -> void
    {
      const auto bytes = bytes_of(value);
      iaghi_commands_push_constants(m_commands, bytes.data(), detail::count(bytes), offset);
    }

    auto set_viewport(float x, float y, float width, float height) -> void
    {
      iaghi_commands_set_viewport(m_commands, x, y, width, height);
    }

    auto set_scissor(std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height) -> void
    {
      iaghi_commands_set_scissor(m_commands, x, y, width, height);
    }

    auto draw(std::uint32_t vertex_count, std::uint32_t instance_count = 1, std::uint32_t first_vertex = 0,
              std::uint32_t first_instance = 0) -> void
    {
      iaghi_commands_draw(m_commands, vertex_count, instance_count, first_vertex, first_instance);
    }

    auto draw_indexed(std::uint32_t index_count, std::uint32_t instance_count = 1, std::uint32_t first_index = 0,
                      std::int32_t base_vertex = 0, std::uint32_t first_instance = 0) -> void
    {
      iaghi_commands_draw_indexed(m_commands, index_count, instance_count, first_index, base_vertex, first_instance);
    }

    auto draw_indirect(Buffer buffer, std::uint64_t offset, std::uint32_t draw_count, std::uint32_t stride) -> void
    {
      iaghi_commands_draw_indirect(m_commands, detail::to_c(buffer), offset, draw_count, stride);
    }

    auto draw_indexed_indirect(Buffer buffer, std::uint64_t offset, std::uint32_t draw_count, std::uint32_t stride)
        -> void
    {
      iaghi_commands_draw_indexed_indirect(m_commands, detail::to_c(buffer), offset, draw_count, stride);
    }

    auto dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y = 1, std::uint32_t group_count_z = 1) -> void
    {
      iaghi_commands_dispatch(m_commands, group_count_x, group_count_y, group_count_z);
    }

    auto copy_buffer(Buffer source, Buffer destination, std::uint64_t size, std::uint64_t source_offset = 0,
                     std::uint64_t destination_offset = 0) -> void
    {
      iaghi_commands_copy_buffer(m_commands, detail::to_c(source), detail::to_c(destination), size, source_offset,
                                 destination_offset);
    }

    auto barrier(Span<const BufferBarrier> buffers, Span<const ImageBarrier> images = {}) -> void
    {
      const auto c_buffers = detail::to_c_list(buffers);
      const auto c_images = detail::to_c_list(images);
      iaghi_commands_barrier(m_commands, c_buffers.data(), detail::count(c_buffers), c_images.data(),
                             detail::count(c_images));
    }

    auto barrier(Span<const ImageBarrier> images) -> void
    {
      barrier(Span<const BufferBarrier>(), images);
    }

    /** @brief The first mistake so far. */
    [[nodiscard]] auto error() const -> std::optional<Error>
    {
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_commands_check(m_commands, &error);
      if (status == IAGHI_STATUS_OK)
        return std::nullopt;
      return detail::take(status, error);
    }

protected:
    friend class Device;

    explicit Commands(IaghiCommands *commands) : m_commands(commands)
    {
    }

    Commands(Commands &&) noexcept = default;
    ~Commands() = default;

private:
    IaghiCommands *m_commands;
  };

  /** @brief One picture. Ends itself if nobody calls end(). */
  class Frame : public Commands
  {
public:
    Frame(const Frame &) = delete;
    auto operator=(const Frame &) -> Frame & = delete;
    Frame(Frame &&) noexcept = default;
    auto operator=(Frame &&) -> Frame & = delete;
    ~Frame() = default;

    /** @brief Which copy of frame-bound things it uses, from 0 to Device::frame_count() - 1. */
    [[nodiscard]] auto index() const -> std::uint32_t
    {
      return iaghi_frame_get_index(m_handle.get());
    }

    /** @brief Gives the commands to the GPU and shows the picture. */
    [[nodiscard]] auto end() && -> Result<void>
    {
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_frame_end(m_handle.release(), &error);
      return detail::done(status, error);
    }

private:
    friend class Device;

    struct End
    {
      auto operator()(IaghiFrame *frame) const noexcept -> void
      {
        iaghi_frame_end(frame, nullptr);
      }
    };

    explicit Frame(IaghiFrame *handle) : Commands(iaghi_frame_get_commands(handle)), m_handle(handle)
    {
    }

    std::unique_ptr<IaghiFrame, End> m_handle;
  };

  /** @brief A GPU, and the window or picture that it draws on. For one thread at a time. */
  class Device
  {
public:
    [[nodiscard]] static auto create(const DeviceOptions &options = {}) -> Result<Device>
    {
      const IaghiDeviceOptions wanted = detail::to_c(options);
      IaghiDevice *made = nullptr;
      IaghiError *error = nullptr;
      if (const IaghiStatus status = iaghi_device_create(&wanted, &made, &error); status != IAGHI_STATUS_OK)
        return detail::take(status, error);
      return Device(made);
    }

    [[nodiscard]] auto create_buffer(const BufferOptions &options) -> Result<Buffer>
    {
      const IaghiBufferOptions wanted = detail::to_c(options);
      IaghiBuffer made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_create_buffer(native(), &wanted, &made, &error);
      return detail::made<Buffer>(status, error, made);
    }

    auto destroy_buffer(Buffer buffer) -> bool
    {
      return iaghi_device_destroy_buffer(native(), detail::to_c(buffer));
    }

    [[nodiscard]] auto write_buffer(Buffer buffer, Span<const std::uint8_t> bytes, std::uint64_t offset = 0)
        -> Result<void>
    {
      IaghiError *error = nullptr;
      const IaghiStatus status =
          iaghi_device_write_buffer(native(), detail::to_c(buffer), bytes.data(), bytes.size(), offset, &error);
      return detail::done(status, error);
    }

    [[nodiscard]] auto read_buffer_into(Buffer buffer, Span<std::uint8_t> out, std::uint64_t offset = 0) -> Result<void>
    {
      IaghiError *error = nullptr;
      const IaghiStatus status =
          iaghi_device_read_buffer(native(), detail::to_c(buffer), out.data(), out.size(), offset, &error);
      return detail::done(status, error);
    }

    [[nodiscard]] auto create_image(const ImageOptions &options) -> Result<Image>
    {
      const IaghiImageOptions wanted = detail::to_c(options);
      IaghiImage made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_create_image(native(), &wanted, &made, &error);
      return detail::made<Image>(status, error, made);
    }

    auto destroy_image(Image image) -> bool
    {
      return iaghi_device_destroy_image(native(), detail::to_c(image));
    }

    [[nodiscard]] auto upload_image(Image image, Span<const std::uint8_t> texels, bool makes_mip_maps = false)
        -> Result<void>
    {
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_upload_image(native(), detail::to_c(image), texels.data(), texels.size(),
                                                           makes_mip_maps, &error);
      return detail::done(status, error);
    }

    [[nodiscard]] auto create_sampler(const SamplerOptions &options = {}) -> Result<Sampler>
    {
      const IaghiSamplerOptions wanted = detail::to_c(options);
      IaghiSampler made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_create_sampler(native(), &wanted, &made, &error);
      return detail::made<Sampler>(status, error, made);
    }

    auto destroy_sampler(Sampler sampler) -> bool
    {
      return iaghi_device_destroy_sampler(native(), detail::to_c(sampler));
    }

    [[nodiscard]] auto create_shader_from_spirv(Span<const std::uint32_t> code, ShaderStage stage) -> Result<Shader>
    {
      IaghiShader made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_create_shader_from_spirv(native(), code.data(), detail::count(code),
                                                                       detail::to_c(stage), &made, &error);
      return detail::made<Shader>(status, error, made);
    }

    auto destroy_shader(Shader shader) -> bool
    {
      return iaghi_device_destroy_shader(native(), detail::to_c(shader));
    }

    [[nodiscard]] auto create_binding_layout(Span<const BindingLayoutEntry> entries) -> Result<BindingLayout>
    {
      const auto wanted = detail::to_c_list(entries);
      IaghiBindingLayout made{};
      IaghiError *error = nullptr;
      const IaghiStatus status =
          iaghi_device_create_binding_layout(native(), wanted.data(), detail::count(wanted), &made, &error);
      return detail::made<BindingLayout>(status, error, made);
    }

    auto destroy_binding_layout(BindingLayout layout) -> bool
    {
      return iaghi_device_destroy_binding_layout(native(), detail::to_c(layout));
    }

    [[nodiscard]] auto create_descriptor_table(BindingLayout layout, const DescriptorTableOptions &options = {})
        -> Result<DescriptorTable>
    {
      IaghiDescriptorTable made{};
      IaghiError *error = nullptr;
      const IaghiStatus status =
          iaghi_device_create_descriptor_table(native(), detail::to_c(layout), options.is_frame_bound, &made, &error);
      return detail::made<DescriptorTable>(status, error, made);
    }

    auto destroy_descriptor_table(DescriptorTable table) -> bool
    {
      return iaghi_device_destroy_descriptor_table(native(), detail::to_c(table));
    }

    [[nodiscard]] auto update_descriptor_table(DescriptorTable table, Span<const DescriptorUpdate> updates)
        -> Result<void>
    {
      const auto changes = detail::to_c_list(updates);
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_update_descriptor_table(native(), detail::to_c(table), changes.data(),
                                                                      detail::count(changes), &error);
      return detail::done(status, error);
    }

    [[nodiscard]] auto create_graphics_pipeline(const GraphicsPipelineOptions &options) -> Result<Pipeline>
    {
      IaghiGraphicsPipelineOptions wanted = detail::to_c(options);
      const auto color_formats = detail::to_c_list(options.color_formats);
      wanted.color_formats = color_formats.data();
      wanted.color_format_count = detail::count(color_formats);
      const auto binding_layouts = detail::to_c_list(options.binding_layouts);
      wanted.binding_layouts = binding_layouts.data();
      wanted.binding_layout_count = detail::count(binding_layouts);
      const auto vertex_bindings = detail::to_c_list(options.vertex_bindings);
      wanted.vertex_bindings = vertex_bindings.data();
      wanted.vertex_binding_count = detail::count(vertex_bindings);
      const auto vertex_attributes = detail::to_c_list(options.vertex_attributes);
      wanted.vertex_attributes = vertex_attributes.data();
      wanted.vertex_attribute_count = detail::count(vertex_attributes);
      const auto push_constant_ranges = detail::to_c_list(options.push_constant_ranges);
      wanted.push_constant_ranges = push_constant_ranges.data();
      wanted.push_constant_range_count = detail::count(push_constant_ranges);
      IaghiPipeline made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_create_graphics_pipeline(native(), &wanted, &made, &error);
      return detail::made<Pipeline>(status, error, made);
    }

    [[nodiscard]] auto create_compute_pipeline(const ComputePipelineOptions &options) -> Result<Pipeline>
    {
      IaghiComputePipelineOptions wanted = detail::to_c(options);
      const auto binding_layouts = detail::to_c_list(options.binding_layouts);
      wanted.binding_layouts = binding_layouts.data();
      wanted.binding_layout_count = detail::count(binding_layouts);
      const auto push_constant_ranges = detail::to_c_list(options.push_constant_ranges);
      wanted.push_constant_ranges = push_constant_ranges.data();
      wanted.push_constant_range_count = detail::count(push_constant_ranges);
      IaghiPipeline made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_create_compute_pipeline(native(), &wanted, &made, &error);
      return detail::made<Pipeline>(status, error, made);
    }

    auto destroy_pipeline(Pipeline pipeline) -> bool
    {
      return iaghi_device_destroy_pipeline(native(), detail::to_c(pipeline));
    }

    /** @brief Starts the next picture. There is none if the window cannot be drawn on just now: try again later. */
    [[nodiscard]] auto begin_frame() -> Result<std::optional<Frame>>
    {
      IaghiFrame *made = nullptr;
      IaghiError *error = nullptr;
      if (const IaghiStatus status = iaghi_device_begin_frame(native(), &made, &error); status != IAGHI_STATUS_OK)
        return detail::take(status, error);
      std::optional<Frame> frame;
      if (made != nullptr)
        frame.emplace(Frame(made));
      return frame;
    }

    /** @brief Runs commands at once, without a frame, and waits for them. record(commands) must not throw. */
    template<typename F> [[nodiscard]] auto execute(F &&record) -> Result<void>
    {
      using Record = std::remove_reference_t<F>;
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_execute(
          native(),
          [](IaghiCommands *recorder, void *function) noexcept {
            Commands commands(recorder);
            (*static_cast<Record *>(function))(commands);
          },
          const_cast<std::remove_const_t<Record> *>(std::addressof(record)), &error);
      return detail::done(status, error);
    }

    /** @brief Waits until the GPU has done everything that it got. */
    auto wait_idle() -> void
    {
      iaghi_device_wait_idle(native());
    }

    [[nodiscard]] auto resize(std::uint32_t width, std::uint32_t height) -> Result<void>
    {
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_resize(native(), width, height, &error);
      return detail::done(status, error);
    }

    [[nodiscard]] auto screen_size() const -> Size
    {
      const IaghiSize size = iaghi_device_get_screen_size(m_handle.get());
      return Size{size.width, size.height};
    }

    [[nodiscard]] auto screen_format() const -> Format
    {
      return static_cast<Format>(iaghi_device_get_screen_format(m_handle.get()));
    }

    [[nodiscard]] auto screen_depth_format() const -> Format
    {
      return static_cast<Format>(iaghi_device_get_screen_depth_format(m_handle.get()));
    }

    [[nodiscard]] auto frame_count() const -> std::uint32_t
    {
      return iaghi_device_get_frame_count(m_handle.get());
    }

    [[nodiscard]] auto read_screen_into(Span<std::uint8_t> out) -> Result<void>
    {
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_device_read_screen(native(), out.data(), out.size(), &error);
      return detail::done(status, error);
    }

    /** @brief For a function of iaghi.h. It stays with this object. */
    [[nodiscard]] auto native() noexcept -> IaghiDevice *
    {
      return m_handle.get();
    }

private:
    explicit Device(IaghiDevice *handle) : m_handle(handle)
    {
    }

    detail::Handle<IaghiDevice, iaghi_device_destroy> m_handle;
  };

  /** @brief Shortcuts that need other libraries. */
  namespace utils
  {
    using RgbaImageOptions = iaghi::RgbaImageOptions;

    [[nodiscard]] inline auto create_image_from_rgba(Device &device, std::uint32_t width, std::uint32_t height,
                                                     Span<const std::uint8_t> texels,
                                                     const RgbaImageOptions &options = {}) -> Result<Image>
    {
      const IaghiRgbaImageOptions wanted = detail::to_c(options);
      IaghiImage made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_utils_create_image_from_rgba(device.native(), width, height, texels.data(),
                                                                    texels.size(), &wanted, &made, &error);
      return detail::made<Image>(status, error, made);
    }

    [[nodiscard]] inline auto load_image(Device &device, const std::string &path, const RgbaImageOptions &options = {})
        -> Result<Image>
    {
      const IaghiRgbaImageOptions wanted = detail::to_c(options);
      IaghiImage made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_utils_load_image(device.native(), path.c_str(), &wanted, &made, &error);
      return detail::made<Image>(status, error, made);
    }

    [[nodiscard]] inline auto create_checkerboard_image(Device &device) -> Result<Image>
    {
      IaghiImage made{};
      IaghiError *error = nullptr;
      const IaghiStatus status = iaghi_utils_create_checkerboard_image(device.native(), &made, &error);
      return detail::made<Image>(status, error, made);
    }

    [[nodiscard]] inline auto create_shader_from_glsl(Device &device, const std::string &code, ShaderStage stage)
        -> Result<Shader>
    {
      IaghiShader made{};
      IaghiError *error = nullptr;
      const IaghiStatus status =
          iaghi_utils_create_shader_from_glsl(device.native(), code.c_str(), detail::to_c(stage), &made, &error);
      return detail::made<Shader>(status, error, made);
    }
  } // namespace utils
} // namespace iaghi
