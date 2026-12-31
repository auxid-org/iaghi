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
 * @file iaghi.h
 * @brief The IAGHI C API (C99).
 *
 * Conventions, the same in all C libraries of auxid-org:
 * - Functions that can fail return an IaghiStatus. 0 (IAGHI_STATUS_OK) is success. The numbers mean the same in every
 *   library, and new ones may come: accept those that you do not know.
 * - Their last parameter is an optional `IaghiError **out_error`. After a failure it has the text, and you free it with
 *   iaghi_error_destroy(). After a success it is NULL. Pass NULL if you do not need it.
 * - After a failure, every other out_ parameter is NULL or 0.
 * - What you get as an `out_` pointer to a handle is yours. Free it with its _destroy function, which takes NULL too.
 *   Devices and frames can be destroyed in any order.
 * - Buffers, images and the like are numbers in a struct, which can be copied. The device ends everything that is left
 *   when it goes. A number from before that is an error wherever it is used, and never means something newer. 0 is
 * none.
 * - Get a struct of options from its _init function, which sets the defaults. NULL instead of options means all
 * defaults.
 * - Text is UTF-8 and ends in NUL. NULL is an empty text.
 * - A device, and everything of it, is for one thread at a time. Different devices can be used at the same time.
 * - A handle of this library must not be given to another copy of it.
 */

#ifndef IAGHI_IAGHI_H
#define IAGHI_IAGHI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(IAGHI_SHARED_BUILD)
#  if defined(_WIN32) || defined(__CYGWIN__)
#    if defined(IAGHI_BUILDING_LIBRARY)
#      define IAGHI_API __declspec(dllexport)
#    else
#      define IAGHI_API __declspec(dllimport)
#    endif
#  elif defined(IAGHI_BUILDING_LIBRARY)
#    define IAGHI_API __attribute__((visibility("default")))
#  else
#    define IAGHI_API
#  endif
#else
#  define IAGHI_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

  /* ---- Version ---- */

#define IAGHI_VERSION_MAJOR 0
#define IAGHI_VERSION_MINOR 1
#define IAGHI_VERSION_PATCH 0

/** @brief Packs a version as (major << 22) | (minor << 12) | patch. */
#define IAGHI_MAKE_VERSION(major, minor, patch)                                                                        \
  ((((uint32_t) (major)) << 22) | (((uint32_t) (minor)) << 12) | ((uint32_t) (patch)))

/** @brief The version of this header. */
#define IAGHI_HEADER_VERSION IAGHI_MAKE_VERSION(IAGHI_VERSION_MAJOR, IAGHI_VERSION_MINOR, IAGHI_VERSION_PATCH)

  /** @brief The version of the linked library, packed like IAGHI_MAKE_VERSION. */
  IAGHI_API uint32_t iaghi_version(void);

  /* ---- Status and errors ---- */

  typedef int32_t IaghiStatus;
#define IAGHI_STATUS_OK 0                 /**< No error. */
#define IAGHI_STATUS_INVALID_ARGUMENT 1   /**< The caller passed something wrong. */
#define IAGHI_STATUS_OUT_OF_MEMORY 2      /**< There is not enough memory. */
#define IAGHI_STATUS_IO_ERROR 3           /**< A file or a device failed. */
#define IAGHI_STATUS_UNSUPPORTED 4        /**< The system cannot do this. */
#define IAGHI_STATUS_PARSE_ERROR 5        /**< The input is malformed. */
#define IAGHI_STATUS_LIMIT_EXCEEDED 6     /**< More than a limit allows. */
#define IAGHI_STATUS_VALIDATION_FAILED 7  /**< It could be read, but breaks a rule. */
#define IAGHI_STATUS_CANCELLED 8          /**< The caller asked to stop. */
#define IAGHI_STATUS_INTERNAL 9           /**< A bug in the library. */
#define IAGHI_STATUS_NOT_FOUND 10         /**< There is no such thing. */
#define IAGHI_STATUS_TIMEOUT 11           /**< The time was over. */
#define IAGHI_STATUS_CLOSED 12            /**< The other side is gone. */
#define IAGHI_STATUS_PERMISSION_DENIED 13 /**< The system does not allow it. */
#define IAGHI_STATUS_ALREADY_EXISTS 14    /**< It is there already. */
#define IAGHI_STATUS_INVALID_STATE 15     /**< Not now, or not in this order. */
#define IAGHI_STATUS_FAILED 16            /**< Something else. The text says what. */

  /** @brief A stable name for a status, such as "not_found". "unknown" for other numbers. */
  IAGHI_API const char *iaghi_status_name(IaghiStatus status);

  /** @brief IAGHI_STATUS_OK if the linked library fits this header: pass IAGHI_HEADER_VERSION. */
  IAGHI_API IaghiStatus iaghi_check_version(uint32_t header_version);

  /** @brief Text with its size in bytes. It also ends in NUL. */
  typedef struct IaghiText
  {
    const char *data;
    uint32_t size;
  } IaghiText;

  /** @brief What went wrong in one call. */
  typedef struct IaghiError IaghiError;
  IAGHI_API IaghiStatus iaghi_error_get_status(const IaghiError *error);
  IAGHI_API IaghiText iaghi_error_get_message(const IaghiError *error);
  IAGHI_API void iaghi_error_destroy(IaghiError *error);

  /** @brief Gets the message of a bug in IAGHI, and where it was found. */
  typedef void (*IaghiPanicHook)(const char *message, const char *file, uint32_t line);

  /**
   * @brief Sets what is called before a bug that IAGHI finds in itself ends the program, for example to log it.
   *
   * The program ends in any case. NULL removes the hook. Mistakes in the calls never lead here: they give a status.
   */
  IAGHI_API void iaghi_set_panic_hook(IaghiPanicHook hook);

  /* ---- Values ---- */

  /** @brief Image usage flags (sampled, storage, render target, transfer). */
  typedef uint32_t IaghiImageUsage;
#define IAGHI_IMAGE_USAGE_SAMPLED 0x1
#define IAGHI_IMAGE_USAGE_STORAGE 0x2
#define IAGHI_IMAGE_USAGE_COLOR_TARGET 0x4
#define IAGHI_IMAGE_USAGE_DEPTH_TARGET 0x8
#define IAGHI_IMAGE_USAGE_TRANSFER_SRC 0x10
#define IAGHI_IMAGE_USAGE_TRANSFER_DST 0x20

  /** @brief Texel and block-compressed surface formats. */
  typedef int32_t IaghiFormat;
#define IAGHI_FORMAT_UNDEFINED 0
#define IAGHI_FORMAT_R8_UNORM 1
#define IAGHI_FORMAT_R8G8B8A8_UNORM 2
#define IAGHI_FORMAT_R8G8B8A8_SRGB 3
#define IAGHI_FORMAT_B8G8R8A8_SRGB 4
#define IAGHI_FORMAT_B8G8R8A8_UNORM 5
#define IAGHI_FORMAT_R32_UINT 6
#define IAGHI_FORMAT_R32_FLOAT 7
#define IAGHI_FORMAT_R32G32_FLOAT 8
#define IAGHI_FORMAT_R32G32B32_FLOAT 9
#define IAGHI_FORMAT_R32G32B32A32_FLOAT 10
#define IAGHI_FORMAT_D16_UNORM 11
#define IAGHI_FORMAT_D16_UNORM_S8_UINT 12
#define IAGHI_FORMAT_D24_UNORM_S8_UINT 13
#define IAGHI_FORMAT_D32_SFLOAT 14
#define IAGHI_FORMAT_D32_SFLOAT_S8_UINT 15
#define IAGHI_FORMAT_BC1_RGB_UNORM_BLOCK 16
#define IAGHI_FORMAT_BC1_RGB_SRGB_BLOCK 17
#define IAGHI_FORMAT_BC1_RGBA_UNORM_BLOCK 18
#define IAGHI_FORMAT_BC1_RGBA_SRGB_BLOCK 19
#define IAGHI_FORMAT_BC2_UNORM_BLOCK 20
#define IAGHI_FORMAT_BC2_SRGB_BLOCK 21
#define IAGHI_FORMAT_BC3_UNORM_BLOCK 22
#define IAGHI_FORMAT_BC3_SRGB_BLOCK 23
#define IAGHI_FORMAT_BC5_UNORM_BLOCK 24
#define IAGHI_FORMAT_BC5_SNORM_BLOCK 25

  /** @brief Image dimensionality (2D, 3D, cube, array). */
  typedef int32_t IaghiImageType;
#define IAGHI_IMAGE_TYPE_IMAGE_2D 0
#define IAGHI_IMAGE_TYPE_IMAGE_3D 1
#define IAGHI_IMAGE_TYPE_CUBE 2
#define IAGHI_IMAGE_TYPE_ARRAY_2D 3

  /** @brief Shader pipeline stage mask. */
  typedef uint32_t IaghiShaderStage;
#define IAGHI_SHADER_STAGE_VERTEX 0x1
#define IAGHI_SHADER_STAGE_FRAGMENT 0x2
#define IAGHI_SHADER_STAGE_COMPUTE 0x4

  /** @brief Buffer usage flags (vertex, index, uniform, storage, transfer, indirect). */
  typedef uint32_t IaghiBufferUsage;
#define IAGHI_BUFFER_USAGE_VERTEX 0x1
#define IAGHI_BUFFER_USAGE_INDEX 0x2
#define IAGHI_BUFFER_USAGE_STATIC_UNIFORM 0x4
#define IAGHI_BUFFER_USAGE_STATIC_STORAGE 0x8
#define IAGHI_BUFFER_USAGE_FRAME_BOUND_UNIFORM 0x10
#define IAGHI_BUFFER_USAGE_FRAME_BOUND_STORAGE 0x20
#define IAGHI_BUFFER_USAGE_DYNAMIC_OFFSET_UNIFORM 0x40
#define IAGHI_BUFFER_USAGE_DYNAMIC_OFFSET_STORAGE 0x80
#define IAGHI_BUFFER_USAGE_TRANSFER_SRC 0x100
#define IAGHI_BUFFER_USAGE_TRANSFER_DST 0x200
#define IAGHI_BUFFER_USAGE_INDIRECT 0x400

  /** @brief Simplified resource state for pipeline barriers (replaces Vulkan access/layout flags). */
  typedef int32_t IaghiResourceState;
#define IAGHI_RESOURCE_STATE_UNDEFINED 0
#define IAGHI_RESOURCE_STATE_GENERAL_READ 1
#define IAGHI_RESOURCE_STATE_GENERAL_WRITE 2
#define IAGHI_RESOURCE_STATE_COLOR_TARGET 3
#define IAGHI_RESOURCE_STATE_DEPTH_TARGET 4
#define IAGHI_RESOURCE_STATE_PRESENT 5

  /** @brief Descriptor binding type for layout entries and updates. */
  typedef int32_t IaghiBindingType;
#define IAGHI_BINDING_TYPE_UNIFORM_BUFFER 0
#define IAGHI_BINDING_TYPE_STORAGE_BUFFER 1
#define IAGHI_BINDING_TYPE_DYNAMIC_UNIFORM_BUFFER 2
#define IAGHI_BINDING_TYPE_DYNAMIC_STORAGE_BUFFER 3
#define IAGHI_BINDING_TYPE_SAMPLED_IMAGE 4
#define IAGHI_BINDING_TYPE_STORAGE_IMAGE 5
#define IAGHI_BINDING_TYPE_SAMPLER 6
#define IAGHI_BINDING_TYPE_COMBINED_IMAGE_SAMPLER 7

  /** @brief Vertex input rate (per-vertex or per-instance). */
  typedef int32_t IaghiInputRate;
#define IAGHI_INPUT_RATE_VERTEX 0
#define IAGHI_INPUT_RATE_INSTANCE 1

  /** @brief Polygon rasterization mode. */
  typedef int32_t IaghiPolygonMode;
#define IAGHI_POLYGON_MODE_FILL 0
#define IAGHI_POLYGON_MODE_LINE 1
#define IAGHI_POLYGON_MODE_POINT 2

  /** @brief Face culling mode for triangles. */
  typedef int32_t IaghiCullMode;
#define IAGHI_CULL_MODE_NONE 0
#define IAGHI_CULL_MODE_BACK 1
#define IAGHI_CULL_MODE_FRONT 2

  /** @brief Fragment color blending preset. */
  typedef int32_t IaghiBlendMode;
#define IAGHI_BLEND_MODE_OPAQUE 0
#define IAGHI_BLEND_MODE_ALPHA 1
#define IAGHI_BLEND_MODE_PREMULTIPLIED 2
#define IAGHI_BLEND_MODE_ADDITIVE 3
#define IAGHI_BLEND_MODE_MULTIPLY 4
#define IAGHI_BLEND_MODE_MODULATE 5

  /** @brief Primitive topology for assembly. */
  typedef int32_t IaghiPrimitiveType;
#define IAGHI_PRIMITIVE_TYPE_POINT_LIST 0
#define IAGHI_PRIMITIVE_TYPE_LINE_LIST 1
#define IAGHI_PRIMITIVE_TYPE_LINE_STRIP 2
#define IAGHI_PRIMITIVE_TYPE_TRIANGLE_LIST 3
#define IAGHI_PRIMITIVE_TYPE_TRIANGLE_STRIP 4

  typedef int32_t IaghiIndexType;
#define IAGHI_INDEX_TYPE_U16 0
#define IAGHI_INDEX_TYPE_U32 1

  typedef struct IaghiBuffer
  {
    uint64_t value;
  } IaghiBuffer;

  typedef struct IaghiImage
  {
    uint64_t value;
  } IaghiImage;

  typedef struct IaghiSampler
  {
    uint64_t value;
  } IaghiSampler;

  typedef struct IaghiShader
  {
    uint64_t value;
  } IaghiShader;

  typedef struct IaghiPipeline
  {
    uint64_t value;
  } IaghiPipeline;

  typedef struct IaghiBindingLayout
  {
    uint64_t value;
  } IaghiBindingLayout;

  typedef struct IaghiDescriptorTable
  {
    uint64_t value;
  } IaghiDescriptorTable;

/** @brief In the barriers: up to the end. */
#define IAGHI_ALL_THE_REST UINT32_MAX

  /**
   * @brief Makes what a window is drawn on.
   *
   * instance is a VkInstance, and the result a VkSurfaceKHR, or NULL if it failed. The device owns it afterwards.
   */
  typedef void *(*IaghiCreateSurface)(void *instance, void *user_data);

  /** @brief What iaghi_device_create() makes. */
  typedef struct IaghiDeviceOptions
  {
    uint32_t struct_size; /**< Set by the _init function. */
    const char *app_name;
    bool has_validation; /**< Turns on the checks of the driver, which are slow. What they find is logged. */
    uint32_t width;      /**< Of the window, or of the picture if there is none. */
    uint32_t height;
    IaghiCreateSurface
        create_surface; /**< Without one it draws off-screen, and iaghi_device_read_screen() gives the picture. */
    void *user_data;    /**< create_surface gets it. */
    uint32_t max_uniform_buffer_count; /**< How much of each kind can be in all descriptor tables together. */
    uint32_t max_storage_buffer_count;
    uint32_t max_sampled_image_count;
    uint32_t max_storage_image_count;
    uint32_t max_sampler_count;
  } IaghiDeviceOptions;

  static inline IaghiDeviceOptions iaghi_device_options_init(void)
  {
    IaghiDeviceOptions value;
    memset(&value, 0, sizeof(value));
    value.struct_size = (uint32_t) sizeof(value);
    value.app_name = "IAGHI";
    value.width = 1280;
    value.height = 720;
    value.max_uniform_buffer_count = 1000;
    value.max_storage_buffer_count = 1000;
    value.max_sampled_image_count = 1000;
    value.max_storage_image_count = 1000;
    value.max_sampler_count = 1000;
    return value;
  }

  /** @brief A buffer. */
  typedef struct IaghiBufferOptions
  {
    uint32_t struct_size; /**< Set by the _init function. */
    uint64_t size;        /**< In bytes. For a frame-bound buffer, of the part for one frame. */
    IaghiBufferUsage usage;
    bool is_cpu_visible; /**< Whether the CPU can write it without a copy on the GPU, and read it. */
    const void *data;    /**< What is in it at the start, or NULL. Can be shorter than the buffer. */
    uint64_t data_size;  /**< In bytes. */
    const char *name;    /**< For debuggers. */
  } IaghiBufferOptions;

  static inline IaghiBufferOptions iaghi_buffer_options_init(void)
  {
    IaghiBufferOptions value;
    memset(&value, 0, sizeof(value));
    value.struct_size = (uint32_t) sizeof(value);
    value.usage = IAGHI_BUFFER_USAGE_VERTEX;
    return value;
  }

  /** @brief An image. */
  typedef struct IaghiImageOptions
  {
    uint32_t struct_size; /**< Set by the _init function. */
    uint32_t width;
    uint32_t height;
    uint32_t depth;       /**< Only for IAGHI_IMAGE_TYPE_IMAGE_3D. */
    uint32_t layer_count; /**< 6 for a cube, and any number for an array. */
    uint32_t mip_level_count;
    IaghiFormat format;
    IaghiImageType type;
    IaghiImageUsage usage;
    const char *name; /**< For debuggers. */
  } IaghiImageOptions;

  static inline IaghiImageOptions iaghi_image_options_init(void)
  {
    IaghiImageOptions value;
    memset(&value, 0, sizeof(value));
    value.struct_size = (uint32_t) sizeof(value);
    value.width = 1;
    value.height = 1;
    value.depth = 1;
    value.layer_count = 1;
    value.mip_level_count = 1;
    value.format = IAGHI_FORMAT_R8G8B8A8_UNORM;
    value.type = IAGHI_IMAGE_TYPE_IMAGE_2D;
    value.usage = IAGHI_IMAGE_USAGE_SAMPLED | IAGHI_IMAGE_USAGE_TRANSFER_SRC | IAGHI_IMAGE_USAGE_TRANSFER_DST;
    return value;
  }

  /** @brief How a shader reads an image. */
  typedef struct IaghiSamplerOptions
  {
    uint32_t struct_size; /**< Set by the _init function. */
    bool is_linear;       /**< Mixes texels that are next to each other, and otherwise takes the nearest. */
    bool is_repeating;    /**< Outside of 0 to 1, the image starts again. Otherwise its edge goes on. */
    const char *name;     /**< For debuggers. */
  } IaghiSamplerOptions;

  static inline IaghiSamplerOptions iaghi_sampler_options_init(void)
  {
    IaghiSamplerOptions value;
    memset(&value, 0, sizeof(value));
    value.struct_size = (uint32_t) sizeof(value);
    value.is_linear = true;
    value.is_repeating = true;
    return value;
  }

  /** @brief What the functions of iaghi_utils_ make. */
  typedef struct IaghiRgbaImageOptions
  {
    uint32_t struct_size; /**< Set by the _init function. */
    IaghiFormat format;
    bool has_mip_maps;
    const char *name; /**< For debuggers. */
  } IaghiRgbaImageOptions;

  static inline IaghiRgbaImageOptions iaghi_rgba_image_options_init(void)
  {
    IaghiRgbaImageOptions value;
    memset(&value, 0, sizeof(value));
    value.struct_size = (uint32_t) sizeof(value);
    value.format = IAGHI_FORMAT_R8G8B8A8_SRGB;
    value.has_mip_maps = true;
    return value;
  }

  /** @brief One place in a table for a buffer, image or sampler. */
  typedef struct IaghiBindingLayoutEntry
  {
    uint32_t binding; /**< The number that the shader uses. */
    uint32_t count;   /**< More than one makes it an array. */
    IaghiShaderStage stages;
    IaghiBindingType type;
    bool is_bindless; /**< Elements may be missing if no shader reads them, and may be added while a frame uses the
                         table. */
    bool is_read_only;
    bool is_depth_image; /**< The image has a depth format, such as a shadow map. WebGPU has to know that, and Vulkan
                            ignores it. */
  } IaghiBindingLayoutEntry;

  static inline IaghiBindingLayoutEntry iaghi_binding_layout_entry_init(void)
  {
    IaghiBindingLayoutEntry value;
    memset(&value, 0, sizeof(value));
    value.count = 1;
    value.stages = IAGHI_SHADER_STAGE_FRAGMENT;
    value.type = IAGHI_BINDING_TYPE_UNIFORM_BUFFER;
    return value;
  }

  /** @brief How far it is from one vertex, or instance, to the next in a vertex buffer. */
  typedef struct IaghiVertexBinding
  {
    uint32_t binding;
    uint32_t stride;
    IaghiInputRate input_rate;
  } IaghiVertexBinding;

  /** @brief Where one input of the vertex shader is. */
  typedef struct IaghiVertexAttribute
  {
    uint32_t location;
    uint32_t binding;
    IaghiFormat format;
    uint32_t offset;
  } IaghiVertexAttribute;

  /** @brief Offset and size are in bytes. The web has no push constants. */
  typedef struct IaghiPushConstantRange
  {
    uint32_t offset;
    uint32_t size;
    IaghiShaderStage stages;
  } IaghiPushConstantRange;

  /** @brief Puts something in one place of a table. The layout says which of the members it needs, and zeros are none.
   */
  typedef struct IaghiDescriptorUpdate
  {
    uint32_t binding;
    uint32_t array_element;
    IaghiBuffer buffer;
    uint64_t buffer_offset; /**< The part of the buffer in bytes. A range of 0 goes to the end. */
    uint64_t buffer_range;
    IaghiImage image;
    IaghiSampler sampler;
  } IaghiDescriptorUpdate;

  /** @brief How to draw. */
  typedef struct IaghiGraphicsPipelineOptions
  {
    uint32_t struct_size; /**< Set by the _init function. */
    IaghiShader vertex_shader;
    IaghiShader fragment_shader;
    const IaghiFormat *color_formats; /**< Of what it draws on. If there are none, those of the screen. */
    uint32_t color_format_count;
    IaghiFormat depth_format; /**< Of the depth image of the pass. It must also be set if there is one and this pipeline
                               * has no depth test. If it is not set, a pipeline for the screen with a depth test gets
                               * that of the screen. */
    bool has_depth_test;      /**< Also writes to the depth image. */
    IaghiCullMode cull_mode;
    IaghiBlendMode blend_mode;
    IaghiPolygonMode polygon_mode;
    IaghiPrimitiveType primitive_type;
    const IaghiBindingLayout *binding_layouts; /**< The place in the list is the `set` in the shader. */
    uint32_t binding_layout_count;
    const IaghiVertexBinding *vertex_bindings;
    uint32_t vertex_binding_count;
    const IaghiVertexAttribute *vertex_attributes;
    uint32_t vertex_attribute_count;
    const IaghiPushConstantRange *push_constant_ranges;
    uint32_t push_constant_range_count;
  } IaghiGraphicsPipelineOptions;

  static inline IaghiGraphicsPipelineOptions iaghi_graphics_pipeline_options_init(void)
  {
    IaghiGraphicsPipelineOptions value;
    memset(&value, 0, sizeof(value));
    value.struct_size = (uint32_t) sizeof(value);
    value.has_depth_test = true;
    value.cull_mode = IAGHI_CULL_MODE_BACK;
    value.blend_mode = IAGHI_BLEND_MODE_ALPHA;
    value.polygon_mode = IAGHI_POLYGON_MODE_FILL;
    value.primitive_type = IAGHI_PRIMITIVE_TYPE_TRIANGLE_LIST;
    return value;
  }

  /** @brief How to compute. */
  typedef struct IaghiComputePipelineOptions
  {
    uint32_t struct_size; /**< Set by the _init function. */
    IaghiShader compute_shader;
    const IaghiBindingLayout *binding_layouts; /**< The place in the list is the `set` in the shader. */
    uint32_t binding_layout_count;
    const IaghiPushConstantRange *push_constant_ranges;
    uint32_t push_constant_range_count;
  } IaghiComputePipelineOptions;

  static inline IaghiComputePipelineOptions iaghi_compute_pipeline_options_init(void)
  {
    IaghiComputePipelineOptions value;
    memset(&value, 0, sizeof(value));
    value.struct_size = (uint32_t) sizeof(value);
    return value;
  }

  /** @brief What a pass draws on. */
  typedef struct IaghiColorAttachment
  {
    IaghiImage image; /**< None is the screen. */
    float clear_color[4];
    bool is_cleared; /**< Otherwise it starts with what is in the image. */
    bool is_stored;
  } IaghiColorAttachment;

  static inline IaghiColorAttachment iaghi_color_attachment_init(void)
  {
    IaghiColorAttachment value;
    memset(&value, 0, sizeof(value));
    value.clear_color[3] = 1.0f;
    value.is_cleared = true;
    value.is_stored = true;
    return value;
  }

  /** @brief Where a pass keeps the depth. */
  typedef struct IaghiDepthAttachment
  {
    IaghiImage image; /**< None is the depth image of the screen. */
    float clear_depth;
    bool is_cleared;
    bool is_stored;
  } IaghiDepthAttachment;

  static inline IaghiDepthAttachment iaghi_depth_attachment_init(void)
  {
    IaghiDepthAttachment value;
    memset(&value, 0, sizeof(value));
    value.clear_depth = 1.0f;
    value.is_cleared = true;
    return value;
  }

  /** @brief What iaghi_commands_begin_render_pass() starts. */
  typedef struct IaghiRenderPassOptions
  {
    uint32_t struct_size; /**< Set by the _init function. */
    uint32_t width;       /**< 0 is the size of the screen. */
    uint32_t height;
    const IaghiColorAttachment *colors;
    uint32_t color_count;
    const IaghiDepthAttachment *depth; /**< NULL for none. */
  } IaghiRenderPassOptions;

  static inline IaghiRenderPassOptions iaghi_render_pass_options_init(void)
  {
    IaghiRenderPassOptions value;
    memset(&value, 0, sizeof(value));
    value.struct_size = (uint32_t) sizeof(value);
    return value;
  }

  /** @brief Says that what comes before the barrier uses an image in one way, and what comes after it in another. */
  typedef struct IaghiImageBarrier
  {
    IaghiImage image;
    IaghiResourceState before;
    IaghiResourceState after;
    uint32_t first_mip_level;
    uint32_t mip_level_count;
    uint32_t first_layer;
    uint32_t layer_count;
  } IaghiImageBarrier;

  static inline IaghiImageBarrier iaghi_image_barrier_init(void)
  {
    IaghiImageBarrier value;
    memset(&value, 0, sizeof(value));
    value.before = IAGHI_RESOURCE_STATE_UNDEFINED;
    value.after = IAGHI_RESOURCE_STATE_GENERAL_READ;
    value.mip_level_count = IAGHI_ALL_THE_REST;
    value.layer_count = IAGHI_ALL_THE_REST;
    return value;
  }

  /** @brief The same for all of a buffer. */
  typedef struct IaghiBufferBarrier
  {
    IaghiBuffer buffer;
    IaghiResourceState before;
    IaghiResourceState after;
  } IaghiBufferBarrier;

  static inline IaghiBufferBarrier iaghi_buffer_barrier_init(void)
  {
    IaghiBufferBarrier value;
    memset(&value, 0, sizeof(value));
    value.before = IAGHI_RESOURCE_STATE_GENERAL_WRITE;
    value.after = IAGHI_RESOURCE_STATE_GENERAL_READ;
    return value;
  }

  typedef struct IaghiSize
  {
    uint32_t width;
    uint32_t height;
  } IaghiSize;

  IAGHI_API bool iaghi_format_is_depth(IaghiFormat format);
  /** @brief Whether it has blocks (BC). */
  IAGHI_API bool iaghi_format_is_compressed(IaghiFormat format);
  /** @brief Bytes of one block: 8 or 16, and 0 for a format without blocks. */
  IAGHI_API uint32_t iaghi_format_get_block_size(IaghiFormat format);
  /** @brief Bytes of one texel, and 0 for a format with blocks. */
  IAGHI_API uint32_t iaghi_format_get_byte_size(IaghiFormat format);
  /** @brief How many mip levels an image of this size can have, down to one texel. */
  IAGHI_API uint32_t iaghi_mip_level_count_of(uint32_t width, uint32_t height, uint32_t depth);

  typedef struct IaghiDevice IaghiDevice;     /**< A GPU, and the window or picture that it draws on. */
  typedef struct IaghiFrame IaghiFrame;       /**< One picture. */
  typedef struct IaghiCommands IaghiCommands; /**< Collects work for the GPU. It belongs to a frame or to one call. */

  /* ---- Device ---- */

  IAGHI_API IaghiStatus iaghi_device_create(const IaghiDeviceOptions *options, IaghiDevice **out_device,
                                            IaghiError **out_error);
  /** @brief Waits for the GPU. A frame that is still there keeps the device until it ends. */
  IAGHI_API void iaghi_device_destroy(IaghiDevice *device);

  /** @brief Waits until the GPU has done everything that it got. */
  IAGHI_API void iaghi_device_wait_idle(IaghiDevice *device);
  /** @brief After the size of the window has changed. No frame may be open. */
  IAGHI_API IaghiStatus iaghi_device_resize(IaghiDevice *device, uint32_t width, uint32_t height,
                                            IaghiError **out_error);
  IAGHI_API IaghiSize iaghi_device_get_screen_size(const IaghiDevice *device);
  IAGHI_API IaghiFormat iaghi_device_get_screen_format(const IaghiDevice *device);
  /** @brief Of the depth image that an IaghiDepthAttachment without an image means. */
  IAGHI_API IaghiFormat iaghi_device_get_screen_depth_format(const IaghiDevice *device);
  /** @brief How many frames there can be at the same time, and copies of frame-bound things. */
  IAGHI_API uint32_t iaghi_device_get_frame_count(const IaghiDevice *device);
  /**
   * @brief Gives the last picture, in the format of the screen and row by row.
   *
   * @param size width * height * 4 bytes. Without a window this always works, and with one it depends on the system.
   */
  IAGHI_API IaghiStatus iaghi_device_read_screen(IaghiDevice *device, void *buffer, uint64_t size,
                                                 IaghiError **out_error);

  /* ---- What a device makes ----
   *
   * What is destroyed is freed when the GPU does not use it any more, so there is no need to wait. The result is false
   * if it was gone already. */

  IAGHI_API IaghiStatus iaghi_device_create_buffer(IaghiDevice *device, const IaghiBufferOptions *options,
                                                   IaghiBuffer *out_buffer, IaghiError **out_error);
  IAGHI_API bool iaghi_device_destroy_buffer(IaghiDevice *device, IaghiBuffer buffer);
  /**
   * @brief Writes size bytes at offset. Do not write what the GPU may be reading.
   *
   * A frame-bound buffer has one part for each frame, and only the part of the frame that was begun can be written.
   * Writing a buffer that is not CPU-visible waits for the GPU.
   */
  IAGHI_API IaghiStatus iaghi_device_write_buffer(IaghiDevice *device, IaghiBuffer buffer, const void *data,
                                                  uint64_t size, uint64_t offset, IaghiError **out_error);
  /** @brief Reads size bytes from offset of a CPU-visible buffer that is not frame-bound. */
  IAGHI_API IaghiStatus iaghi_device_read_buffer(IaghiDevice *device, IaghiBuffer buffer, void *data, uint64_t size,
                                                 uint64_t offset, IaghiError **out_error);

  IAGHI_API IaghiStatus iaghi_device_create_image(IaghiDevice *device, const IaghiImageOptions *options,
                                                  IaghiImage *out_image, IaghiError **out_error);
  IAGHI_API bool iaghi_device_destroy_image(IaghiDevice *device, IaghiImage image);
  /**
   * @brief Fills all layers, one after the other without gaps, and leaves the image ready for shaders to read.
   *
   * Of a format with blocks, texels has every mip level of the first layer, then of the next. Of any other it has only
   * the first level, and makes_mip_maps fills the smaller ones.
   */
  IAGHI_API IaghiStatus iaghi_device_upload_image(IaghiDevice *device, IaghiImage image, const void *texels,
                                                  uint64_t size, bool makes_mip_maps, IaghiError **out_error);

  IAGHI_API IaghiStatus iaghi_device_create_sampler(IaghiDevice *device, const IaghiSamplerOptions *options,
                                                    IaghiSampler *out_sampler, IaghiError **out_error);
  IAGHI_API bool iaghi_device_destroy_sampler(IaghiDevice *device, IaghiSampler sampler);

  /** @brief For Vulkan. The function in it is called main. */
  IAGHI_API IaghiStatus iaghi_device_create_shader_from_spirv(IaghiDevice *device, const uint32_t *code,
                                                              uint32_t word_count, IaghiShaderStage stage,
                                                              IaghiShader *out_shader, IaghiError **out_error);
  /** @brief Pipelines that were made with it go on. */
  IAGHI_API bool iaghi_device_destroy_shader(IaghiDevice *device, IaghiShader shader);

  IAGHI_API IaghiStatus iaghi_device_create_binding_layout(IaghiDevice *device, const IaghiBindingLayoutEntry *entries,
                                                           uint32_t entry_count, IaghiBindingLayout *out_layout,
                                                           IaghiError **out_error);
  /** @brief Tables and pipelines that were made with it go on. */
  IAGHI_API bool iaghi_device_destroy_binding_layout(IaghiDevice *device, IaghiBindingLayout layout);

  /** @param is_frame_bound Has a copy for each frame, which frame-bound buffers need. */
  IAGHI_API IaghiStatus iaghi_device_create_descriptor_table(IaghiDevice *device, IaghiBindingLayout layout,
                                                             bool is_frame_bound, IaghiDescriptorTable *out_table,
                                                             IaghiError **out_error);
  IAGHI_API bool iaghi_device_destroy_descriptor_table(IaghiDevice *device, IaghiDescriptorTable table);
  /** @brief Unless a binding is bindless, call iaghi_device_wait_idle() before changing a table that a frame has used.
   */
  IAGHI_API IaghiStatus iaghi_device_update_descriptor_table(IaghiDevice *device, IaghiDescriptorTable table,
                                                             const IaghiDescriptorUpdate *updates,
                                                             uint32_t update_count, IaghiError **out_error);

  IAGHI_API IaghiStatus iaghi_device_create_graphics_pipeline(IaghiDevice *device,
                                                              const IaghiGraphicsPipelineOptions *options,
                                                              IaghiPipeline *out_pipeline, IaghiError **out_error);
  IAGHI_API IaghiStatus iaghi_device_create_compute_pipeline(IaghiDevice *device,
                                                             const IaghiComputePipelineOptions *options,
                                                             IaghiPipeline *out_pipeline, IaghiError **out_error);
  IAGHI_API bool iaghi_device_destroy_pipeline(IaghiDevice *device, IaghiPipeline pipeline);

  /* ---- Frames ---- */

  /**
   * @brief Starts the next picture. Only one frame can be open.
   *
   * *out_frame is NULL after a success if the window cannot be drawn on just now, for example because its size has
   * changed. Then try again later.
   */
  IAGHI_API IaghiStatus iaghi_device_begin_frame(IaghiDevice *device, IaghiFrame **out_frame, IaghiError **out_error);
  /** @brief Where the frame records. It belongs to the frame. */
  IAGHI_API IaghiCommands *iaghi_frame_get_commands(IaghiFrame *frame);
  /** @brief Which copy of frame-bound things it uses, from 0 to iaghi_device_get_frame_count() - 1. */
  IAGHI_API uint32_t iaghi_frame_get_index(const IaghiFrame *frame);
  /** @brief Gives the commands to the GPU and shows the picture. The frame is gone afterwards, also after an error. */
  IAGHI_API IaghiStatus iaghi_frame_end(IaghiFrame *frame, IaghiError **out_error);

  typedef void (*IaghiRecord)(IaghiCommands *commands, void *user_data);
  /**
   * @brief Runs commands at once, without a frame, and waits for them.
   *
   * record is called once, before this returns, and must not throw. Its commands are gone afterwards.
   */
  IAGHI_API IaghiStatus iaghi_device_execute(IaghiDevice *device, IaghiRecord record, void *user_data,
                                             IaghiError **out_error);

  /* ---- Commands ----
   *
   * They return nothing, so that a frame reads like a list. After a mistake, such as a number that is gone, the rest is
   * ignored, and iaghi_frame_end() or iaghi_device_execute() returns the first error. */

  /** @brief The first mistake so far, or IAGHI_STATUS_OK. */
  IAGHI_API IaghiStatus iaghi_commands_check(const IaghiCommands *commands, IaghiError **out_error);

  /** @brief Drawing needs a render pass, and computing, copying and barriers must be outside of one. The viewport and
   * the scissor start as the whole area. */
  IAGHI_API void iaghi_commands_begin_render_pass(IaghiCommands *commands, const IaghiRenderPassOptions *options);
  IAGHI_API void iaghi_commands_end_render_pass(IaghiCommands *commands);

  /** @brief Holds until the next one, or until the end of the pass. One for drawing must come after the pass began. */
  IAGHI_API void iaghi_commands_bind_pipeline(IaghiCommands *commands, IaghiPipeline pipeline);
  /** @brief offsets has a number for each binding with a dynamic offset, in the order of the bindings. */
  IAGHI_API void iaghi_commands_bind_descriptor_table(IaghiCommands *commands, uint32_t set_index,
                                                      IaghiDescriptorTable table, const uint32_t *offsets,
                                                      uint32_t offset_count);
  IAGHI_API void iaghi_commands_bind_vertex_buffer(IaghiCommands *commands, uint32_t binding, IaghiBuffer buffer,
                                                   uint64_t offset);
  IAGHI_API void iaghi_commands_bind_index_buffer(IaghiCommands *commands, IaghiBuffer buffer, IaghiIndexType type,
                                                  uint64_t offset);
  IAGHI_API void iaghi_commands_push_constants(IaghiCommands *commands, const void *data, uint32_t size,
                                               uint32_t offset);

  IAGHI_API void iaghi_commands_set_viewport(IaghiCommands *commands, float x, float y, float width, float height);
  IAGHI_API void iaghi_commands_set_scissor(IaghiCommands *commands, int32_t x, int32_t y, int32_t width,
                                            int32_t height);

  IAGHI_API void iaghi_commands_draw(IaghiCommands *commands, uint32_t vertex_count, uint32_t instance_count,
                                     uint32_t first_vertex, uint32_t first_instance);
  /** @brief base_vertex is added to each index. */
  IAGHI_API void iaghi_commands_draw_indexed(IaghiCommands *commands, uint32_t index_count, uint32_t instance_count,
                                             uint32_t first_index, int32_t base_vertex, uint32_t first_instance);
  /** @brief The numbers are in a buffer, stride bytes from one draw to the next. */
  IAGHI_API void iaghi_commands_draw_indirect(IaghiCommands *commands, IaghiBuffer buffer, uint64_t offset,
                                              uint32_t draw_count, uint32_t stride);
  IAGHI_API void iaghi_commands_draw_indexed_indirect(IaghiCommands *commands, IaghiBuffer buffer, uint64_t offset,
                                                      uint32_t draw_count, uint32_t stride);
  IAGHI_API void iaghi_commands_dispatch(IaghiCommands *commands, uint32_t group_count_x, uint32_t group_count_y,
                                         uint32_t group_count_z);

  /** @brief Ends the pipeline. */
  IAGHI_API void iaghi_commands_copy_buffer(IaghiCommands *commands, IaghiBuffer source, IaghiBuffer destination,
                                            uint64_t size, uint64_t source_offset, uint64_t destination_offset);
  IAGHI_API void iaghi_commands_barrier(IaghiCommands *commands, const IaghiBufferBarrier *buffers,
                                        uint32_t buffer_count, const IaghiImageBarrier *images, uint32_t image_count);

  /* ---- Utilities: shortcuts that need other libraries ---- */

  /** @brief texels has 4 bytes for each, row by row, and size bytes in all. */
  IAGHI_API IaghiStatus iaghi_utils_create_image_from_rgba(IaghiDevice *device, uint32_t width, uint32_t height,
                                                           const void *texels, uint64_t size,
                                                           const IaghiRgbaImageOptions *options, IaghiImage *out_image,
                                                           IaghiError **out_error);
  /** @brief Reads PNG, JPEG, BMP, TGA and the other formats of stb_image, but not GIF. */
  IAGHI_API IaghiStatus iaghi_utils_load_image(IaghiDevice *device, const char *path,
                                               const IaghiRgbaImageOptions *options, IaghiImage *out_image,
                                               IaghiError **out_error);
  /** @brief 32 x 32, violet and white. For what has no image yet. */
  IAGHI_API IaghiStatus iaghi_utils_create_checkerboard_image(IaghiDevice *device, IaghiImage *out_image,
                                                              IaghiError **out_error);
  /** @brief Compiles GLSL for Vulkan. The errors of the compiler are in the text of the error. */
  IAGHI_API IaghiStatus iaghi_utils_create_shader_from_glsl(IaghiDevice *device, const char *code,
                                                            IaghiShaderStage stage, IaghiShader *out_shader,
                                                            IaghiError **out_error);

#ifdef __cplusplus
}
#endif

#endif
