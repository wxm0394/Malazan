#pragma once

#include "assets/ProceduralTextures.hpp"
#include "core/Types.hpp"
#include "scene/ProceduralMesh.hpp"

#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace malazan3d {

struct GpuBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void* mapped = nullptr;
};

struct GpuImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t mip_levels = 1;
};

class VulkanContext {
public:
    static constexpr uint32_t kMaxFramesInFlight = 2;

    VulkanContext() = default;
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    bool init(SDL_Window* window, const std::filesystem::path& shader_dir, const CourtyardScene& scene,
              const TextureImageData* gltf_albedo = nullptr,
              const TextureImageData* gltf_normal = nullptr,
              const TextureImageData* gltf_mr = nullptr);
    void shutdown();

    void request_resize() { framebuffer_resized_ = true; }
    void mark_shadows_dirty() { shadow_dirty_ = true; }
    bool draw_frame(const SceneUBO& ubo, const ParticleComputePush& particle_pc, const PostProcessPush& post_pc,
                    const SkinningUBO* skin_ubo = nullptr, bool skin_animated = false);

    [[nodiscard]] VkExtent2D swapchain_extent() const { return swapchain_extent_; }
    [[nodiscard]] const std::string& gpu_name() const { return gpu_name_; }

private:
    bool create_instance(SDL_Window* window);
    bool create_surface(SDL_Window* window);
    bool pick_physical_device();
    bool create_logical_device();
    bool create_command_pool();
    bool create_swapchain();
    bool create_shadow_resources();
    bool create_material_textures(const TextureImageData* gltf_albedo, const TextureImageData* gltf_normal, const TextureImageData* gltf_mr);
    bool create_offscreen_targets();
    bool create_render_passes();
    bool create_framebuffers();
    bool create_descriptor_layouts_and_pool();
    bool create_pipelines(const std::filesystem::path& shader_dir);
    bool create_scene_buffers(const CourtyardScene& scene);
    bool create_particle_buffer();
    bool create_uniform_and_descriptors();
    bool create_sync_objects();

    void cleanup_swapchain_dependent();
    bool recreate_swapchain();
    void update_post_descriptors();

    uint32_t find_memory_type(uint32_t type_filter, VkMemoryPropertyFlags properties) const;
    bool create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, GpuBuffer& out, bool map_memory = false);
    void destroy_buffer(GpuBuffer& buf);
    bool create_image(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect, GpuImage& out, uint32_t mip_levels = 1);
    void destroy_image(GpuImage& img);
    bool upload_texture_with_mipmaps(const TextureImageData& tex, GpuImage& out);
    VkShaderModule load_shader_module(const std::filesystem::path& path);
    bool upload_buffer_via_staging(const void* data, VkDeviceSize size, VkBuffer dst_buffer);

    SDL_Window* window_ = nullptr;
    std::filesystem::path shader_dir_;
    std::string gpu_name_;

    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    uint32_t graphics_queue_family_ = UINT32_MAX;
    uint32_t present_queue_family_ = UINT32_MAX;
    VkQueue graphics_queue_ = VK_NULL_HANDLE;
    VkQueue present_queue_ = VK_NULL_HANDLE;
    bool anisotropy_enabled_ = false;
    float max_anisotropy_ = 1.0f;

    VkCommandPool command_pool_ = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> command_buffers_;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swapchain_format_ = VK_FORMAT_B8G8R8A8_SRGB;
    VkExtent2D swapchain_extent_{1280, 720};
    std::vector<VkImage> swapchain_images_;
    std::vector<VkImageView> swapchain_views_;

    // 2048x2048 Real-Time Shadow Map (lazy-rendered for static scenes, live when skinned animation is active)
    GpuImage shadow_depth_;
    VkSampler shadow_sampler_ = VK_NULL_HANDLE;
    VkRenderPass shadow_render_pass_ = VK_NULL_HANDLE;
    VkFramebuffer shadow_framebuffer_ = VK_NULL_HANDLE;
    bool shadow_dirty_ = true;
    glm::mat4 last_light_vp_{0.0f};

    // Pre-baked Mipmapped PBR & Volumetric Noise Textures + Optional glTF BaseColor Texture
    GpuImage noise_atlas_tex_;
    GpuImage cobble_albedo_tex_;
    GpuImage cobble_normal_tex_;
    GpuImage stone_albedo_tex_;
    GpuImage stone_normal_tex_;
    GpuImage gltf_albedo_tex_;
    GpuImage gltf_normal_tex_;
    GpuImage gltf_mr_tex_;
    VkSampler repeat_sampler_ = VK_NULL_HANDLE;

    // Offscreen HDR + Depth + Half-Res Bloom Ping-Pong
    GpuImage hdr_color_;
    GpuImage depth_image_;
    GpuImage bloom_a_;
    GpuImage bloom_b_;
    VkSampler linear_sampler_ = VK_NULL_HANDLE;

    VkRenderPass hdr_render_pass_ = VK_NULL_HANDLE;
    VkRenderPass bloom_render_pass_ = VK_NULL_HANDLE;
    VkRenderPass tonemap_render_pass_ = VK_NULL_HANDLE;

    VkFramebuffer hdr_framebuffer_ = VK_NULL_HANDLE;
    VkFramebuffer bloom_fb_a_ = VK_NULL_HANDLE;
    VkFramebuffer bloom_fb_b_ = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> swapchain_framebuffers_;

    // Descriptors
    VkDescriptorPool descriptor_pool_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout scene_set_layout_ = VK_NULL_HANDLE;      // 0:UBO, 1:SSBO, 2:Shadow, 3..7:PBR, 8:SkinUBO, 9:glTF Albedo, 10:glTF Normal, 11:glTF MetalRough
    VkDescriptorSetLayout compute_set_layout_ = VK_NULL_HANDLE;    // 0: ParticleSSBO
    VkDescriptorSetLayout single_tex_set_layout_ = VK_NULL_HANDLE; // 0: sampler2D
    VkDescriptorSetLayout tonemap_set_layout_ = VK_NULL_HANDLE;    // 0: HDR, 1: Bloom

    std::vector<VkDescriptorSet> scene_sets_;
    VkDescriptorSet compute_set_ = VK_NULL_HANDLE;
    VkDescriptorSet bright_pass_set_ = VK_NULL_HANDLE;
    VkDescriptorSet blur_from_a_set_ = VK_NULL_HANDLE;
    VkDescriptorSet blur_from_b_set_ = VK_NULL_HANDLE;
    VkDescriptorSet tonemap_set_ = VK_NULL_HANDLE;

    // Pipelines
    VkPipelineLayout shadow_pipeline_layout_ = VK_NULL_HANDLE;
    VkPipeline shadow_pipeline_ = VK_NULL_HANDLE;

    VkPipelineLayout sky_pipeline_layout_ = VK_NULL_HANDLE;
    VkPipeline sky_pipeline_ = VK_NULL_HANDLE;

    VkPipelineLayout pbr_pipeline_layout_ = VK_NULL_HANDLE;
    VkPipeline pbr_pipeline_ = VK_NULL_HANDLE;

    VkPipelineLayout particle_comp_layout_ = VK_NULL_HANDLE;
    VkPipeline particle_comp_pipeline_ = VK_NULL_HANDLE;

    VkPipelineLayout particle_gfx_layout_ = VK_NULL_HANDLE;
    VkPipeline particle_gfx_pipeline_ = VK_NULL_HANDLE;

    VkPipelineLayout bloom_pipeline_layout_ = VK_NULL_HANDLE;
    VkPipeline bloom_bright_pipeline_ = VK_NULL_HANDLE;
    VkPipeline bloom_blur_pipeline_ = VK_NULL_HANDLE;

    VkPipelineLayout tonemap_pipeline_layout_ = VK_NULL_HANDLE;
    VkPipeline tonemap_pipeline_ = VK_NULL_HANDLE;

    // Geometry & GPU Buffers
    GpuBuffer vertex_buffer_;
    GpuBuffer index_buffer_;
    uint32_t index_count_ = 0;

    GpuBuffer particle_buffer_;
    uint32_t particle_count_ = kDefaultParticleCount;
    std::vector<GpuBuffer> uniform_buffers_;
    std::vector<GpuBuffer> skinning_buffers_;

    // Sync
    std::vector<VkSemaphore> image_available_sems_;
    std::vector<VkSemaphore> render_finished_sems_;
    std::vector<VkFence> in_flight_fences_;
    uint32_t current_frame_ = 0;
    bool framebuffer_resized_ = false;
    bool initialized_ = false;
};

} // namespace malazan3d
