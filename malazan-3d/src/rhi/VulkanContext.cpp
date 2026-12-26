#include "rhi/VulkanContext.hpp"

#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cmath>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <set>

namespace malazan3d {
namespace {

bool check_vk(VkResult res, const char* label) {
    if (res != VK_SUCCESS) {
        std::cerr << "[Malazan3D][Vulkan] " << label << " failed with VkResult=" << static_cast<int>(res) << "\n";
        return false;
    }
    return true;
}

bool has_extension(const std::vector<VkExtensionProperties>& exts, const char* name) {
    for (const auto& e : exts) {
        if (std::strcmp(e.extensionName, name) == 0) return true;
    }
    return false;
}

} // namespace

VulkanContext::~VulkanContext() {
    shutdown();
}

bool VulkanContext::init(SDL_Window* window, const std::filesystem::path& shader_dir, const CourtyardScene& scene, const std::array<GltfPbrTextureSlot, kMaxGltfTexSlots>* gltf_slots) {
    window_ = window;
    shader_dir_ = shader_dir;

    if (!create_instance(window)) return false;
    if (!create_surface(window)) return false;
    if (!pick_physical_device()) return false;
    if (!create_logical_device()) return false;
    if (!create_command_pool()) return false;
    if (!create_swapchain()) return false;
    if (!create_shadow_resources()) return false;
    if (!create_material_textures(gltf_slots)) return false;
    if (!create_offscreen_targets()) return false;
    if (!create_render_passes()) return false;
    if (!create_framebuffers()) return false;
    if (!create_descriptor_layouts_and_pool()) return false;
    if (!create_pipelines(shader_dir)) return false;
    if (!create_scene_buffers(scene)) return false;
    if (!create_particle_buffer()) return false;
    if (!create_uniform_and_descriptors()) return false;
    if (!create_sync_objects()) return false;

    initialized_ = true;
    return true;
}

void VulkanContext::shutdown() {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }

    cleanup_swapchain_dependent();

    for (size_t i = 0; i < image_available_sems_.size(); ++i) {
        if (image_available_sems_[i]) vkDestroySemaphore(device_, image_available_sems_[i], nullptr);
        if (render_finished_sems_[i]) vkDestroySemaphore(device_, render_finished_sems_[i], nullptr);
        if (in_flight_fences_[i]) vkDestroyFence(device_, in_flight_fences_[i], nullptr);
    }
    image_available_sems_.clear();
    render_finished_sems_.clear();
    in_flight_fences_.clear();

    for (auto& ub : uniform_buffers_) destroy_buffer(ub);
    uniform_buffers_.clear();
    for (auto& sb : skinning_buffers_) destroy_buffer(sb);
    skinning_buffers_.clear();
    destroy_buffer(particle_buffer_);
    destroy_buffer(index_buffer_);
    destroy_buffer(vertex_buffer_);

    auto destroy_pipe = [this](VkPipeline& p, VkPipelineLayout& l) {
        if (p) { vkDestroyPipeline(device_, p, nullptr); p = VK_NULL_HANDLE; }
        if (l) { vkDestroyPipelineLayout(device_, l, nullptr); l = VK_NULL_HANDLE; }
    };
    destroy_pipe(shadow_pipeline_, shadow_pipeline_layout_);
    destroy_pipe(sky_pipeline_, sky_pipeline_layout_);
    destroy_pipe(pbr_pipeline_, pbr_pipeline_layout_);
    destroy_pipe(particle_comp_pipeline_, particle_comp_layout_);
    destroy_pipe(particle_gfx_pipeline_, particle_gfx_layout_);
    if (bloom_bright_pipeline_) { vkDestroyPipeline(device_, bloom_bright_pipeline_, nullptr); bloom_bright_pipeline_ = VK_NULL_HANDLE; }
    if (bloom_blur_pipeline_) { vkDestroyPipeline(device_, bloom_blur_pipeline_, nullptr); bloom_blur_pipeline_ = VK_NULL_HANDLE; }
    if (bloom_pipeline_layout_) { vkDestroyPipelineLayout(device_, bloom_pipeline_layout_, nullptr); bloom_pipeline_layout_ = VK_NULL_HANDLE; }
    destroy_pipe(tonemap_pipeline_, tonemap_pipeline_layout_);

    if (descriptor_pool_) { vkDestroyDescriptorPool(device_, descriptor_pool_, nullptr); descriptor_pool_ = VK_NULL_HANDLE; }
    if (scene_set_layout_) { vkDestroyDescriptorSetLayout(device_, scene_set_layout_, nullptr); scene_set_layout_ = VK_NULL_HANDLE; }
    if (compute_set_layout_) { vkDestroyDescriptorSetLayout(device_, compute_set_layout_, nullptr); compute_set_layout_ = VK_NULL_HANDLE; }
    if (single_tex_set_layout_) { vkDestroyDescriptorSetLayout(device_, single_tex_set_layout_, nullptr); single_tex_set_layout_ = VK_NULL_HANDLE; }
    if (tonemap_set_layout_) { vkDestroyDescriptorSetLayout(device_, tonemap_set_layout_, nullptr); tonemap_set_layout_ = VK_NULL_HANDLE; }

    if (shadow_framebuffer_) { vkDestroyFramebuffer(device_, shadow_framebuffer_, nullptr); shadow_framebuffer_ = VK_NULL_HANDLE; }
    if (shadow_render_pass_) { vkDestroyRenderPass(device_, shadow_render_pass_, nullptr); shadow_render_pass_ = VK_NULL_HANDLE; }
    if (shadow_sampler_) { vkDestroySampler(device_, shadow_sampler_, nullptr); shadow_sampler_ = VK_NULL_HANDLE; }
    destroy_image(shadow_depth_);

    if (repeat_sampler_) { vkDestroySampler(device_, repeat_sampler_, nullptr); repeat_sampler_ = VK_NULL_HANDLE; }
    destroy_image(noise_atlas_tex_);
    destroy_image(cobble_albedo_tex_);
    destroy_image(cobble_normal_tex_);
    destroy_image(stone_albedo_tex_);
    destroy_image(stone_normal_tex_);
    for (uint32_t s = 0; s < kMaxGltfTexSlots; ++s) {
        destroy_image(gltf_albedo_tex_[s]);
        destroy_image(gltf_normal_tex_[s]);
        destroy_image(gltf_mr_tex_[s]);
    }

    if (hdr_render_pass_) { vkDestroyRenderPass(device_, hdr_render_pass_, nullptr); hdr_render_pass_ = VK_NULL_HANDLE; }
    if (bloom_render_pass_) { vkDestroyRenderPass(device_, bloom_render_pass_, nullptr); bloom_render_pass_ = VK_NULL_HANDLE; }
    if (tonemap_render_pass_) { vkDestroyRenderPass(device_, tonemap_render_pass_, nullptr); tonemap_render_pass_ = VK_NULL_HANDLE; }

    if (linear_sampler_) { vkDestroySampler(device_, linear_sampler_, nullptr); linear_sampler_ = VK_NULL_HANDLE; }
    if (command_pool_) { vkDestroyCommandPool(device_, command_pool_, nullptr); command_pool_ = VK_NULL_HANDLE; }
    if (device_) { vkDestroyDevice(device_, nullptr); device_ = VK_NULL_HANDLE; }
    if (surface_) { vkDestroySurfaceKHR(instance_, surface_, nullptr); surface_ = VK_NULL_HANDLE; }
    if (instance_) { vkDestroyInstance(instance_, nullptr); instance_ = VK_NULL_HANDLE; }

    initialized_ = false;
}

bool VulkanContext::create_instance(SDL_Window* /*window*/) {
    Uint32 sdl_ext_count = 0;
    const char* const* sdl_exts = SDL_Vulkan_GetInstanceExtensions(&sdl_ext_count);
    if (!sdl_exts) {
        std::cerr << "[Malazan3D] SDL_Vulkan_GetInstanceExtensions failed: " << SDL_GetError() << "\n";
        return false;
    }

    uint32_t avail_count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &avail_count, nullptr);
    std::vector<VkExtensionProperties> avail_exts(avail_count);
    vkEnumerateInstanceExtensionProperties(nullptr, &avail_count, avail_exts.data());

    std::vector<const char*> extensions(sdl_exts, sdl_exts + sdl_ext_count);
    VkInstanceCreateFlags flags = 0;
#ifdef VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME
    if (has_extension(avail_exts, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
        extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
#endif

    std::vector<const char*> layers;
#ifndef NDEBUG
    uint32_t layer_count = 0;
    vkEnumerateInstanceLayerProperties(&layer_count, nullptr);
    std::vector<VkLayerProperties> avail_layers(layer_count);
    vkEnumerateInstanceLayerProperties(&layer_count, avail_layers.data());
    for (const auto& lp : avail_layers) {
        if (std::strcmp(lp.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
            layers.push_back("VK_LAYER_KHRONOS_validation");
            std::cout << "[Malazan3D] Vulkan validation layer enabled.\n";
            break;
        }
    }
#endif

    VkApplicationInfo app_info{};
    app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app_info.pApplicationName = "Malazan 3D Engine (Darujhistan)";
    app_info.applicationVersion = VK_MAKE_API_VERSION(0, 0, 2, 0);
    app_info.pEngineName = "Malazan3D-Vulkan";
    app_info.engineVersion = VK_MAKE_API_VERSION(0, 0, 2, 0);
    app_info.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.flags = flags;
    ci.pApplicationInfo = &app_info;
    ci.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    ci.ppEnabledExtensionNames = extensions.data();
    ci.enabledLayerCount = static_cast<uint32_t>(layers.size());
    ci.ppEnabledLayerNames = layers.data();

    return check_vk(vkCreateInstance(&ci, nullptr, &instance_), "vkCreateInstance");
}

bool VulkanContext::create_surface(SDL_Window* window) {
    if (!SDL_Vulkan_CreateSurface(window, instance_, nullptr, &surface_)) {
        std::cerr << "[Malazan3D] SDL_Vulkan_CreateSurface failed: " << SDL_GetError() << "\n";
        return false;
    }
    return true;
}

bool VulkanContext::pick_physical_device() {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance_, &count, nullptr);
    if (count == 0) {
        std::cerr << "[Malazan3D] No Vulkan physical devices found.\n";
        return false;
    }
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(instance_, &count, devices.data());

    int best_score = -1;
    for (VkPhysicalDevice dev : devices) {
        uint32_t qcount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(dev, &qcount, nullptr);
        std::vector<VkQueueFamilyProperties> qprops(qcount);
        vkGetPhysicalDeviceQueueFamilyProperties(dev, &qcount, qprops.data());

        uint32_t gfx_idx = UINT32_MAX;
        uint32_t pres_idx = UINT32_MAX;
        for (uint32_t i = 0; i < qcount; ++i) {
            const bool has_gfx_comp = (qprops[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
                                      (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT);
            if (has_gfx_comp && gfx_idx == UINT32_MAX) gfx_idx = i;

            VkBool32 present_ok = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, surface_, &present_ok);
            if (present_ok && pres_idx == UINT32_MAX) pres_idx = i;
            if (has_gfx_comp && present_ok) {
                gfx_idx = i;
                pres_idx = i;
                break;
            }
        }
        if (gfx_idx == UINT32_MAX || pres_idx == UINT32_MAX) continue;

        uint32_t ext_count = 0;
        vkEnumerateDeviceExtensionProperties(dev, nullptr, &ext_count, nullptr);
        std::vector<VkExtensionProperties> exts(ext_count);
        vkEnumerateDeviceExtensionProperties(dev, nullptr, &ext_count, exts.data());
        if (!has_extension(exts, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) continue;

        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(dev, &props);

        int score = 0;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score += 10000;
        else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score += 2000;
        else score += 100;

        if (score > best_score) {
            best_score = score;
            physical_device_ = dev;
            graphics_queue_family_ = gfx_idx;
            present_queue_family_ = pres_idx;
            gpu_name_ = props.deviceName;
        }
    }

    if (physical_device_ == VK_NULL_HANDLE) {
        std::cerr << "[Malazan3D] No suitable Vulkan GPU with Graphics+Compute+Present found.\n";
        return false;
    }

    std::cout << "[Malazan3D] Selected GPU: " << gpu_name_ << "\n";
    return true;
}

bool VulkanContext::create_logical_device() {
    std::set<uint32_t> unique_families = {graphics_queue_family_, present_queue_family_};
    std::vector<VkDeviceQueueCreateInfo> queue_cis;
    const float priority = 1.0f;
    for (uint32_t fam : unique_families) {
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = fam;
        qci.queueCount = 1;
        qci.pQueuePriorities = &priority;
        queue_cis.push_back(qci);
    }

    uint32_t ext_count = 0;
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &ext_count, nullptr);
    std::vector<VkExtensionProperties> avail_exts(ext_count);
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &ext_count, avail_exts.data());

    std::vector<const char*> dev_exts = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    if (has_extension(avail_exts, "VK_KHR_portability_subset")) {
        dev_exts.push_back("VK_KHR_portability_subset");
    }

    VkPhysicalDeviceFeatures supported_features{};
    vkGetPhysicalDeviceFeatures(physical_device_, &supported_features);
    VkPhysicalDeviceProperties dev_props{};
    vkGetPhysicalDeviceProperties(physical_device_, &dev_props);
    VkPhysicalDeviceFeatures features{};
    if (supported_features.samplerAnisotropy) {
        features.samplerAnisotropy = VK_TRUE;
        anisotropy_enabled_ = true;
        max_anisotropy_ = std::min(dev_props.limits.maxSamplerAnisotropy, 8.0f);
    }
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = static_cast<uint32_t>(queue_cis.size());
    dci.pQueueCreateInfos = queue_cis.data();
    dci.enabledExtensionCount = static_cast<uint32_t>(dev_exts.size());
    dci.ppEnabledExtensionNames = dev_exts.data();
    dci.pEnabledFeatures = &features;

    if (!check_vk(vkCreateDevice(physical_device_, &dci, nullptr, &device_), "vkCreateDevice")) return false;
    vkGetDeviceQueue(device_, graphics_queue_family_, 0, &graphics_queue_);
    vkGetDeviceQueue(device_, present_queue_family_, 0, &present_queue_);
    return true;
}

bool VulkanContext::create_command_pool() {
    VkCommandPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = graphics_queue_family_;
    if (!check_vk(vkCreateCommandPool(device_, &pci, nullptr, &command_pool_), "vkCreateCommandPool")) return false;

    command_buffers_.resize(kMaxFramesInFlight);
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = command_pool_;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = kMaxFramesInFlight;
    return check_vk(vkAllocateCommandBuffers(device_, &ai, command_buffers_.data()), "vkAllocateCommandBuffers");
}

bool VulkanContext::create_swapchain() {
    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device_, surface_, &caps);

    uint32_t fmt_count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_, &fmt_count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(fmt_count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_, &fmt_count, formats.data());

    VkSurfaceFormatKHR chosen_fmt = formats[0];
    for (const auto& f : formats) {
        if ((f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            chosen_fmt = f;
            break;
        }
    }

    uint32_t pm_count = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physical_device_, surface_, &pm_count, nullptr);
    std::vector<VkPresentModeKHR> pmodes(pm_count);
    vkGetPhysicalDeviceSurfacePresentModesKHR(physical_device_, surface_, &pm_count, pmodes.data());

    VkPresentModeKHR chosen_pm = VK_PRESENT_MODE_FIFO_KHR;
    for (auto pm : pmodes) {
        if (pm == VK_PRESENT_MODE_MAILBOX_KHR) {
            chosen_pm = pm;
            break;
        }
    }

    if (caps.currentExtent.width != UINT32_MAX) {
        swapchain_extent_ = caps.currentExtent;
    } else {
        int w = 1280, h = 720;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        swapchain_extent_.width = std::clamp(static_cast<uint32_t>(w), caps.minImageExtent.width, caps.maxImageExtent.width);
        swapchain_extent_.height = std::clamp(static_cast<uint32_t>(h), caps.minImageExtent.height, caps.maxImageExtent.height);
    }

    uint32_t img_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && img_count > caps.maxImageCount) img_count = caps.maxImageCount;

    VkSwapchainCreateInfoKHR sci{};
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = surface_;
    sci.minImageCount = img_count;
    sci.imageFormat = chosen_fmt.format;
    sci.imageColorSpace = chosen_fmt.colorSpace;
    sci.imageExtent = swapchain_extent_;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    uint32_t qindices[2] = {graphics_queue_family_, present_queue_family_};
    if (graphics_queue_family_ != present_queue_family_) {
        sci.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        sci.queueFamilyIndexCount = 2;
        sci.pQueueFamilyIndices = qindices;
    } else {
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }

    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = chosen_pm;
    sci.clipped = VK_TRUE;

    if (!check_vk(vkCreateSwapchainKHR(device_, &sci, nullptr, &swapchain_), "vkCreateSwapchainKHR")) return false;
    swapchain_format_ = chosen_fmt.format;

    uint32_t actual_count = 0;
    vkGetSwapchainImagesKHR(device_, swapchain_, &actual_count, nullptr);
    swapchain_images_.resize(actual_count);
    vkGetSwapchainImagesKHR(device_, swapchain_, &actual_count, swapchain_images_.data());

    swapchain_views_.resize(actual_count);
    for (size_t i = 0; i < actual_count; ++i) {
        VkImageViewCreateInfo iv{};
        iv.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        iv.image = swapchain_images_[i];
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = swapchain_format_;
        iv.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        iv.subresourceRange.levelCount = 1;
        iv.subresourceRange.layerCount = 1;
        if (!check_vk(vkCreateImageView(device_, &iv, nullptr, &swapchain_views_[i]), "vkCreateImageView(swapchain)")) return false;
    }
    return true;
}

bool VulkanContext::create_shadow_resources() {
    if (!create_image(kShadowMapSize, kShadowMapSize, VK_FORMAT_D32_SFLOAT,
                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_DEPTH_BIT, shadow_depth_)) return false;

    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_NEAREST;
    sci.minFilter = VK_FILTER_NEAREST;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    return check_vk(vkCreateSampler(device_, &sci, nullptr, &shadow_sampler_), "vkCreateSampler(shadow)");
}

bool VulkanContext::create_offscreen_targets() {
    const uint32_t w = swapchain_extent_.width;
    const uint32_t h = swapchain_extent_.height;
    const uint32_t bw = std::max(1u, w / 2);
    const uint32_t bh = std::max(1u, h / 2);

    if (!create_image(w, h, VK_FORMAT_R16G16B16A16_SFLOAT,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT, hdr_color_)) return false;
    if (!create_image(w, h, VK_FORMAT_D32_SFLOAT,
                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                      VK_IMAGE_ASPECT_DEPTH_BIT, depth_image_)) return false;
    if (!create_image(bw, bh, VK_FORMAT_R16G16B16A16_SFLOAT,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT, bloom_a_)) return false;
    if (!create_image(bw, bh, VK_FORMAT_R16G16B16A16_SFLOAT,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT, bloom_b_)) return false;

    if (linear_sampler_ == VK_NULL_HANDLE) {
        VkSamplerCreateInfo sci{};
        sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sci.magFilter = VK_FILTER_LINEAR;
        sci.minFilter = VK_FILTER_LINEAR;
        sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (!check_vk(vkCreateSampler(device_, &sci, nullptr, &linear_sampler_), "vkCreateSampler")) return false;
    }
    return true;
}

bool VulkanContext::create_render_passes() {
    // 0. Shadow Map Depth-Only RenderPass (-> DEPTH_STENCIL_READ_ONLY_OPTIMAL)
    {
        VkAttachmentDescription depth_att{};
        depth_att.format = VK_FORMAT_D32_SFLOAT;
        depth_att.samples = VK_SAMPLE_COUNT_1_BIT;
        depth_att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth_att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depth_att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth_att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depth_att.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        VkAttachmentReference depth_ref{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.pDepthStencilAttachment = &depth_ref;

        VkSubpassDependency dep{};
        dep.srcSubpass = 0;
        dep.dstSubpass = VK_SUBPASS_EXTERNAL;
        dep.srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dep.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dep.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &depth_att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (!check_vk(vkCreateRenderPass(device_, &rpci, nullptr, &shadow_render_pass_), "vkCreateRenderPass(Shadow)")) return false;
    }

    // 1. HDR Sky + Scene + Particle RenderPass
    {
        std::array<VkAttachmentDescription, 2> atts{};
        atts[0].format = VK_FORMAT_R16G16B16A16_SFLOAT;
        atts[0].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        atts[1].format = VK_FORMAT_D32_SFLOAT;
        atts[1].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depth_ref{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &color_ref;
        sub.pDepthStencilAttachment = &depth_ref;

        VkSubpassDependency dep{};
        dep.srcSubpass = 0;
        dep.dstSubpass = VK_SUBPASS_EXTERNAL;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = static_cast<uint32_t>(atts.size());
        rpci.pAttachments = atts.data();
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (!check_vk(vkCreateRenderPass(device_, &rpci, nullptr, &hdr_render_pass_), "vkCreateRenderPass(HDR)")) return false;
    }

    // 2. Bloom RenderPass
    {
        VkAttachmentDescription att{};
        att.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &color_ref;

        VkSubpassDependency dep{};
        dep.srcSubpass = 0;
        dep.dstSubpass = VK_SUBPASS_EXTERNAL;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (!check_vk(vkCreateRenderPass(device_, &rpci, nullptr, &bloom_render_pass_), "vkCreateRenderPass(Bloom)")) return false;
    }

    // 3. Final AgX Tonemap RenderPass
    {
        VkAttachmentDescription att{};
        att.format = swapchain_format_;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &color_ref;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (!check_vk(vkCreateRenderPass(device_, &rpci, nullptr, &tonemap_render_pass_), "vkCreateRenderPass(Tonemap)")) return false;
    }
    return true;
}

bool VulkanContext::create_framebuffers() {
    if (shadow_framebuffer_ == VK_NULL_HANDLE) {
        VkFramebufferCreateInfo sfb{};
        sfb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        sfb.renderPass = shadow_render_pass_;
        sfb.attachmentCount = 1;
        sfb.pAttachments = &shadow_depth_.view;
        sfb.width = kShadowMapSize;
        sfb.height = kShadowMapSize;
        sfb.layers = 1;
        if (!check_vk(vkCreateFramebuffer(device_, &sfb, nullptr, &shadow_framebuffer_), "vkCreateFramebuffer(Shadow)")) return false;
    }

    {
        std::array<VkImageView, 2> views = {hdr_color_.view, depth_image_.view};
        VkFramebufferCreateInfo fb{};
        fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb.renderPass = hdr_render_pass_;
        fb.attachmentCount = static_cast<uint32_t>(views.size());
        fb.pAttachments = views.data();
        fb.width = hdr_color_.width;
        fb.height = hdr_color_.height;
        fb.layers = 1;
        if (!check_vk(vkCreateFramebuffer(device_, &fb, nullptr, &hdr_framebuffer_), "vkCreateFramebuffer(HDR)")) return false;
    }
    {
        VkFramebufferCreateInfo fb{};
        fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb.renderPass = bloom_render_pass_;
        fb.attachmentCount = 1;
        fb.pAttachments = &bloom_a_.view;
        fb.width = bloom_a_.width;
        fb.height = bloom_a_.height;
        fb.layers = 1;
        if (!check_vk(vkCreateFramebuffer(device_, &fb, nullptr, &bloom_fb_a_), "vkCreateFramebuffer(BloomA)")) return false;

        fb.pAttachments = &bloom_b_.view;
        if (!check_vk(vkCreateFramebuffer(device_, &fb, nullptr, &bloom_fb_b_), "vkCreateFramebuffer(BloomB)")) return false;
    }

    swapchain_framebuffers_.resize(swapchain_views_.size());
    for (size_t i = 0; i < swapchain_views_.size(); ++i) {
        VkFramebufferCreateInfo fb{};
        fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb.renderPass = tonemap_render_pass_;
        fb.attachmentCount = 1;
        fb.pAttachments = &swapchain_views_[i];
        fb.width = swapchain_extent_.width;
        fb.height = swapchain_extent_.height;
        fb.layers = 1;
        if (!check_vk(vkCreateFramebuffer(device_, &fb, nullptr, &swapchain_framebuffers_[i]), "vkCreateFramebuffer(Swapchain)")) return false;
    }
    return true;
}

bool VulkanContext::create_descriptor_layouts_and_pool() {
    // Scene set: 0=SceneUBO, 1=ParticleSSBO, 2=ShadowMap, 3..7=PBR/Noise, 8=SkinningUBO, 9=glTF BaseColor, 10=glTF Normal, 11=glTF MetalRough
    {
        std::array<VkDescriptorSetLayoutBinding, 12> b{};
        b[0].binding = 0;
        b[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        b[0].descriptorCount = 1;
        b[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

        b[1].binding = 1;
        b[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b[1].descriptorCount = 1;
        b[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

        for (uint32_t k = 2; k <= 7; ++k) {
            b[k].binding = k;
            b[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b[k].descriptorCount = 1;
            b[k].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }

        b[8].binding = 8;
        b[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        b[8].descriptorCount = 1;
        b[8].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

        for (uint32_t k = 9; k <= 11; ++k) {
            b[k].binding = k;
            b[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b[k].descriptorCount = kMaxGltfTexSlots;
            b[k].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }

        VkDescriptorSetLayoutCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        ci.bindingCount = static_cast<uint32_t>(b.size());
        ci.pBindings = b.data();
        if (!check_vk(vkCreateDescriptorSetLayout(device_, &ci, nullptr, &scene_set_layout_), "scene_set_layout")) return false;
    }

    {
        VkDescriptorSetLayoutBinding b{};
        b.binding = 0;
        b.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b.descriptorCount = 1;
        b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

        VkDescriptorSetLayoutCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        ci.bindingCount = 1;
        ci.pBindings = &b;
        if (!check_vk(vkCreateDescriptorSetLayout(device_, &ci, nullptr, &compute_set_layout_), "compute_set_layout")) return false;
    }

    {
        VkDescriptorSetLayoutBinding b{};
        b.binding = 0;
        b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b.descriptorCount = 1;
        b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        VkDescriptorSetLayoutCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        ci.bindingCount = 1;
        ci.pBindings = &b;
        if (!check_vk(vkCreateDescriptorSetLayout(device_, &ci, nullptr, &single_tex_set_layout_), "single_tex_set_layout")) return false;
    }

    {
        std::array<VkDescriptorSetLayoutBinding, 2> b{};
        b[0].binding = 0;
        b[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b[0].descriptorCount = 1;
        b[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        b[1].binding = 1;
        b[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b[1].descriptorCount = 1;
        b[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        VkDescriptorSetLayoutCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        ci.bindingCount = static_cast<uint32_t>(b.size());
        ci.pBindings = b.data();
        if (!check_vk(vkCreateDescriptorSetLayout(device_, &ci, nullptr, &tonemap_set_layout_), "tonemap_set_layout")) return false;
    }

    std::array<VkDescriptorPoolSize, 3> pool_sizes{};
    pool_sizes[0] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16};
    pool_sizes[1] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8};
    pool_sizes[2] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 128};

    VkDescriptorPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pci.maxSets = 16;
    pci.poolSizeCount = static_cast<uint32_t>(pool_sizes.size());
    pci.pPoolSizes = pool_sizes.data();
    return check_vk(vkCreateDescriptorPool(device_, &pci, nullptr, &descriptor_pool_), "vkCreateDescriptorPool");
}

bool VulkanContext::create_pipelines(const std::filesystem::path& shader_dir) {
    VkShaderModule shadow_vs = load_shader_module(shader_dir / "shadow.vert.spv");
    VkShaderModule sky_fs    = load_shader_module(shader_dir / "sky.frag.spv");
    VkShaderModule pbr_vs    = load_shader_module(shader_dir / "pbr_scene.vert.spv");
    VkShaderModule pbr_fs    = load_shader_module(shader_dir / "pbr_scene.frag.spv");
    VkShaderModule part_cs   = load_shader_module(shader_dir / "magic_particles.comp.spv");
    VkShaderModule part_vs   = load_shader_module(shader_dir / "magic_particles.vert.spv");
    VkShaderModule part_fs   = load_shader_module(shader_dir / "magic_particles.frag.spv");
    VkShaderModule full_vs   = load_shader_module(shader_dir / "fullscreen.vert.spv");
    VkShaderModule bright_fs = load_shader_module(shader_dir / "bloom_bright.frag.spv");
    VkShaderModule blur_fs   = load_shader_module(shader_dir / "bloom_blur.frag.spv");
    VkShaderModule tone_fs   = load_shader_module(shader_dir / "tonemap.frag.spv");

    auto cleanup_modules = [&]() {
        for (VkShaderModule m : {shadow_vs, sky_fs, pbr_vs, pbr_fs, part_cs, part_vs, part_fs, full_vs, bright_fs, blur_fs, tone_fs}) {
            if (m) vkDestroyShaderModule(device_, m, nullptr);
        }
    };

    if (!shadow_vs || !sky_fs || !pbr_vs || !pbr_fs || !part_cs || !part_vs || !part_fs || !full_vs || !bright_fs || !blur_fs || !tone_fs) {
        cleanup_modules();
        return false;
    }

    const std::array<VkDynamicState, 2> dyn_states = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn_ci{};
    dyn_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn_ci.dynamicStateCount = static_cast<uint32_t>(dyn_states.size());
    dyn_ci.pDynamicStates = dyn_states.data();

    VkPipelineViewportStateCreateInfo vp_ci{};
    vp_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp_ci.viewportCount = 1;
    vp_ci.scissorCount = 1;

    VkPipelineMultisampleStateCreateInfo ms_ci{};
    ms_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms_ci.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineInputAssemblyStateCreateInfo ia_ci{};
    ia_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia_ci.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    // 0. Shadow Map Depth-Only Pipeline
    {
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &scene_set_layout_;
        if (!check_vk(vkCreatePipelineLayout(device_, &plci, nullptr, &shadow_pipeline_layout_), "shadow_pipeline_layout")) {
            cleanup_modules();
            return false;
        }

        VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        std::array<VkVertexInputAttributeDescription, 3> shadow_attrs{{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    static_cast<uint32_t>(offsetof(Vertex, position))},
            {5, 0, VK_FORMAT_R32G32B32A32_UINT,   static_cast<uint32_t>(offsetof(Vertex, joints))},
            {6, 0, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, weights))}
        }};
        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(shadow_attrs.size());
        vi.pVertexAttributeDescriptions = shadow_attrs.data();

        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_FRONT_BIT; // Peter-panning / shadow acne reduction
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.depthBiasEnable = VK_TRUE;
        rs.depthBiasConstantFactor = 1.25f;
        rs.depthBiasSlopeFactor = 1.75f;
        rs.lineWidth = 1.0f;

        VkPipelineDepthStencilStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = VK_TRUE;
        ds.depthWriteEnable = VK_TRUE;
        ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 0;

        VkPipelineShaderStageCreateInfo stage{};
        stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
        stage.module = shadow_vs;
        stage.pName = "main";

        VkGraphicsPipelineCreateInfo gpci{};
        gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 1;
        gpci.pStages = &stage;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia_ci;
        gpci.pViewportState = &vp_ci;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms_ci;
        gpci.pDepthStencilState = &ds;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &dyn_ci;
        gpci.layout = shadow_pipeline_layout_;
        gpci.renderPass = shadow_render_pass_;

        if (!check_vk(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpci, nullptr, &shadow_pipeline_), "shadow_pipeline")) {
            cleanup_modules();
            return false;
        }
    }

    // 0b. Procedural Night Sky Dome Pipeline (fullscreen triangle, depth test/write OFF)
    {
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &scene_set_layout_;
        if (!check_vk(vkCreatePipelineLayout(device_, &plci, nullptr, &sky_pipeline_layout_), "sky_pipeline_layout")) {
            cleanup_modules();
            return false;
        }

        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 0, nullptr, 0, nullptr};
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;

        VkPipelineDepthStencilStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = VK_FALSE;
        ds.depthWriteEnable = VK_FALSE;

        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = full_vs;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = sky_fs;
        stages[1].pName = "main";

        VkGraphicsPipelineCreateInfo gpci{};
        gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia_ci;
        gpci.pViewportState = &vp_ci;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms_ci;
        gpci.pDepthStencilState = &ds;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &dyn_ci;
        gpci.layout = sky_pipeline_layout_;
        gpci.renderPass = hdr_render_pass_;

        if (!check_vk(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpci, nullptr, &sky_pipeline_), "sky_pipeline")) {
            cleanup_modules();
            return false;
        }
    }

    // 1. PBR Scene Graphics Pipeline
    {
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &scene_set_layout_;
        if (!check_vk(vkCreatePipelineLayout(device_, &plci, nullptr, &pbr_pipeline_layout_), "pbr_pipeline_layout")) {
            cleanup_modules();
            return false;
        }

        VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        std::array<VkVertexInputAttributeDescription, 7> attrs{{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    static_cast<uint32_t>(offsetof(Vertex, position))},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT,    static_cast<uint32_t>(offsetof(Vertex, normal))},
            {2, 0, VK_FORMAT_R32G32_SFLOAT,       static_cast<uint32_t>(offsetof(Vertex, uv))},
            {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, base_color))},
            {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, material_params))},
            {5, 0, VK_FORMAT_R32G32B32A32_UINT,   static_cast<uint32_t>(offsetof(Vertex, joints))},
            {6, 0, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, weights))}
        }};

        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
        vi.pVertexAttributeDescriptions = attrs.data();

        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_BACK_BIT;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;

        VkPipelineDepthStencilStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = VK_TRUE;
        ds.depthWriteEnable = VK_TRUE;
        ds.depthCompareOp = VK_COMPARE_OP_LESS;

        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = pbr_vs;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = pbr_fs;
        stages[1].pName = "main";

        VkGraphicsPipelineCreateInfo gpci{};
        gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia_ci;
        gpci.pViewportState = &vp_ci;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms_ci;
        gpci.pDepthStencilState = &ds;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &dyn_ci;
        gpci.layout = pbr_pipeline_layout_;
        gpci.renderPass = hdr_render_pass_;

        if (!check_vk(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpci, nullptr, &pbr_pipeline_), "pbr_pipeline")) {
            cleanup_modules();
            return false;
        }
    }

    // 2. GPU Compute Magic Particle Pipeline
    {
        VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ParticleComputePush)};
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &compute_set_layout_;
        plci.pushConstantRangeCount = 1;
        plci.pPushConstantRanges = &pcr;
        if (!check_vk(vkCreatePipelineLayout(device_, &plci, nullptr, &particle_comp_layout_), "particle_comp_layout")) {
            cleanup_modules();
            return false;
        }

        VkComputePipelineCreateInfo cpci{};
        cpci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cpci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cpci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cpci.stage.module = part_cs;
        cpci.stage.pName = "main";
        cpci.layout = particle_comp_layout_;
        if (!check_vk(vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &cpci, nullptr, &particle_comp_pipeline_), "particle_comp_pipeline")) {
            cleanup_modules();
            return false;
        }
    }

    // 3. Hybrid Volumetric Gas + Additive Spark Pipeline (Premultiplied Alpha: ONE, ONE_MINUS_SRC_ALPHA)
    {
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &scene_set_layout_;
        if (!check_vk(vkCreatePipelineLayout(device_, &plci, nullptr, &particle_gfx_layout_), "particle_gfx_layout")) {
            cleanup_modules();
            return false;
        }

        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 0, nullptr, 0, nullptr};
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;

        VkPipelineDepthStencilStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = VK_TRUE;
        ds.depthWriteEnable = VK_FALSE;
        ds.depthCompareOp = VK_COMPARE_OP_LESS;

        // Premultiplied Alpha: gas wisps (alpha > 0) absorb + emit smoothly; sparks (alpha == 0) add purely!
        VkPipelineColorBlendAttachmentState cba{};
        cba.blendEnable = VK_TRUE;
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = part_vs;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = part_fs;
        stages[1].pName = "main";

        VkGraphicsPipelineCreateInfo gpci{};
        gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia_ci;
        gpci.pViewportState = &vp_ci;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms_ci;
        gpci.pDepthStencilState = &ds;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &dyn_ci;
        gpci.layout = particle_gfx_layout_;
        gpci.renderPass = hdr_render_pass_;

        if (!check_vk(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpci, nullptr, &particle_gfx_pipeline_), "particle_gfx_pipeline")) {
            cleanup_modules();
            return false;
        }
    }

    auto make_fullscreen_pipe = [&](VkShaderModule fs, VkPipelineLayout layout, VkRenderPass rp, VkPipeline& out_pipe) -> bool {
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 0, nullptr, 0, nullptr};
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;

        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = full_vs;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";

        VkGraphicsPipelineCreateInfo gpci{};
        gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia_ci;
        gpci.pViewportState = &vp_ci;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms_ci;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &dyn_ci;
        gpci.layout = layout;
        gpci.renderPass = rp;
        return check_vk(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpci, nullptr, &out_pipe), "fullscreen_pipeline");
    };

    // 4. Bloom Bright + Blur Pipelines
    {
        VkPushConstantRange pcr{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostProcessPush)};
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &single_tex_set_layout_;
        plci.pushConstantRangeCount = 1;
        plci.pPushConstantRanges = &pcr;
        if (!check_vk(vkCreatePipelineLayout(device_, &plci, nullptr, &bloom_pipeline_layout_), "bloom_pipeline_layout")) {
            cleanup_modules();
            return false;
        }
        if (!make_fullscreen_pipe(bright_fs, bloom_pipeline_layout_, bloom_render_pass_, bloom_bright_pipeline_) ||
            !make_fullscreen_pipe(blur_fs, bloom_pipeline_layout_, bloom_render_pass_, bloom_blur_pipeline_)) {
            cleanup_modules();
            return false;
        }
    }

    // 5. AgX Tonemap + Composite Pipeline
    {
        VkPushConstantRange pcr{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostProcessPush)};
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &tonemap_set_layout_;
        plci.pushConstantRangeCount = 1;
        plci.pPushConstantRanges = &pcr;
        if (!check_vk(vkCreatePipelineLayout(device_, &plci, nullptr, &tonemap_pipeline_layout_), "tonemap_pipeline_layout")) {
            cleanup_modules();
            return false;
        }
        if (!make_fullscreen_pipe(tone_fs, tonemap_pipeline_layout_, tonemap_render_pass_, tonemap_pipeline_)) {
            cleanup_modules();
            return false;
        }
    }

    cleanup_modules();
    return true;
}

bool VulkanContext::create_scene_buffers(const CourtyardScene& scene) {
    const VkDeviceSize v_size = sizeof(Vertex) * scene.mesh.vertices.size();
    const VkDeviceSize i_size = sizeof(uint32_t) * scene.mesh.indices.size();
    index_count_ = static_cast<uint32_t>(scene.mesh.indices.size());

    if (!create_buffer(v_size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, vertex_buffer_)) return false;
    if (!upload_buffer_via_staging(scene.mesh.vertices.data(), v_size, vertex_buffer_.buffer)) return false;

    if (!create_buffer(i_size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, index_buffer_)) return false;
    return upload_buffer_via_staging(scene.mesh.indices.data(), i_size, index_buffer_.buffer);
}

bool VulkanContext::create_particle_buffer() {
    std::vector<ParticleGPU> init_particles(particle_count_);
    std::mt19937 rng(20261223u);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);

    for (uint32_t i = 0; i < particle_count_; ++i) {
        const bool is_spark = (i & 7u) != 0u;
        const float angle = u01(rng) * 6.2831853f;
        const float radius = 0.2f + u01(rng) * 3.6f;
        const float height = 0.5f + u01(rng) * 5.0f;
        init_particles[i].pos_life = {std::cos(angle) * radius, height, std::sin(angle) * radius, u01(rng)};
        init_particles[i].vel_size = {
            -std::sin(angle) * 1.4f, 0.9f + u01(rng) * 1.8f, std::cos(angle) * 1.4f,
            is_spark ? (0.02f + u01(rng) * 0.03f) : (0.45f + u01(rng) * 0.65f)
        };
        init_particles[i].color_seed = is_spark
            ? glm::vec4(0.18f * 3.0f, 0.80f * 3.0f, 1.0f * 3.0f, u01(rng) * 6.2831853f)
            : glm::vec4(0.06f * 1.3f, 0.50f * 1.3f, 0.88f * 1.3f, u01(rng) * 6.2831853f);
        init_particles[i].misc = {
            is_spark ? (1.2f + u01(rng) * 2.0f) : (2.0f + u01(rng) * 2.5f),
            0.0f,
            0.9f + u01(rng) * 0.8f,
            is_spark ? 1.0f : 0.0f
        };
    }

    const VkDeviceSize p_size = sizeof(ParticleGPU) * init_particles.size();
    if (!create_buffer(p_size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, particle_buffer_)) return false;
    return upload_buffer_via_staging(init_particles.data(), p_size, particle_buffer_.buffer);
}

bool VulkanContext::create_uniform_and_descriptors() {
    uniform_buffers_.resize(kMaxFramesInFlight);
    skinning_buffers_.resize(kMaxFramesInFlight);
    const SkinningUBO identity_skin{};
    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
        if (!create_buffer(sizeof(SceneUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           uniform_buffers_[i], true)) return false;
        if (!create_buffer(sizeof(SkinningUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           skinning_buffers_[i], true)) return false;
        std::memcpy(skinning_buffers_[i].mapped, &identity_skin, sizeof(SkinningUBO));
    }

    std::vector<VkDescriptorSetLayout> scene_layouts(kMaxFramesInFlight, scene_set_layout_);
    scene_sets_.resize(kMaxFramesInFlight);
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = descriptor_pool_;
    ai.descriptorSetCount = kMaxFramesInFlight;
    ai.pSetLayouts = scene_layouts.data();
    if (!check_vk(vkAllocateDescriptorSets(device_, &ai, scene_sets_.data()), "alloc scene_sets")) return false;

    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
        VkDescriptorBufferInfo ubo_info{uniform_buffers_[i].buffer, 0, sizeof(SceneUBO)};
        VkDescriptorBufferInfo part_info{particle_buffer_.buffer, 0, particle_buffer_.size};
        VkDescriptorImageInfo shadow_info{shadow_sampler_, shadow_depth_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        std::array<VkDescriptorImageInfo, 5> tex_infos{{
            {repeat_sampler_, noise_atlas_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {repeat_sampler_, cobble_albedo_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {repeat_sampler_, cobble_normal_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {repeat_sampler_, stone_albedo_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {repeat_sampler_, stone_normal_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}
        }};

        VkDescriptorBufferInfo skin_info{skinning_buffers_[i].buffer, 0, sizeof(SkinningUBO)};
        std::array<VkDescriptorImageInfo, kMaxGltfTexSlots> gltf_tex_infos{};
        std::array<VkDescriptorImageInfo, kMaxGltfTexSlots> gltf_nrm_infos{};
        std::array<VkDescriptorImageInfo, kMaxGltfTexSlots> gltf_mr_infos{};
        for (uint32_t s = 0; s < kMaxGltfTexSlots; ++s) {
            gltf_tex_infos[s] = {repeat_sampler_, gltf_albedo_tex_[s].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            gltf_nrm_infos[s] = {repeat_sampler_, gltf_normal_tex_[s].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            gltf_mr_infos[s]  = {repeat_sampler_, gltf_mr_tex_[s].view,     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        }

        std::array<VkWriteDescriptorSet, 12> w{};
        w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[0].dstSet = scene_sets_[i];
        w[0].dstBinding = 0;
        w[0].descriptorCount = 1;
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        w[0].pBufferInfo = &ubo_info;

        w[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[1].dstSet = scene_sets_[i];
        w[1].dstBinding = 1;
        w[1].descriptorCount = 1;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[1].pBufferInfo = &part_info;

        w[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[2].dstSet = scene_sets_[i];
        w[2].dstBinding = 2;
        w[2].descriptorCount = 1;
        w[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[2].pImageInfo = &shadow_info;

        for (uint32_t k = 0; k < 5; ++k) {
            w[3 + k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[3 + k].dstSet = scene_sets_[i];
            w[3 + k].dstBinding = 3 + k;
            w[3 + k].descriptorCount = 1;
            w[3 + k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w[3 + k].pImageInfo = &tex_infos[k];
        }

        w[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[8].dstSet = scene_sets_[i];
        w[8].dstBinding = 8;
        w[8].descriptorCount = 1;
        w[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        w[8].pBufferInfo = &skin_info;

        w[9].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[9].dstSet = scene_sets_[i];
        w[9].dstBinding = 9;
        w[9].descriptorCount = kMaxGltfTexSlots;
        w[9].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[9].pImageInfo = gltf_tex_infos.data();

        w[10].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[10].dstSet = scene_sets_[i];
        w[10].dstBinding = 10;
        w[10].descriptorCount = kMaxGltfTexSlots;
        w[10].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[10].pImageInfo = gltf_nrm_infos.data();

        w[11].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[11].dstSet = scene_sets_[i];
        w[11].dstBinding = 11;
        w[11].descriptorCount = kMaxGltfTexSlots;
        w[11].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[11].pImageInfo = gltf_mr_infos.data();

        vkUpdateDescriptorSets(device_, static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
    }

    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &compute_set_layout_;
    if (!check_vk(vkAllocateDescriptorSets(device_, &ai, &compute_set_), "alloc compute_set")) return false;
    {
        VkDescriptorBufferInfo part_info{particle_buffer_.buffer, 0, particle_buffer_.size};
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = compute_set_;
        w.dstBinding = 0;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w.pBufferInfo = &part_info;
        vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
    }

    std::array<VkDescriptorSetLayout, 3> single_layouts = {single_tex_set_layout_, single_tex_set_layout_, single_tex_set_layout_};
    std::array<VkDescriptorSet, 3> single_sets{};
    ai.descriptorSetCount = 3;
    ai.pSetLayouts = single_layouts.data();
    if (!check_vk(vkAllocateDescriptorSets(device_, &ai, single_sets.data()), "alloc bloom sets")) return false;
    bright_pass_set_ = single_sets[0];
    blur_from_a_set_ = single_sets[1];
    blur_from_b_set_ = single_sets[2];

    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &tonemap_set_layout_;
    if (!check_vk(vkAllocateDescriptorSets(device_, &ai, &tonemap_set_), "alloc tonemap set")) return false;

    update_post_descriptors();
    return true;
}

void VulkanContext::update_post_descriptors() {
    auto write_tex = [this](VkDescriptorSet set, uint32_t binding, VkImageView view) {
        VkDescriptorImageInfo ii{linear_sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = binding;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &ii;
        vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
    };

    write_tex(bright_pass_set_, 0, hdr_color_.view);
    write_tex(blur_from_a_set_, 0, bloom_a_.view);
    write_tex(blur_from_b_set_, 0, bloom_b_.view);
    write_tex(tonemap_set_, 0, hdr_color_.view);
    write_tex(tonemap_set_, 1, bloom_a_.view);
}

bool VulkanContext::create_sync_objects() {
    image_available_sems_.resize(kMaxFramesInFlight);
    render_finished_sems_.resize(kMaxFramesInFlight);
    in_flight_fences_.resize(kMaxFramesInFlight);

    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT};

    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
        if (!check_vk(vkCreateSemaphore(device_, &sci, nullptr, &image_available_sems_[i]), "sem avail") ||
            !check_vk(vkCreateSemaphore(device_, &sci, nullptr, &render_finished_sems_[i]), "sem done") ||
            !check_vk(vkCreateFence(device_, &fci, nullptr, &in_flight_fences_[i]), "fence")) {
            return false;
        }
    }
    return true;
}

void VulkanContext::cleanup_swapchain_dependent() {
    if (device_ == VK_NULL_HANDLE) return;
    for (auto fb : swapchain_framebuffers_) vkDestroyFramebuffer(device_, fb, nullptr);
    swapchain_framebuffers_.clear();
    if (hdr_framebuffer_) { vkDestroyFramebuffer(device_, hdr_framebuffer_, nullptr); hdr_framebuffer_ = VK_NULL_HANDLE; }
    if (bloom_fb_a_) { vkDestroyFramebuffer(device_, bloom_fb_a_, nullptr); bloom_fb_a_ = VK_NULL_HANDLE; }
    if (bloom_fb_b_) { vkDestroyFramebuffer(device_, bloom_fb_b_, nullptr); bloom_fb_b_ = VK_NULL_HANDLE; }

    destroy_image(hdr_color_);
    destroy_image(depth_image_);
    destroy_image(bloom_a_);
    destroy_image(bloom_b_);

    for (auto v : swapchain_views_) vkDestroyImageView(device_, v, nullptr);
    swapchain_views_.clear();
    if (swapchain_) { vkDestroySwapchainKHR(device_, swapchain_, nullptr); swapchain_ = VK_NULL_HANDLE; }
}

bool VulkanContext::recreate_swapchain() {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    if (w <= 0 || h <= 0) return true;

    vkDeviceWaitIdle(device_);
    cleanup_swapchain_dependent();
    if (!create_swapchain()) return false;
    if (!create_offscreen_targets()) return false;
    if (!create_framebuffers()) return false;
    update_post_descriptors();
    framebuffer_resized_ = false;
    return true;
}

bool VulkanContext::draw_frame(const SceneUBO& ubo, const ParticleComputePush& particle_pc, const PostProcessPush& post_pc, const SkinningUBO* skin_ubo, bool skin_animated) {
    if (!initialized_) return false;
    if (framebuffer_resized_) {
        if (!recreate_swapchain()) return false;
    }

    vkWaitForFences(device_, 1, &in_flight_fences_[current_frame_], VK_TRUE, UINT64_MAX);

    uint32_t image_index = 0;
    VkResult acq = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, image_available_sems_[current_frame_], VK_NULL_HANDLE, &image_index);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
        return recreate_swapchain();
    }
    if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) return false;

    vkResetFences(device_, 1, &in_flight_fences_[current_frame_]);
    std::memcpy(uniform_buffers_[current_frame_].mapped, &ubo, sizeof(SceneUBO));
    if (skin_ubo) {
        std::memcpy(skinning_buffers_[current_frame_].mapped, skin_ubo, sizeof(SkinningUBO));
        if (skin_animated) shadow_dirty_ = true;
    }

    VkCommandBuffer cmd = command_buffers_[current_frame_];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, 0, nullptr};
    vkBeginCommandBuffer(cmd, &bi);

    // 1. GPU Compute Shader: simulate 64K hybrid volumetric gas + spark particles
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, particle_comp_pipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, particle_comp_layout_, 0, 1, &compute_set_, 0, nullptr);
    vkCmdPushConstants(cmd, particle_comp_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ParticleComputePush), &particle_pc);
    vkCmdDispatch(cmd, (particle_count_ + 255u) / 256u, 1, 1);

    VkBufferMemoryBarrier ssbo_barrier{};
    ssbo_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    ssbo_barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    ssbo_barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    ssbo_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ssbo_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ssbo_barrier.buffer = particle_buffer_.buffer;
    ssbo_barrier.offset = 0;
    ssbo_barrier.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                         0, 0, nullptr, 1, &ssbo_barrier, 0, nullptr);

    auto set_vp = [cmd](uint32_t w, uint32_t h) {
        VkViewport vp{0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f};
        VkRect2D sc{{0, 0}, {w, h}};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
    };

    // 2. 2048x2048 Lazy Shadow Map Pass (0.00 ms/frame when moon direction & static scene are unchanged)
    if (shadow_dirty_ || ubo.light_view_proj != last_light_vp_) {
        VkClearValue clear_depth{};
        clear_depth.depthStencil = {1.0f, 0};

        VkRenderPassBeginInfo srp{};
        srp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        srp.renderPass = shadow_render_pass_;
        srp.framebuffer = shadow_framebuffer_;
        srp.renderArea = {{0, 0}, {kShadowMapSize, kShadowMapSize}};
        srp.clearValueCount = 1;
        srp.pClearValues = &clear_depth;

        vkCmdBeginRenderPass(cmd, &srp, VK_SUBPASS_CONTENTS_INLINE);
        set_vp(kShadowMapSize, kShadowMapSize);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_pipeline_layout_, 0, 1, &scene_sets_[current_frame_], 0, nullptr);
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer_.buffer, &offset);
        vkCmdBindIndexBuffer(cmd, index_buffer_.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, index_count_, 1, 0, 0, 0);
        vkCmdEndRenderPass(cmd);

        shadow_dirty_ = false;
        last_light_vp_ = ubo.light_view_proj;
    }

    // 3. HDR Sky Dome + PBR Courtyard + Volumetric Gas & Spark Particles Pass
    {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = {{0.006f, 0.012f, 0.024f, 1.0f}};
        clears[1].depthStencil = {1.0f, 0};

        VkRenderPassBeginInfo rp{};
        rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rp.renderPass = hdr_render_pass_;
        rp.framebuffer = hdr_framebuffer_;
        rp.renderArea = {{0, 0}, {hdr_color_.width, hdr_color_.height}};
        rp.clearValueCount = static_cast<uint32_t>(clears.size());
        rp.pClearValues = clears.data();

        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        set_vp(hdr_color_.width, hdr_color_.height);

        // 3a. Procedural Darujhistan night sky + moonlit storm clouds + Moon's Spawn
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sky_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sky_pipeline_layout_, 0, 1, &scene_sets_[current_frame_], 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        // 3b. Darujhistan PBR courtyard with 16-tap PCF shadows & raymarched ground mist
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbr_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbr_pipeline_layout_, 0, 1, &scene_sets_[current_frame_], 0, nullptr);
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer_.buffer, &offset);
        vkCmdBindIndexBuffer(cmd, index_buffer_.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, index_count_, 1, 0, 0, 0);

        // 3c. 64K Hybrid Volumetric Gas Plumes & Curl-Noise Sparks (Premultiplied Alpha)
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particle_gfx_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particle_gfx_layout_, 0, 1, &scene_sets_[current_frame_], 0, nullptr);
        vkCmdDraw(cmd, particle_count_ * 6u, 1, 0, 0);

        vkCmdEndRenderPass(cmd);
    }

    // 4. Bloom Bright Extraction -> bloom_a_
    {
        VkRenderPassBeginInfo rp{};
        rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rp.renderPass = bloom_render_pass_;
        rp.framebuffer = bloom_fb_a_;
        rp.renderArea = {{0, 0}, {bloom_a_.width, bloom_a_.height}};

        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        set_vp(bloom_a_.width, bloom_a_.height);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloom_bright_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloom_pipeline_layout_, 0, 1, &bright_pass_set_, 0, nullptr);
        vkCmdPushConstants(cmd, bloom_pipeline_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostProcessPush), &post_pc);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    // 5. Bloom Separable Ping-Pong Blur
    for (int iter = 0; iter < 2; ++iter) {
        PostProcessPush blur_h = post_pc;
        blur_h.horizontal = 1;
        VkRenderPassBeginInfo rph{};
        rph.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rph.renderPass = bloom_render_pass_;
        rph.framebuffer = bloom_fb_b_;
        rph.renderArea = {{0, 0}, {bloom_b_.width, bloom_b_.height}};
        vkCmdBeginRenderPass(cmd, &rph, VK_SUBPASS_CONTENTS_INLINE);
        set_vp(bloom_b_.width, bloom_b_.height);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloom_blur_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloom_pipeline_layout_, 0, 1, &blur_from_a_set_, 0, nullptr);
        vkCmdPushConstants(cmd, bloom_pipeline_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostProcessPush), &blur_h);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);

        PostProcessPush blur_v = post_pc;
        blur_v.horizontal = 0;
        VkRenderPassBeginInfo rpv{};
        rpv.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpv.renderPass = bloom_render_pass_;
        rpv.framebuffer = bloom_fb_a_;
        rpv.renderArea = {{0, 0}, {bloom_a_.width, bloom_a_.height}};
        vkCmdBeginRenderPass(cmd, &rpv, VK_SUBPASS_CONTENTS_INLINE);
        set_vp(bloom_a_.width, bloom_a_.height);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloom_blur_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloom_pipeline_layout_, 0, 1, &blur_from_b_set_, 0, nullptr);
        vkCmdPushConstants(cmd, bloom_pipeline_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostProcessPush), &blur_v);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    // 6. AgX Filmic Tonemapping + Bloom Composite -> Swapchain
    {
        VkRenderPassBeginInfo rp{};
        rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rp.renderPass = tonemap_render_pass_;
        rp.framebuffer = swapchain_framebuffers_[image_index];
        rp.renderArea = {{0, 0}, swapchain_extent_};

        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        set_vp(swapchain_extent_.width, swapchain_extent_.height);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, tonemap_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, tonemap_pipeline_layout_, 0, 1, &tonemap_set_, 0, nullptr);
        vkCmdPushConstants(cmd, tonemap_pipeline_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostProcessPush), &post_pc);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &image_available_sems_[current_frame_];
    si.pWaitDstStageMask = &wait_stage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &render_finished_sems_[current_frame_];

    if (!check_vk(vkQueueSubmit(graphics_queue_, 1, &si, in_flight_fences_[current_frame_]), "vkQueueSubmit")) return false;

    VkPresentInfoKHR pi{};
    pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &render_finished_sems_[current_frame_];
    pi.swapchainCount = 1;
    pi.pSwapchains = &swapchain_;
    pi.pImageIndices = &image_index;

    VkResult pres = vkQueuePresentKHR(present_queue_, &pi);
    if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR || framebuffer_resized_) {
        if (!recreate_swapchain()) return false;
    }

    current_frame_ = (current_frame_ + 1) % kMaxFramesInFlight;
    return true;
}

uint32_t VulkanContext::find_memory_type(uint32_t type_filter, VkMemoryPropertyFlags properties) const {
    VkPhysicalDeviceMemoryProperties mem_props{};
    vkGetPhysicalDeviceMemoryProperties(physical_device_, &mem_props);
    for (uint32_t i = 0; i < mem_props.memoryTypeCount; ++i) {
        if ((type_filter & (1u << i)) && (mem_props.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return 0;
}

bool VulkanContext::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, GpuBuffer& out, bool map_memory) {
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = size;
    bci.usage = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!check_vk(vkCreateBuffer(device_, &bci, nullptr, &out.buffer), "vkCreateBuffer")) return false;

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device_, out.buffer, &req);

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = find_memory_type(req.memoryTypeBits, props);
    if (!check_vk(vkAllocateMemory(device_, &mai, nullptr, &out.memory), "vkAllocateMemory(buf)")) return false;
    vkBindBufferMemory(device_, out.buffer, out.memory, 0);
    out.size = size;
    if (map_memory) {
        vkMapMemory(device_, out.memory, 0, size, 0, &out.mapped);
    }
    return true;
}

void VulkanContext::destroy_buffer(GpuBuffer& buf) {
    if (device_ == VK_NULL_HANDLE) return;
    if (buf.mapped && buf.memory) {
        vkUnmapMemory(device_, buf.memory);
        buf.mapped = nullptr;
    }
    if (buf.buffer) { vkDestroyBuffer(device_, buf.buffer, nullptr); buf.buffer = VK_NULL_HANDLE; }
    if (buf.memory) { vkFreeMemory(device_, buf.memory, nullptr); buf.memory = VK_NULL_HANDLE; }
    buf.size = 0;
}

bool VulkanContext::create_image(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect, GpuImage& out, uint32_t mip_levels) {
    mip_levels = std::max(1u, mip_levels);
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {w, h, 1};
    ici.mipLevels = mip_levels;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (!check_vk(vkCreateImage(device_, &ici, nullptr, &out.image), "vkCreateImage")) return false;

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device_, out.image, &req);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = find_memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (!check_vk(vkAllocateMemory(device_, &mai, nullptr, &out.memory), "vkAllocateMemory(img)")) return false;
    vkBindImageMemory(device_, out.image, out.memory, 0);

    VkImageViewCreateInfo iv{};
    iv.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    iv.image = out.image;
    iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    iv.format = fmt;
    iv.subresourceRange.aspectMask = aspect;
    iv.subresourceRange.levelCount = mip_levels;
    iv.subresourceRange.layerCount = 1;
    if (!check_vk(vkCreateImageView(device_, &iv, nullptr, &out.view), "vkCreateImageView")) return false;

    out.format = fmt;
    out.width = w;
    out.height = h;
    out.mip_levels = mip_levels;
    return true;
}

bool VulkanContext::create_material_textures(const std::array<GltfPbrTextureSlot, kMaxGltfTexSlots>* gltf_slots) {
    const EngineTexturePack pack = build_procedural_texture_pack();
    if (!upload_texture_with_mipmaps(pack.noise_atlas, noise_atlas_tex_)) return false;
    if (!upload_texture_with_mipmaps(pack.cobble_albedo_ao, cobble_albedo_tex_)) return false;
    if (!upload_texture_with_mipmaps(pack.cobble_normal_rgh, cobble_normal_tex_)) return false;
    if (!upload_texture_with_mipmaps(pack.stone_albedo_ao, stone_albedo_tex_)) return false;
    if (!upload_texture_with_mipmaps(pack.stone_normal_rgh, stone_normal_tex_)) return false;

    TextureImageData white_1x1;
    white_1x1.width = 1; white_1x1.height = 1; white_1x1.srgb = true; white_1x1.rgba = {255, 255, 255, 255};
    TextureImageData flat_normal_1x1;
    flat_normal_1x1.width = 1; flat_normal_1x1.height = 1; flat_normal_1x1.srgb = false; flat_normal_1x1.rgba = {128, 128, 255, 255};
    TextureImageData white_linear_1x1;
    white_linear_1x1.width = 1; white_linear_1x1.height = 1; white_linear_1x1.srgb = false; white_linear_1x1.rgba = {255, 255, 255, 255};

    for (uint32_t s = 0; s < kMaxGltfTexSlots; ++s) {
        const TextureImageData* alb = gltf_slots ? &(*gltf_slots)[s].albedo : nullptr;
        const TextureImageData* nrm = gltf_slots ? &(*gltf_slots)[s].normal : nullptr;
        const TextureImageData* mr  = gltf_slots ? &(*gltf_slots)[s].mr     : nullptr;
        if (alb && alb->width > 0 && alb->height > 0 && !alb->rgba.empty()) {
            if (!upload_texture_with_mipmaps(*alb, gltf_albedo_tex_[s])) return false;
        } else {
            if (!upload_texture_with_mipmaps(white_1x1, gltf_albedo_tex_[s])) return false;
        }
        if (nrm && nrm->width > 0 && nrm->height > 0 && !nrm->rgba.empty()) {
            if (!upload_texture_with_mipmaps(*nrm, gltf_normal_tex_[s])) return false;
        } else {
            if (!upload_texture_with_mipmaps(flat_normal_1x1, gltf_normal_tex_[s])) return false;
        }
        if (mr && mr->width > 0 && mr->height > 0 && !mr->rgba.empty()) {
            if (!upload_texture_with_mipmaps(*mr, gltf_mr_tex_[s])) return false;
        } else {
            if (!upload_texture_with_mipmaps(white_linear_1x1, gltf_mr_tex_[s])) return false;
        }
    }

    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.anisotropyEnable = anisotropy_enabled_ ? VK_TRUE : VK_FALSE;
    sci.maxAnisotropy = max_anisotropy_;
    sci.minLod = 0.0f;
    sci.maxLod = 12.0f;
    return check_vk(vkCreateSampler(device_, &sci, nullptr, &repeat_sampler_), "vkCreateSampler(repeat)");
}

bool VulkanContext::upload_texture_with_mipmaps(const TextureImageData& tex, GpuImage& out) {
    const VkFormat fmt = tex.srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
    VkFormatProperties fmt_props{};
    vkGetPhysicalDeviceFormatProperties(physical_device_, fmt, &fmt_props);
    const bool can_blit_linear = (fmt_props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;

    uint32_t mip_levels = 1;
    if (can_blit_linear) {
        mip_levels = static_cast<uint32_t>(std::floor(std::log2(static_cast<double>(std::max(tex.width, tex.height))))) + 1u;
    }

    const VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                    (mip_levels > 1 ? static_cast<VkImageUsageFlags>(VK_IMAGE_USAGE_TRANSFER_SRC_BIT) : VkImageUsageFlags{0});
    if (!create_image(tex.width, tex.height, fmt, usage, VK_IMAGE_ASPECT_COLOR_BIT, out, mip_levels)) {
        return false;
    }

    const VkDeviceSize byte_size = static_cast<VkDeviceSize>(tex.rgba.size());
    GpuBuffer staging;
    if (!create_buffer(byte_size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                       staging, true)) {
        return false;
    }
    std::memcpy(staging.mapped, tex.rgba.data(), tex.rgba.size());

    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = command_pool_;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(device_, &ai, &cmd);

    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    vkBeginCommandBuffer(cmd, &bi);

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.image = out.image;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = mip_levels;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {tex.width, tex.height, 1};
    vkCmdCopyBufferToImage(cmd, staging.buffer, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.subresourceRange.levelCount = 1;
    int32_t mip_w = static_cast<int32_t>(tex.width);
    int32_t mip_h = static_cast<int32_t>(tex.height);

    for (uint32_t i = 1; i < mip_levels; ++i) {
        barrier.subresourceRange.baseMipLevel = i - 1;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);

        VkImageBlit blit{};
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {mip_w, mip_h, 1};
        blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.srcSubresource.mipLevel = i - 1;
        blit.srcSubresource.layerCount = 1;
        blit.dstOffsets[0] = {0, 0, 0};
        blit.dstOffsets[1] = {mip_w > 1 ? mip_w / 2 : 1, mip_h > 1 ? mip_h / 2 : 1, 1};
        blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.dstSubresource.mipLevel = i;
        blit.dstSubresource.layerCount = 1;
        vkCmdBlitImage(cmd, out.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);

        if (mip_w > 1) mip_w /= 2;
        if (mip_h > 1) mip_h /= 2;
    }

    barrier.subresourceRange.baseMipLevel = mip_levels - 1;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    vkEndCommandBuffer(cmd);

    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &cmd, 0, nullptr};
    vkQueueSubmit(graphics_queue_, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(graphics_queue_);
    vkFreeCommandBuffers(device_, command_pool_, 1, &cmd);
    destroy_buffer(staging);
    return true;
}

void VulkanContext::destroy_image(GpuImage& img) {
    if (device_ == VK_NULL_HANDLE) return;
    if (img.view) { vkDestroyImageView(device_, img.view, nullptr); img.view = VK_NULL_HANDLE; }
    if (img.image) { vkDestroyImage(device_, img.image, nullptr); img.image = VK_NULL_HANDLE; }
    if (img.memory) { vkFreeMemory(device_, img.memory, nullptr); img.memory = VK_NULL_HANDLE; }
}

VkShaderModule VulkanContext::load_shader_module(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "[Malazan3D] Failed to open SPIR-V shader: " << path << "\n";
        return VK_NULL_HANDLE;
    }
    const size_t size = static_cast<size_t>(file.tellg());
    std::vector<uint32_t> code((size + 3) / 4);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(code.data()), static_cast<std::streamsize>(size));

    VkShaderModuleCreateInfo smci{};
    smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = size;
    smci.pCode = code.data();
    VkShaderModule mod = VK_NULL_HANDLE;
    if (!check_vk(vkCreateShaderModule(device_, &smci, nullptr, &mod), "vkCreateShaderModule")) return VK_NULL_HANDLE;
    return mod;
}

bool VulkanContext::upload_buffer_via_staging(const void* data, VkDeviceSize size, VkBuffer dst_buffer) {
    GpuBuffer staging;
    if (!create_buffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                       staging, true)) return false;
    std::memcpy(staging.mapped, data, static_cast<size_t>(size));

    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = command_pool_;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(device_, &ai, &cmd);

    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    vkBeginCommandBuffer(cmd, &bi);
    VkBufferCopy copy{0, 0, size};
    vkCmdCopyBuffer(cmd, staging.buffer, dst_buffer, 1, &copy);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &cmd, 0, nullptr};
    vkQueueSubmit(graphics_queue_, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(graphics_queue_);
    vkFreeCommandBuffers(device_, command_pool_, 1, &cmd);
    destroy_buffer(staging);
    return true;
}

} // namespace malazan3d
