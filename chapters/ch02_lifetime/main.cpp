#include <QApplication>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "common/demo_log.h"
#include "common/demo_util.h"

// ---------------------------------------------------------------------------
// 第 02 章：资源生命周期
//
// 这个 demo 不画东西，只做一件事：把一条真实的 Vulkan 对象链按依赖顺序建起来，
// 然后按“正常逆序”或“故意错误顺序”销毁，观察 Validation Layer 的反应。
//
// 正常模式：Fence -> Semaphore -> Pipeline -> ... -> ImageView -> Image -> ...
// 错误模式：先销毁 ImageView，再销毁 Framebuffer（Framebuffer 还引用着它）。
// ---------------------------------------------------------------------------

namespace {

constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";

VKAPI_ATTR vk::Bool32 VKAPI_CALL debugCallback(
    vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
    vk::DebugUtilsMessageTypeFlagsEXT,
    const vk::DebugUtilsMessengerCallbackDataEXT* data,
    void*)
{
    const char* level = "info";
    if (severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning) {
        level = "warning";
    } else if (severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eError) {
        level = "error";
    }

    std::cerr << "[validation/" << level << "] " << data->pMessage << std::endl;
    return VK_FALSE;
}

vk::DebugUtilsMessengerCreateInfoEXT debugCreateInfo()
{
    constexpr vk::DebugUtilsMessageSeverityFlagsEXT severity(
        vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
        vk::DebugUtilsMessageSeverityFlagBitsEXT::eError);

    constexpr vk::DebugUtilsMessageTypeFlagsEXT types(
        vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
        vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
        vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance);

    return { {}, severity, types, &debugCallback };
}

bool validationAvailable(const vk::raii::Context& context)
{
    const auto layers = context.enumerateInstanceLayerProperties();
    return std::any_of(layers.begin(), layers.end(), [](const vk::LayerProperties& layer) {
        return std::string(layer.layerName.data()) == kValidationLayer;
    });
}

uint32_t findMemoryType(
    const vk::raii::PhysicalDevice& physicalDevice,
    uint32_t typeFilter,
    vk::MemoryPropertyFlags properties)
{
    const auto memory = physicalDevice.getMemoryProperties();
    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) &&
            (memory.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    throw std::runtime_error("No suitable memory type.");
}

void createBuffer(
    const vk::raii::Device& device,
    const vk::raii::PhysicalDevice& physicalDevice,
    vk::DeviceSize size,
    vk::BufferUsageFlags usage,
    vk::MemoryPropertyFlags properties,
    vk::raii::Buffer& buffer,
    vk::raii::DeviceMemory& memory)
{
    buffer = vk::raii::Buffer(
        device,
        vk::BufferCreateInfo({}, size, usage, vk::SharingMode::eExclusive));

    const vk::MemoryRequirements requirements = (*device).getBufferMemoryRequirements(*buffer);
    memory = vk::raii::DeviceMemory(
        device,
        vk::MemoryAllocateInfo(
            requirements.size,
            findMemoryType(physicalDevice, requirements.memoryTypeBits, properties)));

    (*device).bindBufferMemory(*buffer, *memory, 0);
}

void createImage(
    const vk::raii::Device& device,
    const vk::raii::PhysicalDevice& physicalDevice,
    vk::raii::Image& image,
    vk::raii::DeviceMemory& memory)
{
    const vk::ImageCreateInfo createInfo(
        {},
        vk::ImageType::e2D,
        vk::Format::eR8G8B8A8Unorm,
        vk::Extent3D(1, 1, 1),
        1,
        1,
        vk::SampleCountFlagBits::e1,
        vk::ImageTiling::eOptimal,
        vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled,
        vk::SharingMode::eExclusive,
        0,
        nullptr,
        vk::ImageLayout::eUndefined);

    image = vk::raii::Image(device, createInfo);

    const vk::MemoryRequirements requirements = (*device).getImageMemoryRequirements(*image);
    memory = vk::raii::DeviceMemory(
        device,
        vk::MemoryAllocateInfo(
            requirements.size,
            findMemoryType(
                physicalDevice,
                requirements.memoryTypeBits,
                vk::MemoryPropertyFlagBits::eDeviceLocal)));

    (*device).bindImageMemory(*image, *memory, 0);
}

class LifetimeDemo
{
public:
    explicit LifetimeDemo(QWidget* window)
        : m_window(window)
    {
    }

    ~LifetimeDemo()
    {
        if (!m_destroyed) {
            destroyAll();
        }
    }

    void run()
    {
        create();

        demo::log("");
        demo::log("Creation order (top -> bottom):");
        for (const char* name : m_creationOrder) {
            demo::log(std::string("  + ") + name);
        }

        demo::log("");
        demo::log("Normal destruction is the reverse of creation.");
        demo::log("Press close / wait 1 second: destroying in reverse...");
        destroyAll();
    }

    void runBadOrder()
    {
        create();

        demo::log("");
        demo::log("BAD ORDER: destroying ImageView before Framebuffer.");
        demo::log("[destroy] ImageView (but Framebuffer still references it!)");
        m_imageView = nullptr;

        demo::log("[destroy] Image (but ImageView was just destroyed!)");
        m_image = nullptr;

        demo::log("[destroy] Framebuffer (its attachment is now dangling)");
        m_framebuffer = nullptr;

        demo::log("");
        demo::log("If the validation layer catches it, you will see an error above.");
        demo::log("If not: that's the point of Vulkan -- undefined behavior is not guaranteed to be caught.");

        destroyAll();
    }

private:
    void create()
    {
        const bool useValidation = validationAvailable(m_context);

        const vk::ApplicationInfo appInfo(
            "Ch02 Lifetime", 1,
            "Vulkan Learning Notes", 1,
            VK_API_VERSION_1_0);

        std::vector<const char*> extensions = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
        };
        if (useValidation) {
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }

        const char* layers[] = { kValidationLayer };
        auto debugInfo = debugCreateInfo();

        vk::InstanceCreateInfo instanceInfo(
            {},
            &appInfo,
            useValidation ? 1u : 0u,
            useValidation ? layers : nullptr,
            static_cast<uint32_t>(extensions.size()),
            extensions.data());

        if (useValidation) {
            instanceInfo.pNext = &debugInfo;
        }

        m_instance = vk::raii::Instance(m_context, instanceInfo);
        demo::log("[create] VkInstance");

        if (useValidation) {
            m_debugMessenger = m_instance.createDebugUtilsMessengerEXT(debugInfo);
            demo::log("[create] VkDebugUtilsMessengerEXT");
        }

#ifdef _WIN32
        m_surface = m_instance.createWin32SurfaceKHR(
            vk::Win32SurfaceCreateInfoKHR(
                {},
                GetModuleHandle(nullptr),
                reinterpret_cast<HWND>(m_window->winId())));
        demo::log("[create] VkSurfaceKHR");
#else
        throw std::runtime_error("Win32 only.");
#endif

        auto devices = m_instance.enumeratePhysicalDevices();
        for (auto& candidate : devices) {
            const auto families = candidate.getQueueFamilyProperties();
            for (uint32_t i = 0; i < static_cast<uint32_t>(families.size()); ++i) {
                if ((families[i].queueFlags & vk::QueueFlagBits::eGraphics) &&
                    candidate.getSurfaceSupportKHR(i, *m_surface)) {
                    m_physicalDevice = std::move(candidate);
                    m_graphicsFamily = i;
                    break;
                }
            }
            if (m_physicalDevice != nullptr) {
                break;
            }
        }

        if (m_physicalDevice == nullptr) {
            throw std::runtime_error("No suitable GPU.");
        }
        demo::log("[create] VkPhysicalDevice (borrowed handle)");

        const float priority = 1.0f;
        const vk::DeviceQueueCreateInfo queueInfo({}, m_graphicsFamily, 1, &priority);
        const char* deviceExtensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
        const vk::PhysicalDeviceFeatures features{};

        m_device = vk::raii::Device(
            m_physicalDevice,
            vk::DeviceCreateInfo(
                {},
                1,
                &queueInfo,
                useValidation ? 1u : 0u,
                useValidation ? layers : nullptr,
                1,
                deviceExtensions,
                &features));
        demo::log("[create] VkDevice");

        m_graphicsQueue = vk::raii::Queue(m_device, m_graphicsFamily, 0);
        demo::log("[create] VkQueue (borrowed handle)");

        m_commandPool = vk::raii::CommandPool(
            m_device,
            vk::CommandPoolCreateInfo(vk::CommandPoolCreateFlagBits::eResetCommandBuffer, m_graphicsFamily));
        demo::log("[create] VkCommandPool");

        createBuffer(
            m_device, m_physicalDevice, 256,
            vk::BufferUsageFlagBits::eUniformBuffer,
            vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
            m_buffer, m_bufferMemory);
        demo::log("[create] VkBuffer + VkDeviceMemory");

        createImage(m_device, m_physicalDevice, m_image, m_imageMemory);
        demo::log("[create] VkImage + VkDeviceMemory");

        m_imageView = vk::raii::ImageView(
            m_device,
            vk::ImageViewCreateInfo(
                {},
                *m_image,
                vk::ImageViewType::e2D,
                vk::Format::eR8G8B8A8Unorm,
                {},
                { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }));
        demo::log("[create] VkImageView (depends on VkImage)");

        const vk::AttachmentDescription colorAttachment(
            {},
            vk::Format::eR8G8B8A8Unorm,
            vk::SampleCountFlagBits::e1,
            vk::AttachmentLoadOp::eClear,
            vk::AttachmentStoreOp::eStore,
            vk::AttachmentLoadOp::eDontCare,
            vk::AttachmentStoreOp::eDontCare,
            vk::ImageLayout::eUndefined,
            vk::ImageLayout::eColorAttachmentOptimal);

        const vk::AttachmentReference colorRef(0, vk::ImageLayout::eColorAttachmentOptimal);
        const vk::SubpassDescription subpass(
            {}, vk::PipelineBindPoint::eGraphics, 0, nullptr, 1, &colorRef);

        const vk::SubpassDependency dependency(
            VK_SUBPASS_EXTERNAL, 0,
            vk::PipelineStageFlagBits::eColorAttachmentOutput,
            vk::PipelineStageFlagBits::eColorAttachmentOutput,
            {}, vk::AccessFlagBits::eColorAttachmentWrite);

        m_renderPass = vk::raii::RenderPass(
            m_device,
            vk::RenderPassCreateInfo({}, 1, &colorAttachment, 1, &subpass, 1, &dependency));
        demo::log("[create] VkRenderPass");

        m_framebuffer = vk::raii::Framebuffer(
            m_device,
            vk::FramebufferCreateInfo(
                {}, *m_renderPass, 1, &*m_imageView, 1, 1, 1));
        demo::log("[create] VkFramebuffer (depends on RenderPass + ImageView)");

        const vk::DescriptorSetLayoutBinding binding(
            0, vk::DescriptorType::eUniformBuffer, 1, vk::ShaderStageFlagBits::eVertex, nullptr);

        m_descriptorSetLayout = vk::raii::DescriptorSetLayout(
            m_device,
            vk::DescriptorSetLayoutCreateInfo({}, 1, &binding));
        demo::log("[create] VkDescriptorSetLayout");

        m_pipelineLayout = vk::raii::PipelineLayout(
            m_device,
            vk::PipelineLayoutCreateInfo({}, 1, &*m_descriptorSetLayout, 0, nullptr));
        demo::log("[create] VkPipelineLayout (depends on DescriptorSetLayout)");

        const auto vertCode = demo::readFile(demo::shaderPath("lifetime.vert.spv"));
        const auto fragCode = demo::readFile(demo::shaderPath("lifetime.frag.spv"));

        m_vertModule = vk::raii::ShaderModule(
            m_device,
            vk::ShaderModuleCreateInfo({}, vertCode.size(), reinterpret_cast<const uint32_t*>(vertCode.data())));
        m_fragModule = vk::raii::ShaderModule(
            m_device,
            vk::ShaderModuleCreateInfo({}, fragCode.size(), reinterpret_cast<const uint32_t*>(fragCode.data())));
        demo::log("[create] VkShaderModule x2");

        const vk::PipelineShaderStageCreateInfo stages[] = {
            { {}, vk::ShaderStageFlagBits::eVertex, *m_vertModule, "main" },
            { {}, vk::ShaderStageFlagBits::eFragment, *m_fragModule, "main" },
        };

        const vk::PipelineVertexInputStateCreateInfo vertexInput;
        const vk::PipelineInputAssemblyStateCreateInfo inputAssembly(
            {}, vk::PrimitiveTopology::eTriangleList, VK_FALSE);

        const vk::Viewport viewport(0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f);
        const vk::Rect2D scissor({ 0, 0 }, { 1, 1 });
        const vk::PipelineViewportStateCreateInfo viewportState({}, 1, &viewport, 1, &scissor);

        const vk::PipelineRasterizationStateCreateInfo rasterizer(
            {}, VK_FALSE, VK_FALSE, vk::PolygonMode::eFill, vk::CullModeFlagBits::eNone,
            vk::FrontFace::eCounterClockwise, VK_FALSE, 0.0f, 0.0f, 0.0f, 1.0f);

        const vk::PipelineMultisampleStateCreateInfo multisampling(
            {}, vk::SampleCountFlagBits::e1, VK_FALSE, 1.0f, nullptr, VK_FALSE, VK_FALSE);

        const vk::PipelineColorBlendAttachmentState blendAttachment(
            VK_FALSE, vk::BlendFactor::eZero, vk::BlendFactor::eOne, vk::BlendOp::eAdd,
            vk::BlendFactor::eZero, vk::BlendFactor::eOne, vk::BlendOp::eAdd,
            vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);

        const vk::PipelineColorBlendStateCreateInfo colorBlending(
            {}, VK_FALSE, vk::LogicOp::eCopy, 1, &blendAttachment, { 0, 0, 0, 0 });

        m_pipeline = vk::raii::Pipeline(
            m_device,
            nullptr,
            vk::GraphicsPipelineCreateInfo(
                {}, stages, &vertexInput, &inputAssembly, nullptr, &viewportState,
                &rasterizer, &multisampling, nullptr, &colorBlending, nullptr,
                *m_pipelineLayout, *m_renderPass, 0, nullptr, -1));
        demo::log("[create] VkPipeline (depends on RenderPass + PipelineLayout + ShaderModule)");

        m_semaphore = vk::raii::Semaphore(m_device, vk::SemaphoreCreateInfo{});
        m_fence = vk::raii::Fence(m_device, vk::FenceCreateInfo(vk::FenceCreateFlagBits::eSignaled));
        demo::log("[create] VkSemaphore + VkFence");
    }

    void destroyAll()
    {
        if (m_destroyed) {
            return;
        }

        auto drop = [](auto& object, const char* name) {
            if (object != nullptr) {
                demo::log(std::string("[destroy] ") + name);
                object = nullptr;
            }
        };

        // 严格逆序：先销毁“依赖别人”的对象，再销毁“被依赖”的对象。
        drop(m_fence, "VkFence");
        drop(m_semaphore, "VkSemaphore");
        drop(m_pipeline, "VkPipeline");
        drop(m_fragModule, "VkShaderModule (frag)");
        drop(m_vertModule, "VkShaderModule (vert)");
        drop(m_pipelineLayout, "VkPipelineLayout");
        drop(m_descriptorSetLayout, "VkDescriptorSetLayout");
        drop(m_framebuffer, "VkFramebuffer");
        drop(m_renderPass, "VkRenderPass");
        drop(m_imageView, "VkImageView");
        drop(m_image, "VkImage");
        drop(m_imageMemory, "VkDeviceMemory (image)");
        drop(m_buffer, "VkBuffer");
        drop(m_bufferMemory, "VkDeviceMemory (buffer)");
        drop(m_commandPool, "VkCommandPool");
        drop(m_graphicsQueue, "VkQueue (borrowed)");
        drop(m_device, "VkDevice");
        drop(m_physicalDevice, "VkPhysicalDevice (borrowed)");
        drop(m_surface, "VkSurfaceKHR");
        drop(m_debugMessenger, "VkDebugUtilsMessengerEXT");
        drop(m_instance, "VkInstance");

        m_destroyed = true;
    }

    QWidget* m_window = nullptr;
    bool m_destroyed = false;

    vk::raii::Context m_context;

    vk::raii::Instance m_instance{ nullptr };
    vk::raii::DebugUtilsMessengerEXT m_debugMessenger{ nullptr };
    vk::raii::SurfaceKHR m_surface{ nullptr };
    vk::raii::PhysicalDevice m_physicalDevice{ nullptr };
    vk::raii::Device m_device{ nullptr };
    vk::raii::Queue m_graphicsQueue{ nullptr };

    uint32_t m_graphicsFamily = 0;

    vk::raii::CommandPool m_commandPool{ nullptr };
    vk::raii::Buffer m_buffer{ nullptr };
    vk::raii::DeviceMemory m_bufferMemory{ nullptr };
    vk::raii::Image m_image{ nullptr };
    vk::raii::DeviceMemory m_imageMemory{ nullptr };
    vk::raii::ImageView m_imageView{ nullptr };

    vk::raii::RenderPass m_renderPass{ nullptr };
    vk::raii::Framebuffer m_framebuffer{ nullptr };
    vk::raii::DescriptorSetLayout m_descriptorSetLayout{ nullptr };
    vk::raii::PipelineLayout m_pipelineLayout{ nullptr };
    vk::raii::ShaderModule m_vertModule{ nullptr };
    vk::raii::ShaderModule m_fragModule{ nullptr };
    vk::raii::Pipeline m_pipeline{ nullptr };

    vk::raii::Semaphore m_semaphore{ nullptr };
    vk::raii::Fence m_fence{ nullptr };

    const std::vector<const char*> m_creationOrder = {
        "VkInstance",
        "VkDebugUtilsMessengerEXT",
        "VkSurfaceKHR",
        "VkPhysicalDevice",
        "VkDevice",
        "VkQueue",
        "VkCommandPool",
        "VkBuffer + VkDeviceMemory",
        "VkImage + VkDeviceMemory",
        "VkImageView",
        "VkRenderPass",
        "VkFramebuffer",
        "VkDescriptorSetLayout",
        "VkPipelineLayout",
        "VkShaderModule x2",
        "VkPipeline",
        "VkSemaphore",
        "VkFence",
    };
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch02");

    QWidget window;
    window.setWindowTitle("Ch02 - Resource Lifetime (see console)");
    window.resize(520, 220);

    auto* layout = new QVBoxLayout(&window);
    auto* label = new QLabel(
        "This demo does not render.\n\n"
        "It builds a real Vulkan object chain, prints the creation order,\n"
        "then destroys it in reverse (or in a deliberately wrong order).\n\n"
        "Watch the terminal for [create] / [destroy] / [validation].",
        &window);
    label->setAlignment(Qt::AlignCenter);
    layout->addWidget(label);

    window.show();

    QTimer::singleShot(300, [&window]() {
        try {
            LifetimeDemo demo(&window);
            if (QCoreApplication::arguments().contains("--bad-order")) {
                demo.runBadOrder();
            } else {
                demo.run();
            }
        } catch (const std::exception& e) {
            demo::logError(std::string("[fatal] ") + e.what());
        }
        QApplication::quit();
    });

    return app.exec();
}
