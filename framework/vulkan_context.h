#pragma once

#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>

#include <glm/glm.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class QWidget;

constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;

struct Vertex
{
    glm::vec3 pos;
    glm::vec3 color;

    static vk::VertexInputBindingDescription bindingDescription()
    {
        return { 0, sizeof(Vertex), vk::VertexInputRate::eVertex };
    }

    static std::array<vk::VertexInputAttributeDescription, 2> attributeDescriptions()
    {
        return {
            vk::VertexInputAttributeDescription(0, 0, vk::Format::eR32G32B32Sfloat, offsetof(Vertex, pos)),
            vk::VertexInputAttributeDescription(1, 0, vk::Format::eR32G32B32Sfloat, offsetof(Vertex, color)),
        };
    }
};

struct UniformBufferObject
{
    glm::mat4 mvp;
};

struct QueueFamilyIndices
{
    std::optional<uint32_t> graphics;
    std::optional<uint32_t> present;

    bool complete() const { return graphics.has_value() && present.has_value(); }
};

struct SwapchainSupportDetails
{
    vk::SurfaceCapabilitiesKHR capabilities;
    std::vector<vk::SurfaceFormatKHR> formats;
    std::vector<vk::PresentModeKHR> presentModes;
};

// ---------------------------------------------------------------------------
// VulkanContext
//
// 第 01/03 章共用的最小渲染上下文：
//   Instance -> Surface -> PhysicalDevice -> Device -> Swapchain -> ImageView
//   -> RenderPass -> DescriptorSetLayout -> PipelineLayout -> Pipeline
//   -> Framebuffer -> CommandPool/Buffer -> Vertex/Index/Uniform Buffer
//   -> DescriptorPool/Set -> Semaphore/Fence
//
// 它故意保持“扁平、可读”，每个创建步骤一个函数，方便正文逐段对照。
// 后续章节会在此基础上替换/扩展，而不是隐藏内部细节。
// ---------------------------------------------------------------------------
class VulkanContext
{
public:
    VulkanContext(QWidget* window, std::string appName, bool enableDepth = false, bool enableTexture = false);
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    bool initialize();

    void drawFrame();
    void onResize();
    void waitIdle();

    void requestSwapchainRecreate() { m_framebufferResized = true; }
    void cyclePresentMode();
    vk::PresentModeKHR presentMode() const { return m_presentMode; }
    uint32_t swapchainImageCount() const { return static_cast<uint32_t>(m_swapchainImages.size()); }

    void setSplitViewport(bool enabled) { m_splitViewport = enabled; }
    bool splitViewport() const { return m_splitViewport; }
    int pipelineRebuildCount() const { return m_pipelineRebuildCount; }

    void setTrace(bool enabled) { m_trace = enabled; }
    bool trace() const { return m_trace; }

    vk::Extent2D extent() const { return m_swapchainExtent; }
    uint32_t currentFrame() const { return m_currentFrame; }
    uint32_t imageIndex() const { return m_imageIndex; }

    void setFrameCallback(std::function<void(uint32_t, uint32_t)> callback)
    {
        m_frameCallback = std::move(callback);
    }

private:
    void createInstance();
    void setupDebugMessenger();
    void createSurface();
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createSwapchain();
    void createImageViews();
    void createDepthResources();
    void createRenderPass();
    void createDescriptorSetLayout();
    void createGraphicsPipeline();
    void createFramebuffers();
    void createCommandPool();
    void createVertexBuffer();
    void createIndexBuffer();
    void createUniformBuffers();
    void createTexture();
    void createDescriptorPool();
    void createDescriptorSets();
    void createCommandBuffers();
    void createSyncObjects();
    void createRenderFinishedSemaphores();

    void recordCommandBuffer(vk::raii::CommandBuffer& commandBuffer, uint32_t imageIndex);
    void updateUniformBuffer(uint32_t frameIndex);
    void recreateSwapchain();
    void cleanupSwapchain();

    // helpers
    void createBuffer(vk::DeviceSize size,
                      vk::BufferUsageFlags usage,
                      vk::MemoryPropertyFlags properties,
                      vk::raii::Buffer& buffer,
                      vk::raii::DeviceMemory& memory);
    void copyBuffer(vk::raii::Buffer& src, vk::raii::Buffer& dst, vk::DeviceSize size);
    uint32_t findMemoryType(uint32_t typeFilter, vk::MemoryPropertyFlags properties) const;
    vk::raii::ShaderModule createShaderModule(const std::vector<char>& code);

    QueueFamilyIndices findQueueFamilies(const vk::raii::PhysicalDevice& device) const;
    bool checkDeviceExtensionSupport(const vk::raii::PhysicalDevice& device) const;
    bool isDeviceSuitable(const vk::raii::PhysicalDevice& device) const;
    SwapchainSupportDetails querySwapchainSupport(const vk::raii::PhysicalDevice& device) const;

    vk::SurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<vk::SurfaceFormatKHR>& formats) const;
    vk::PresentModeKHR chooseSwapPresentMode(const std::vector<vk::PresentModeKHR>& modes) const;
    vk::Extent2D chooseSwapExtent(const vk::SurfaceCapabilitiesKHR& capabilities) const;
    vk::CompositeAlphaFlagBitsKHR chooseCompositeAlpha(const vk::SurfaceCapabilitiesKHR& capabilities) const;

    bool checkValidationLayerSupport() const;
    static const std::vector<const char*>& validationLayers();
    static vk::DebugUtilsMessengerCreateInfoEXT populateDebugMessengerCreateInfo();
    static VKAPI_ATTR vk::Bool32 VKAPI_CALL debugCallback(
        vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
        vk::DebugUtilsMessageTypeFlagsEXT types,
        const vk::DebugUtilsMessengerCallbackDataEXT* callbackData,
        void* userData);

    // ------------------------------------------------------------------
    // 成员声明顺序 = 创建顺序；析构逆序，保证 device 最后销毁。
    // ------------------------------------------------------------------
    QWidget* m_window = nullptr;
    std::string m_appName;

    vk::raii::Context m_context;

    vk::raii::Instance m_instance{ nullptr };
    vk::raii::DebugUtilsMessengerEXT m_debugMessenger{ nullptr };
    vk::raii::SurfaceKHR m_surface{ nullptr };
    vk::raii::PhysicalDevice m_physicalDevice{ nullptr };
    vk::raii::Device m_device{ nullptr };
    vk::raii::Queue m_graphicsQueue{ nullptr };
    vk::raii::Queue m_presentQueue{ nullptr };

    vk::raii::SwapchainKHR m_swapchain{ nullptr };
    std::vector<vk::Image> m_swapchainImages;
    vk::Format m_swapchainFormat = vk::Format::eUndefined;
    vk::Extent2D m_swapchainExtent{};
    std::vector<vk::raii::ImageView> m_swapchainImageViews;

    vk::raii::Image m_depthImage{ nullptr };
    vk::raii::DeviceMemory m_depthMemory{ nullptr };
    vk::raii::ImageView m_depthView{ nullptr };

    vk::raii::RenderPass m_renderPass{ nullptr };
    vk::raii::DescriptorSetLayout m_descriptorSetLayout{ nullptr };
    vk::raii::PipelineLayout m_pipelineLayout{ nullptr };
    vk::raii::Pipeline m_graphicsPipeline{ nullptr };
    std::vector<vk::raii::Framebuffer> m_swapchainFramebuffers;

    vk::raii::CommandPool m_commandPool{ nullptr };
    std::vector<vk::raii::CommandBuffer> m_commandBuffers;

    vk::raii::Buffer m_vertexBuffer{ nullptr };
    vk::raii::DeviceMemory m_vertexBufferMemory{ nullptr };
    vk::raii::Buffer m_indexBuffer{ nullptr };
    vk::raii::DeviceMemory m_indexBufferMemory{ nullptr };

    std::vector<vk::raii::Buffer> m_uniformBuffers;
    std::vector<vk::raii::DeviceMemory> m_uniformBuffersMemory;

    vk::raii::Image m_textureImage{ nullptr };
    vk::raii::DeviceMemory m_textureMemory{ nullptr };
    vk::raii::ImageView m_textureView{ nullptr };
    vk::raii::Sampler m_textureSampler{ nullptr };

    vk::raii::DescriptorPool m_descriptorPool{ nullptr };
    std::vector<vk::raii::DescriptorSet> m_descriptorSets;

    std::vector<vk::raii::Semaphore> m_imageAvailableSemaphores;
    std::vector<vk::raii::Semaphore> m_renderFinishedSemaphores;
    std::vector<vk::raii::Fence> m_inFlightFences;
    std::vector<vk::Fence> m_imagesInFlight;

    QueueFamilyIndices m_queueFamilies;
    uint32_t m_currentFrame = 0;
    uint32_t m_imageIndex = 0;
    bool m_framebufferResized = false;
    bool m_trace = false;
    bool m_splitViewport = false;
    bool m_enableDepth = false;
    bool m_enableTexture = false;
    uint32_t m_indexCount = 3;
    int m_pipelineRebuildCount = 0;
    vk::PresentModeKHR m_presentMode = vk::PresentModeKHR::eFifo;
    std::optional<vk::PresentModeKHR> m_requestedPresentMode;
    bool m_enableValidation =
#ifndef NDEBUG
        true;
#else
        false;
#endif

    std::chrono::steady_clock::time_point m_startTime = std::chrono::steady_clock::now();
    std::function<void(uint32_t, uint32_t)> m_frameCallback;
};
