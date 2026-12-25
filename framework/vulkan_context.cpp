#include "vulkan_context.h"

#include "common/demo_log.h"
#include "common/demo_util.h"

#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#endif

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>

namespace {

const char* severityName(vk::DebugUtilsMessageSeverityFlagBitsEXT severity)
{
    switch (severity) {
    case vk::DebugUtilsMessageSeverityFlagBitsEXT::eVerbose: return "verbose";
    case vk::DebugUtilsMessageSeverityFlagBitsEXT::eInfo:    return "info";
    case vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning: return "warning";
    case vk::DebugUtilsMessageSeverityFlagBitsEXT::eError:   return "error";
    default:                                                 return "unknown";
    }
}

} // namespace

VulkanContext::VulkanContext(QWidget* window, std::string appName, bool enableDepth, bool enableTexture)
    : m_window(window)
    , m_appName(std::move(appName))
    , m_enableDepth(enableDepth)
    , m_enableTexture(enableTexture)
{
}

VulkanContext::~VulkanContext()
{
    // RAII 会按成员声明的逆序销毁；这里只需要确保 GPU 不再使用这些资源。
    if (m_device != nullptr) {
        try {
            m_device.waitIdle();
        } catch (const std::exception& e) {
            demo::logError(std::string("[cleanup] waitIdle failed: ") + e.what());
        }

        // Buffer 和 DeviceMemory 的“创建顺序”与“销毁顺序”相反：
        // 创建时必须先有 Buffer 才能查 MemoryRequirements，销毁时必须先销毁 Buffer
        // 再 FreeMemory。单靠成员声明顺序无法同时满足两者，所以这里显式收尾。
        m_commandBuffers.clear();
        m_descriptorSets.clear();
        m_uniformBuffers.clear();
        m_uniformBuffersMemory.clear();
        m_indexBuffer = nullptr;
        m_indexBufferMemory = nullptr;
        m_vertexBuffer = nullptr;
        m_vertexBufferMemory = nullptr;
    }
}

bool VulkanContext::initialize()
{
    try {
        if (m_enableValidation && !checkValidationLayerSupport()) {
            demo::logError("[warn] VK_LAYER_KHRONOS_validation not found; validation disabled.");
            demo::logError("       Set VK_LAYER_PATH to <VulkanSDK>/Bin to enable it.");
            m_enableValidation = false;
        }

        createInstance();
        setupDebugMessenger();
        createSurface();
        pickPhysicalDevice();
        createLogicalDevice();
        createSwapchain();
        createImageViews();
        if (m_enableDepth) {
            createDepthResources();
        }
        createRenderPass();
        createDescriptorSetLayout();
        createGraphicsPipeline();
        createFramebuffers();
        createCommandPool();
        createVertexBuffer();
        createIndexBuffer();
        createUniformBuffers();
        if (m_enableTexture) {
            createTexture();
        }
        createDescriptorPool();
        createDescriptorSets();
        createCommandBuffers();
        createSyncObjects();

        demo::log("");
        demo::log("[init] done: swapchain " +
                  std::to_string(m_swapchainExtent.width) + "x" +
                  std::to_string(m_swapchainExtent.height) +
                  ", images=" + std::to_string(m_swapchainImages.size()) +
                  ", format=" + vk::to_string(m_swapchainFormat));
        return true;
    } catch (const vk::SystemError& e) {
        demo::logError(std::string("[init] Vulkan error: ") + e.what());
        return false;
    } catch (const std::exception& e) {
        demo::logError(std::string("[init] error: ") + e.what());
        return false;
    }
}

// ---------------------------------------------------------------------------
// Instance / debug
// ---------------------------------------------------------------------------

const std::vector<const char*>& VulkanContext::validationLayers()
{
    static const std::vector<const char*> layers{ "VK_LAYER_KHRONOS_validation" };
    return layers;
}

bool VulkanContext::checkValidationLayerSupport() const
{
    const auto availableLayers = m_context.enumerateInstanceLayerProperties();

    std::set<std::string> required;
    for (const char* name : validationLayers()) {
        required.emplace(name);
    }

    for (const auto& layer : availableLayers) {
        required.erase(layer.layerName.data());
    }

    return required.empty();
}

vk::DebugUtilsMessengerCreateInfoEXT VulkanContext::populateDebugMessengerCreateInfo()
{
    constexpr vk::DebugUtilsMessageSeverityFlagsEXT severityFlags(
        vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
        vk::DebugUtilsMessageSeverityFlagBitsEXT::eError);

    constexpr vk::DebugUtilsMessageTypeFlagsEXT typeFlags(
        vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
        vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance |
        vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation);

    return { {}, severityFlags, typeFlags, &debugCallback };
}

VKAPI_ATTR vk::Bool32 VKAPI_CALL VulkanContext::debugCallback(
    vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
    vk::DebugUtilsMessageTypeFlagsEXT types,
    const vk::DebugUtilsMessengerCallbackDataEXT* callbackData,
    void* userData)
{
    (void)types;
    (void)userData;

    std::cerr << "[validation/" << severityName(severity) << "] "
              << callbackData->pMessage << std::endl;

    return VK_FALSE;
}

void VulkanContext::createInstance()
{
    vk::ApplicationInfo appInfo(
        m_appName.c_str(), 1,
        "Vulkan Learning Notes", 1,
        VK_API_VERSION_1_0);

    std::vector<const char*> extensions = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
    };

    if (m_enableValidation) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    uint32_t layerCount = 0;
    const char* const* layerNames = nullptr;
    if (m_enableValidation) {
        layerCount = static_cast<uint32_t>(validationLayers().size());
        layerNames = validationLayers().data();
    }

    vk::InstanceCreateInfo createInfo(
        {},
        &appInfo,
        layerCount,
        layerNames,
        static_cast<uint32_t>(extensions.size()),
        extensions.data());

    const auto debugCreateInfo = populateDebugMessengerCreateInfo();
    if (m_enableValidation) {
        // 让实例创建过程本身也能被校验层捕获；否则 vkCreateInstance 的错误会静默。
        createInfo.pNext = &debugCreateInfo;
    }

    m_instance = vk::raii::Instance(m_context, createInfo);

    if (m_trace) {
        demo::logStep(1, "VkInstance created (extensions=" + std::to_string(extensions.size()) +
                             ", validation=" + std::string(m_enableValidation ? "on" : "off") + ")");
    }
}

void VulkanContext::setupDebugMessenger()
{
    if (!m_enableValidation) {
        return;
    }

    const auto createInfo = populateDebugMessengerCreateInfo();
    m_debugMessenger = m_instance.createDebugUtilsMessengerEXT(createInfo);
}

void VulkanContext::createSurface()
{
#ifdef _WIN32
    vk::Win32SurfaceCreateInfoKHR createInfo(
        {},
        GetModuleHandle(nullptr),
        reinterpret_cast<HWND>(m_window->winId()));

    m_surface = m_instance.createWin32SurfaceKHR(createInfo);
    if (m_trace) {
        demo::logStep(2, "VkSurfaceKHR created from QWidget::winId()");
    }
#else
    throw std::runtime_error("Only Win32 surface is implemented in these demos.");
#endif
}

// ---------------------------------------------------------------------------
// Physical device / logical device
// ---------------------------------------------------------------------------

QueueFamilyIndices VulkanContext::findQueueFamilies(const vk::raii::PhysicalDevice& device) const
{
    QueueFamilyIndices indices;

    const auto families = device.getQueueFamilyProperties();
    for (uint32_t i = 0; i < static_cast<uint32_t>(families.size()); ++i) {
        if (families[i].queueFlags & vk::QueueFlagBits::eGraphics) {
            indices.graphics = i;
        }

        if (device.getSurfaceSupportKHR(i, *m_surface)) {
            indices.present = i;
        }

        if (indices.complete()) {
            break;
        }
    }

    return indices;
}

bool VulkanContext::checkDeviceExtensionSupport(const vk::raii::PhysicalDevice& device) const
{
    const auto available = device.enumerateDeviceExtensionProperties();

    std::set<std::string> required{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    for (const auto& ext : available) {
        required.erase(ext.extensionName.data());
    }

    return required.empty();
}

SwapchainSupportDetails VulkanContext::querySwapchainSupport(const vk::raii::PhysicalDevice& device) const
{
    SwapchainSupportDetails details;
    details.capabilities = device.getSurfaceCapabilitiesKHR(*m_surface);
    details.formats = device.getSurfaceFormatsKHR(*m_surface);
    details.presentModes = device.getSurfacePresentModesKHR(*m_surface);
    return details;
}

bool VulkanContext::isDeviceSuitable(const vk::raii::PhysicalDevice& device) const
{
    const QueueFamilyIndices indices = findQueueFamilies(device);
    if (!indices.complete()) {
        return false;
    }

    if (!checkDeviceExtensionSupport(device)) {
        return false;
    }

    const SwapchainSupportDetails support = querySwapchainSupport(device);
    return !support.formats.empty() && !support.presentModes.empty();
}

void VulkanContext::pickPhysicalDevice()
{
    auto devices = m_instance.enumeratePhysicalDevices();
    if (devices.empty()) {
        throw std::runtime_error("No Vulkan-capable GPU found.");
    }

    for (auto& device : devices) {
        if (isDeviceSuitable(device)) {
            m_physicalDevice = std::move(device);
            break;
        }
    }

    if (m_physicalDevice == nullptr) {
        throw std::runtime_error("No suitable GPU found (graphics+present+swapchain required).");
    }

    const auto props = m_physicalDevice.getProperties();
    demo::log(std::string("[gpu] ") + props.deviceName.data() +
              " (" + vk::to_string(props.deviceType) + ")");
    if (m_trace) {
        demo::logStep(3, "VkPhysicalDevice selected");
    }
}

void VulkanContext::createLogicalDevice()
{
    m_queueFamilies = findQueueFamilies(m_physicalDevice);
    if (!m_queueFamilies.complete()) {
        throw std::runtime_error("Queue families incomplete.");
    }

    const std::set<uint32_t> uniqueFamilies = {
        m_queueFamilies.graphics.value(),
        m_queueFamilies.present.value(),
    };

    float priority = 1.0f;
    std::vector<vk::DeviceQueueCreateInfo> queueCreateInfos;
    for (uint32_t family : uniqueFamilies) {
        queueCreateInfos.push_back({ {}, family, 1, &priority });
    }

    const std::vector<const char*> deviceExtensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    };

    vk::PhysicalDeviceFeatures features{};

    uint32_t layerCount = 0;
    const char* const* layerNames = nullptr;
    if (m_enableValidation) {
        layerCount = static_cast<uint32_t>(validationLayers().size());
        layerNames = validationLayers().data();
    }

    vk::DeviceCreateInfo createInfo(
        {},
        static_cast<uint32_t>(queueCreateInfos.size()),
        queueCreateInfos.data(),
        layerCount,
        layerNames,
        static_cast<uint32_t>(deviceExtensions.size()),
        deviceExtensions.data(),
        &features);

    m_device = vk::raii::Device(m_physicalDevice, createInfo);
    m_graphicsQueue = vk::raii::Queue(m_device, m_queueFamilies.graphics.value(), 0);
    m_presentQueue = vk::raii::Queue(m_device, m_queueFamilies.present.value(), 0);

    if (m_trace) {
        demo::logStep(4, "VkDevice + queues (graphics family=" +
                             std::to_string(m_queueFamilies.graphics.value()) +
                             ", present family=" +
                             std::to_string(m_queueFamilies.present.value()) + ")");
    }
}

// ---------------------------------------------------------------------------
// Swapchain
// ---------------------------------------------------------------------------

vk::SurfaceFormatKHR VulkanContext::chooseSwapSurfaceFormat(
    const std::vector<vk::SurfaceFormatKHR>& formats) const
{
    for (const auto& format : formats) {
        if (format.format == vk::Format::eB8G8R8A8Srgb &&
            format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
            return format;
        }
    }

    for (const auto& format : formats) {
        if (format.format == vk::Format::eR8G8B8A8Srgb &&
            format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
            return format;
        }
    }

    return formats.front();
}

vk::PresentModeKHR VulkanContext::chooseSwapPresentMode(
    const std::vector<vk::PresentModeKHR>& modes) const
{
    if (m_requestedPresentMode.has_value()) {
        for (vk::PresentModeKHR mode : modes) {
            if (mode == m_requestedPresentMode.value()) {
                return mode;
            }
        }
        demo::logError("[swapchain] requested present mode not supported; fallback.");
    }

    for (vk::PresentModeKHR mode : modes) {
        if (mode == vk::PresentModeKHR::eMailbox) {
            return mode;
        }
    }
    return vk::PresentModeKHR::eFifo;
}

vk::Extent2D VulkanContext::chooseSwapExtent(const vk::SurfaceCapabilitiesKHR& capabilities) const
{
    if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
        return capabilities.currentExtent;
    }

    const double dpr = m_window->devicePixelRatioF();
    const uint32_t width = static_cast<uint32_t>(std::lround(m_window->width() * dpr));
    const uint32_t height = static_cast<uint32_t>(std::lround(m_window->height() * dpr));

    return {
        std::clamp(width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width),
        std::clamp(height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height),
    };
}

vk::CompositeAlphaFlagBitsKHR VulkanContext::chooseCompositeAlpha(
    const vk::SurfaceCapabilitiesKHR& capabilities) const
{
    if (capabilities.supportedCompositeAlpha & vk::CompositeAlphaFlagBitsKHR::eOpaque) {
        return vk::CompositeAlphaFlagBitsKHR::eOpaque;
    }
    if (capabilities.supportedCompositeAlpha & vk::CompositeAlphaFlagBitsKHR::ePreMultiplied) {
        return vk::CompositeAlphaFlagBitsKHR::ePreMultiplied;
    }
    if (capabilities.supportedCompositeAlpha & vk::CompositeAlphaFlagBitsKHR::ePostMultiplied) {
        return vk::CompositeAlphaFlagBitsKHR::ePostMultiplied;
    }
    return vk::CompositeAlphaFlagBitsKHR::eInherit;
}

void VulkanContext::createSwapchain()
{
    const SwapchainSupportDetails support = querySwapchainSupport(m_physicalDevice);
    if (support.formats.empty() || support.presentModes.empty()) {
        throw std::runtime_error("Surface has no formats or present modes.");
    }

    const vk::SurfaceFormatKHR surfaceFormat = chooseSwapSurfaceFormat(support.formats);
    const vk::PresentModeKHR presentMode = chooseSwapPresentMode(support.presentModes);
    const vk::Extent2D extent = chooseSwapExtent(support.capabilities);

    uint32_t imageCount = support.capabilities.minImageCount + 1;
    if (support.capabilities.maxImageCount > 0 && imageCount > support.capabilities.maxImageCount) {
        imageCount = support.capabilities.maxImageCount;
    }

    uint32_t queueFamilyIndices[] = {
        m_queueFamilies.graphics.value(),
        m_queueFamilies.present.value(),
    };

    vk::SwapchainCreateInfoKHR createInfo(
        {},
        *m_surface,
        imageCount,
        surfaceFormat.format,
        surfaceFormat.colorSpace,
        extent,
        1,
        vk::ImageUsageFlagBits::eColorAttachment,
        vk::SharingMode::eExclusive,
        0,
        nullptr,
        support.capabilities.currentTransform,
        chooseCompositeAlpha(support.capabilities),
        presentMode,
        VK_TRUE,
        (m_swapchain != nullptr) ? *m_swapchain : vk::SwapchainKHR{});

    if (m_queueFamilies.graphics != m_queueFamilies.present) {
        createInfo.imageSharingMode = vk::SharingMode::eConcurrent;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices = queueFamilyIndices;
    }

    m_swapchain = vk::raii::SwapchainKHR(m_device, createInfo);
    m_swapchainImages = m_swapchain.getImages();
    m_swapchainFormat = surfaceFormat.format;
    m_swapchainExtent = extent;
    m_presentMode = presentMode;

    if (m_trace) {
        demo::logStep(5, "VkSwapchainKHR created: " +
                             std::to_string(extent.width) + "x" + std::to_string(extent.height) +
                             ", images=" + std::to_string(m_swapchainImages.size()) +
                             ", presentMode=" + vk::to_string(presentMode));
    }
}

void VulkanContext::createImageViews()
{
    m_swapchainImageViews.clear();
    m_swapchainImageViews.reserve(m_swapchainImages.size());

    for (const vk::Image image : m_swapchainImages) {
        vk::ImageViewCreateInfo createInfo(
            {},
            image,
            vk::ImageViewType::e2D,
            m_swapchainFormat,
            {},
            { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 });

        m_swapchainImageViews.emplace_back(m_device, createInfo);
    }

    if (m_trace) {
        demo::logStep(6, "ImageViews created for " +
                             std::to_string(m_swapchainImageViews.size()) + " swapchain images");
    }
}

// ---------------------------------------------------------------------------
// Render pass / pipeline
// ---------------------------------------------------------------------------

void VulkanContext::createDepthResources()
{
    const vk::Format depthFormat = vk::Format::eD32Sfloat;

    const vk::ImageCreateInfo imageInfo(
        {},
        vk::ImageType::e2D,
        depthFormat,
        vk::Extent3D(m_swapchainExtent.width, m_swapchainExtent.height, 1),
        1,
        1,
        vk::SampleCountFlagBits::e1,
        vk::ImageTiling::eOptimal,
        vk::ImageUsageFlagBits::eDepthStencilAttachment,
        vk::SharingMode::eExclusive,
        0,
        nullptr,
        vk::ImageLayout::eUndefined);

    m_depthImage = vk::raii::Image(m_device, imageInfo);

    const auto requirements = (*m_device).getImageMemoryRequirements(*m_depthImage);
    const vk::MemoryAllocateInfo allocInfo(
        requirements.size,
        findMemoryType(
            requirements.memoryTypeBits,
            vk::MemoryPropertyFlagBits::eDeviceLocal));

    m_depthMemory = vk::raii::DeviceMemory(m_device, allocInfo);
    (*m_device).bindImageMemory(*m_depthImage, *m_depthMemory, 0);

    m_depthView = vk::raii::ImageView(
        m_device,
        vk::ImageViewCreateInfo(
            {},
            *m_depthImage,
            vk::ImageViewType::e2D,
            depthFormat,
            {},
            { vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1 }));
}

void VulkanContext::createRenderPass()
{
    const vk::AttachmentDescription colorAttachment(
        {},
        m_swapchainFormat,
        vk::SampleCountFlagBits::e1,
        vk::AttachmentLoadOp::eClear,
        vk::AttachmentStoreOp::eStore,
        vk::AttachmentLoadOp::eDontCare,
        vk::AttachmentStoreOp::eDontCare,
        vk::ImageLayout::eUndefined,
        vk::ImageLayout::ePresentSrcKHR);

    const vk::AttachmentDescription depthAttachment(
        {},
        vk::Format::eD32Sfloat,
        vk::SampleCountFlagBits::e1,
        vk::AttachmentLoadOp::eClear,
        vk::AttachmentStoreOp::eDontCare,
        vk::AttachmentLoadOp::eDontCare,
        vk::AttachmentStoreOp::eDontCare,
        vk::ImageLayout::eUndefined,
        vk::ImageLayout::eDepthStencilAttachmentOptimal);

    const vk::AttachmentReference colorAttachmentRef(0, vk::ImageLayout::eColorAttachmentOptimal);
    const vk::AttachmentReference depthAttachmentRef(1, vk::ImageLayout::eDepthStencilAttachmentOptimal);

    const vk::SubpassDescription subpass(
        {},
        vk::PipelineBindPoint::eGraphics,
        0,
        nullptr,
        1,
        &colorAttachmentRef,
        nullptr,
        m_enableDepth ? &depthAttachmentRef : nullptr);

    const vk::PipelineStageFlags stages =
        vk::PipelineStageFlagBits::eColorAttachmentOutput |
        (m_enableDepth ? vk::PipelineStageFlagBits::eEarlyFragmentTests
                       : vk::PipelineStageFlags{});

    const vk::AccessFlags accesses =
        vk::AccessFlagBits::eColorAttachmentWrite |
        (m_enableDepth ? vk::AccessFlagBits::eDepthStencilAttachmentWrite
                       : vk::AccessFlags{});

    const vk::SubpassDependency dependency(
        VK_SUBPASS_EXTERNAL,
        0,
        stages,
        stages,
        {},
        accesses);

    const std::array<vk::AttachmentDescription, 2> attachments = {
        colorAttachment,
        depthAttachment,
    };

    m_renderPass = vk::raii::RenderPass(
        m_device,
        vk::RenderPassCreateInfo(
            {},
            m_enableDepth ? 2u : 1u,
            attachments.data(),
            1,
            &subpass,
            1,
            &dependency));

    if (m_trace) {
        demo::logStep(7, std::string("VkRenderPass created (depth=") +
                             (m_enableDepth ? "on" : "off") +
                             ", initial=UNDEFINED, final=PRESENT_SRC_KHR)");
    }
}

void VulkanContext::createDescriptorSetLayout()
{
    const vk::DescriptorSetLayoutBinding uboBinding(
        0,
        vk::DescriptorType::eUniformBuffer,
        1,
        vk::ShaderStageFlagBits::eVertex,
        nullptr);

    std::array<vk::DescriptorSetLayoutBinding, 2> bindings = {
        uboBinding,
        vk::DescriptorSetLayoutBinding(
            1,
            vk::DescriptorType::eCombinedImageSampler,
            1,
            vk::ShaderStageFlagBits::eFragment,
            nullptr),
    };

    m_descriptorSetLayout = vk::raii::DescriptorSetLayout(
        m_device,
        vk::DescriptorSetLayoutCreateInfo(
            {},
            m_enableTexture ? 2u : 1u,
            bindings.data()));

    if (m_trace) {
        demo::logStep(8, std::string("VkDescriptorSetLayout created (UBO") +
                             (m_enableTexture ? " + texture" : "") + ")");
    }
}

vk::raii::ShaderModule VulkanContext::createShaderModule(const std::vector<char>& code)
{
    const vk::ShaderModuleCreateInfo createInfo(
        {},
        code.size(),
        reinterpret_cast<const uint32_t*>(code.data()));

    return vk::raii::ShaderModule(m_device, createInfo);
}

void VulkanContext::createGraphicsPipeline()
{
    const auto vertCode = demo::readFile(demo::shaderPath(
        m_enableTexture ? "texture.vert.spv" : "triangle.vert.spv"));
    const auto fragCode = demo::readFile(demo::shaderPath(
        m_enableTexture ? "texture.frag.spv" : "triangle.frag.spv"));

    const vk::raii::ShaderModule vertModule = createShaderModule(vertCode);
    const vk::raii::ShaderModule fragModule = createShaderModule(fragCode);

    const vk::PipelineShaderStageCreateInfo vertStage(
        {}, vk::ShaderStageFlagBits::eVertex, *vertModule, "main");
    const vk::PipelineShaderStageCreateInfo fragStage(
        {}, vk::ShaderStageFlagBits::eFragment, *fragModule, "main");

    const std::array<vk::PipelineShaderStageCreateInfo, 2> shaderStages = { vertStage, fragStage };

    const vk::VertexInputBindingDescription binding = Vertex::bindingDescription();
    const auto attributes = Vertex::attributeDescriptions();

    const vk::PipelineVertexInputStateCreateInfo vertexInputInfo(
        {},
        1,
        &binding,
        static_cast<uint32_t>(attributes.size()),
        attributes.data());

    const vk::PipelineInputAssemblyStateCreateInfo inputAssembly(
        {},
        vk::PrimitiveTopology::eTriangleList,
        VK_FALSE);

    const vk::PipelineViewportStateCreateInfo viewportState(
        {},
        1,
        nullptr,
        1,
        nullptr);

    const vk::PipelineRasterizationStateCreateInfo rasterizer(
        {},
        VK_FALSE,
        VK_FALSE,
        vk::PolygonMode::eFill,
        vk::CullModeFlagBits::eNone,
        vk::FrontFace::eCounterClockwise,
        VK_FALSE,
        0.0f,
        0.0f,
        0.0f,
        1.0f);

    const vk::PipelineMultisampleStateCreateInfo multisampling(
        {},
        vk::SampleCountFlagBits::e1,
        VK_FALSE,
        1.0f,
        nullptr,
        VK_FALSE,
        VK_FALSE);

    const vk::PipelineColorBlendAttachmentState colorBlendAttachment(
        VK_FALSE,
        vk::BlendFactor::eZero,
        vk::BlendFactor::eOne,
        vk::BlendOp::eAdd,
        vk::BlendFactor::eZero,
        vk::BlendFactor::eOne,
        vk::BlendOp::eAdd,
        vk::ColorComponentFlagBits::eR |
            vk::ColorComponentFlagBits::eG |
            vk::ColorComponentFlagBits::eB |
            vk::ColorComponentFlagBits::eA);

    const vk::PipelineColorBlendStateCreateInfo colorBlending(
        {},
        VK_FALSE,
        vk::LogicOp::eCopy,
        1,
        &colorBlendAttachment,
        { 0.0f, 0.0f, 0.0f, 0.0f });

    const std::array<vk::DynamicState, 2> dynamicStates = {
        vk::DynamicState::eViewport,
        vk::DynamicState::eScissor,
    };

    const vk::PipelineDynamicStateCreateInfo dynamicState(
        {},
        static_cast<uint32_t>(dynamicStates.size()),
        dynamicStates.data());

    // PipelineLayout 只依赖 DescriptorSetLayout，不依赖交换链；首次创建后可以复用。
    if (m_pipelineLayout == nullptr) {
        const vk::PipelineLayoutCreateInfo pipelineLayoutInfo(
            {},
            1,
            &*m_descriptorSetLayout,
            0,
            nullptr);

        m_pipelineLayout = vk::raii::PipelineLayout(m_device, pipelineLayoutInfo);
    }

    const vk::PipelineDepthStencilStateCreateInfo depthState(
        {},
        VK_TRUE,
        VK_TRUE,
        vk::CompareOp::eLess,
        VK_FALSE,
        VK_FALSE,
        {},
        {},
        0.0f,
        1.0f);

    const vk::GraphicsPipelineCreateInfo pipelineInfo(
        {},
        shaderStages,
        &vertexInputInfo,
        &inputAssembly,
        nullptr,
        &viewportState,
        &rasterizer,
        &multisampling,
        m_enableDepth ? &depthState : nullptr,
        &colorBlending,
        &dynamicState,
        *m_pipelineLayout,
        *m_renderPass,
        0,
        nullptr,
        -1);

    m_graphicsPipeline = vk::raii::Pipeline(m_device, nullptr, pipelineInfo);
    ++m_pipelineRebuildCount;

    if (m_trace) {
        demo::logStep(9, "PipelineLayout ready + VkGraphicsPipeline created (dynamic viewport/scissor)");
    }
}

void VulkanContext::createFramebuffers()
{
    m_swapchainFramebuffers.clear();
    m_swapchainFramebuffers.reserve(m_swapchainImageViews.size());

    for (const auto& view : m_swapchainImageViews) {
        std::array<vk::ImageView, 2> attachments = { *view, nullptr };
        uint32_t attachmentCount = 1;
        if (m_enableDepth) {
            attachments[1] = *m_depthView;
            attachmentCount = 2;
        }

        const vk::FramebufferCreateInfo createInfo(
            {},
            *m_renderPass,
            attachmentCount,
            attachments.data(),
            m_swapchainExtent.width,
            m_swapchainExtent.height,
            1);

        m_swapchainFramebuffers.emplace_back(m_device, createInfo);
    }

    if (m_trace) {
        demo::logStep(10, "Framebuffers created: " +
                              std::to_string(m_swapchainFramebuffers.size()));
    }
}

// ---------------------------------------------------------------------------
// Buffers / descriptors
// ---------------------------------------------------------------------------

uint32_t VulkanContext::findMemoryType(uint32_t typeFilter, vk::MemoryPropertyFlags properties) const
{
    const auto memProperties = m_physicalDevice.getMemoryProperties();

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    throw std::runtime_error("No suitable memory type.");
}

void VulkanContext::createBuffer(
    vk::DeviceSize size,
    vk::BufferUsageFlags usage,
    vk::MemoryPropertyFlags properties,
    vk::raii::Buffer& buffer,
    vk::raii::DeviceMemory& memory)
{
    const vk::BufferCreateInfo bufferInfo({}, size, usage, vk::SharingMode::eExclusive);
    buffer = vk::raii::Buffer(m_device, bufferInfo);

    const vk::MemoryRequirements requirements = (*m_device).getBufferMemoryRequirements(*buffer);
    const vk::MemoryAllocateInfo allocInfo(
        requirements.size,
        findMemoryType(requirements.memoryTypeBits, properties));

    memory = vk::raii::DeviceMemory(m_device, allocInfo);
    (*m_device).bindBufferMemory(*buffer, *memory, 0);
}

void VulkanContext::copyBuffer(vk::raii::Buffer& src, vk::raii::Buffer& dst, vk::DeviceSize size)
{
    const vk::CommandBufferAllocateInfo allocInfo(
        *m_commandPool,
        vk::CommandBufferLevel::ePrimary,
        1);

    auto commandBuffers = m_device.allocateCommandBuffers(allocInfo);
    vk::raii::CommandBuffer commandBuffer = std::move(commandBuffers.front());

    commandBuffer.begin(vk::CommandBufferBeginInfo(vk::CommandBufferUsageFlagBits::eOneTimeSubmit));
    commandBuffer.copyBuffer(*src, *dst, vk::BufferCopy(0, 0, size));
    commandBuffer.end();

    vk::SubmitInfo submitInfo;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &*commandBuffer;

    m_graphicsQueue.submit(submitInfo, nullptr);
    m_device.waitIdle();
}

void VulkanContext::createVertexBuffer()
{
    std::vector<Vertex> vertices;
    if (m_enableDepth) {
        // 前面的小三角形先画，后面的大三角形后画：
        // 开深度测试时，大三角形不会盖住小三角形；关掉时会被盖住。
        vertices = {
            { { 0.0f, -0.35f, 0.0f }, { 1.0f, 0.85f, 0.2f } },
            { { 0.35f, 0.35f, 0.0f }, { 0.2f, 1.0f, 0.9f } },
            { { -0.35f, 0.35f, 0.0f }, { 0.9f, 0.3f, 1.0f } },
            { { 0.0f, -0.75f, 0.3f }, { 1.0f, 0.2f, 0.2f } },
            { { 0.75f, 0.75f, 0.3f }, { 0.2f, 1.0f, 0.3f } },
            { { -0.75f, 0.75f, 0.3f }, { 0.2f, 0.3f, 1.0f } },
        };
        m_indexCount = 6;
    } else {
        vertices = {
            { { 0.0f, -0.55f, 0.0f }, { 1.0f, 0.25f, 0.25f } },
            { { 0.55f, 0.45f, 0.0f }, { 0.25f, 1.0f, 0.35f } },
            { { -0.55f, 0.45f, 0.0f }, { 0.25f, 0.45f, 1.0f } },
        };
        m_indexCount = 3;
    }

    const vk::DeviceSize size = sizeof(vertices[0]) * vertices.size();

    vk::raii::Buffer stagingBuffer{ nullptr };
    vk::raii::DeviceMemory stagingMemory{ nullptr };
    createBuffer(
        size,
        vk::BufferUsageFlagBits::eTransferSrc,
        vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
        stagingBuffer,
        stagingMemory);

    void* data = stagingMemory.mapMemory(0, size);
    std::memcpy(data, vertices.data(), static_cast<size_t>(size));
    stagingMemory.unmapMemory();

    createBuffer(
        size,
        vk::BufferUsageFlagBits::eTransferDst | vk::BufferUsageFlagBits::eVertexBuffer,
        vk::MemoryPropertyFlagBits::eDeviceLocal,
        m_vertexBuffer,
        m_vertexBufferMemory);

    copyBuffer(stagingBuffer, m_vertexBuffer, size);

    if (m_trace) {
        demo::logStep(12, "VertexBuffer created via staging (" + std::to_string(size) + " bytes)");
    }
}

void VulkanContext::createIndexBuffer()
{
    const std::vector<uint32_t> indices = m_enableDepth
        ? std::vector<uint32_t>{ 0, 1, 2, 3, 4, 5 }
        : std::vector<uint32_t>{ 0, 1, 2 };
    const vk::DeviceSize size = sizeof(indices[0]) * indices.size();

    vk::raii::Buffer stagingBuffer{ nullptr };
    vk::raii::DeviceMemory stagingMemory{ nullptr };
    createBuffer(
        size,
        vk::BufferUsageFlagBits::eTransferSrc,
        vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
        stagingBuffer,
        stagingMemory);

    void* data = stagingMemory.mapMemory(0, size);
    std::memcpy(data, indices.data(), static_cast<size_t>(size));
    stagingMemory.unmapMemory();

    createBuffer(
        size,
        vk::BufferUsageFlagBits::eTransferDst | vk::BufferUsageFlagBits::eIndexBuffer,
        vk::MemoryPropertyFlagBits::eDeviceLocal,
        m_indexBuffer,
        m_indexBufferMemory);

    copyBuffer(stagingBuffer, m_indexBuffer, size);

    if (m_trace) {
        demo::logStep(13, "IndexBuffer created via staging (" + std::to_string(size) + " bytes)");
    }
}

void VulkanContext::createUniformBuffers()
{
    m_uniformBuffers.clear();
    m_uniformBuffersMemory.clear();

    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        vk::raii::Buffer buffer{ nullptr };
        vk::raii::DeviceMemory memory{ nullptr };

        createBuffer(
            sizeof(UniformBufferObject),
            vk::BufferUsageFlagBits::eUniformBuffer,
            vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
            buffer,
            memory);

        m_uniformBuffers.push_back(std::move(buffer));
        m_uniformBuffersMemory.push_back(std::move(memory));
    }

    if (m_trace) {
        demo::logStep(14, "UniformBuffers created: " + std::to_string(MAX_FRAMES_IN_FLIGHT) +
                              " frame slots x " + std::to_string(sizeof(UniformBufferObject)) + " bytes");
    }
}

void VulkanContext::createTexture()
{
    constexpr uint32_t kSize = 64;
    constexpr uint32_t kPixelBytes = 4;

    std::vector<uint8_t> pixels(kSize * kSize * kPixelBytes);
    for (uint32_t y = 0; y < kSize; ++y) {
        for (uint32_t x = 0; x < kSize; ++x) {
            const bool even = ((x / 8) + (y / 8)) % 2 == 0;
            const uint32_t i = (y * kSize + x) * kPixelBytes;
            pixels[i + 0] = even ? 235 : 35;
            pixels[i + 1] = even ? 145 : 75;
            pixels[i + 2] = even ? 45 : 210;
            pixels[i + 3] = 255;
        }
    }

    const vk::ImageCreateInfo imageInfo(
        {},
        vk::ImageType::e2D,
        vk::Format::eR8G8B8A8Unorm,
        vk::Extent3D(kSize, kSize, 1),
        1,
        1,
        vk::SampleCountFlagBits::e1,
        vk::ImageTiling::eOptimal,
        vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
        vk::SharingMode::eExclusive,
        0,
        nullptr,
        vk::ImageLayout::eUndefined);

    m_textureImage = vk::raii::Image(m_device, imageInfo);

    const auto requirements = (*m_device).getImageMemoryRequirements(*m_textureImage);
    const vk::MemoryAllocateInfo allocInfo(
        requirements.size,
        findMemoryType(
            requirements.memoryTypeBits,
            vk::MemoryPropertyFlagBits::eDeviceLocal));

    m_textureMemory = vk::raii::DeviceMemory(m_device, allocInfo);
    (*m_device).bindImageMemory(*m_textureImage, *m_textureMemory, 0);

    m_textureView = vk::raii::ImageView(
        m_device,
        vk::ImageViewCreateInfo(
            {},
            *m_textureImage,
            vk::ImageViewType::e2D,
            vk::Format::eR8G8B8A8Unorm,
            {},
            { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }));

    m_textureSampler = vk::raii::Sampler(
        m_device,
        vk::SamplerCreateInfo(
            {},
            vk::Filter::eLinear,
            vk::Filter::eLinear,
            vk::SamplerMipmapMode::eLinear,
            vk::SamplerAddressMode::eRepeat,
            vk::SamplerAddressMode::eRepeat,
            vk::SamplerAddressMode::eRepeat,
            0.0f,
            VK_FALSE,
            1.0f,
            VK_FALSE,
            vk::CompareOp::eAlways,
            0.0f,
            0.0f,
            vk::BorderColor::eIntOpaqueBlack,
            VK_FALSE));

    vk::raii::Buffer stagingBuffer{ nullptr };
    vk::raii::DeviceMemory stagingMemory{ nullptr };
    const vk::DeviceSize byteSize = pixels.size();
    createBuffer(
        byteSize,
        vk::BufferUsageFlagBits::eTransferSrc,
        vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
        stagingBuffer,
        stagingMemory);

    void* data = stagingMemory.mapMemory(0, byteSize);
    std::memcpy(data, pixels.data(), static_cast<size_t>(byteSize));
    stagingMemory.unmapMemory();

    const vk::CommandBufferAllocateInfo cmdInfo(
        *m_commandPool, vk::CommandBufferLevel::ePrimary, 1);
    auto buffers = m_device.allocateCommandBuffers(cmdInfo);
    vk::raii::CommandBuffer cmd = std::move(buffers.front());

    const vk::ImageSubresourceRange range(
        vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);

    const vk::ImageMemoryBarrier toTransfer(
        {}, vk::AccessFlagBits::eTransferWrite,
        vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        *m_textureImage, range);

    const vk::ImageMemoryBarrier toShader(
        vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
        vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        *m_textureImage, range);

    const vk::BufferImageCopy region(
        0, 0, 0,
        vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
        vk::Offset3D(0, 0, 0),
        vk::Extent3D(kSize, kSize, 1));

    cmd.begin(vk::CommandBufferBeginInfo{});
    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe,
                        vk::PipelineStageFlagBits::eTransfer,
                        {}, {}, {}, toTransfer);
    cmd.copyBufferToImage(*stagingBuffer, *m_textureImage,
                          vk::ImageLayout::eTransferDstOptimal, region);
    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                        vk::PipelineStageFlagBits::eFragmentShader,
                        {}, {}, {}, toShader);
    cmd.end();

    const vk::SubmitInfo submitInfo(
        0, nullptr, nullptr, 1, &*cmd, 0, nullptr);
    m_graphicsQueue.submit(submitInfo, nullptr);
    m_device.waitIdle();

    if (m_trace) {
        demo::logStep(14, "Checkerboard texture created (64x64, sampler=linear/repeat)");
    }
}

void VulkanContext::createDescriptorPool()
{
    const std::array<vk::DescriptorPoolSize, 2> poolSizes = {
        vk::DescriptorPoolSize(vk::DescriptorType::eUniformBuffer, MAX_FRAMES_IN_FLIGHT),
        vk::DescriptorPoolSize(vk::DescriptorType::eCombinedImageSampler, MAX_FRAMES_IN_FLIGHT),
    };

    m_descriptorPool = vk::raii::DescriptorPool(
        m_device,
        vk::DescriptorPoolCreateInfo(
            vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
            MAX_FRAMES_IN_FLIGHT,
            m_enableTexture ? 2u : 1u,
            poolSizes.data()));

    if (m_trace) {
        demo::logStep(15, "DescriptorPool created (maxSets=" +
                              std::to_string(MAX_FRAMES_IN_FLIGHT) + ", FREE_DESCRIPTOR_SET)");
    }
}

void VulkanContext::createDescriptorSets()
{
    std::vector<vk::DescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, *m_descriptorSetLayout);

    const vk::DescriptorSetAllocateInfo allocInfo(
        *m_descriptorPool,
        static_cast<uint32_t>(layouts.size()),
        layouts.data());

    m_descriptorSets = m_device.allocateDescriptorSets(allocInfo);

    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        const vk::DescriptorBufferInfo bufferInfo(
            *m_uniformBuffers[i],
            0,
            sizeof(UniformBufferObject));

        const vk::DescriptorImageInfo imageInfo(
            *m_textureSampler,
            *m_textureView,
            vk::ImageLayout::eShaderReadOnlyOptimal);

        std::array<vk::WriteDescriptorSet, 2> writes = {
            vk::WriteDescriptorSet(
                *m_descriptorSets[i], 0, 0, 1,
                vk::DescriptorType::eUniformBuffer,
                nullptr, &bufferInfo, nullptr),
            vk::WriteDescriptorSet(
                *m_descriptorSets[i], 1, 0, 1,
                vk::DescriptorType::eCombinedImageSampler,
                &imageInfo, nullptr, nullptr),
        };

        if (m_enableTexture) {
            m_device.updateDescriptorSets(
                std::array<vk::WriteDescriptorSet, 2>{ writes[0], writes[1] }, {});
        } else {
            m_device.updateDescriptorSets(writes[0], {});
        }
    }

    if (m_trace) {
        demo::logStep(16, "DescriptorSets allocated + updated (" +
                              std::to_string(MAX_FRAMES_IN_FLIGHT) + " sets)");
    }
}

// ---------------------------------------------------------------------------
// Commands / sync
// ---------------------------------------------------------------------------

void VulkanContext::createCommandPool()
{
    const vk::CommandPoolCreateInfo createInfo(
        vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
        m_queueFamilies.graphics.value());

    m_commandPool = vk::raii::CommandPool(m_device, createInfo);

    if (m_trace) {
        demo::logStep(11, "CommandPool created (graphics family)");
    }
}

void VulkanContext::createCommandBuffers()
{
    const vk::CommandBufferAllocateInfo allocInfo(
        *m_commandPool,
        vk::CommandBufferLevel::ePrimary,
        MAX_FRAMES_IN_FLIGHT);

    m_commandBuffers = m_device.allocateCommandBuffers(allocInfo);

    if (m_trace) {
        demo::logStep(17, "CommandBuffers allocated (" +
                              std::to_string(MAX_FRAMES_IN_FLIGHT) + " primary)");
    }
}

void VulkanContext::createSyncObjects()
{
    const vk::FenceCreateInfo fenceInfo(vk::FenceCreateFlagBits::eSignaled);

    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        m_imageAvailableSemaphores.emplace_back(m_device, vk::SemaphoreCreateInfo{});
        m_inFlightFences.emplace_back(m_device, fenceInfo);
    }

    // RenderFinished 按“交换链图像”创建，而不是按“帧槽”创建。
    // 原因：present 操作可能还持有某张图像的信号量；如果按帧槽复用，
    // 会在交换链图像数 > 帧槽数时触发 semaphore reuse 校验错误。
    createRenderFinishedSemaphores();

    m_imagesInFlight.assign(m_swapchainImages.size(), vk::Fence{});

    if (m_trace) {
        demo::logStep(18, "Sync objects created (imageAvailable=" +
                              std::to_string(m_imageAvailableSemaphores.size()) +
                              ", renderFinished=" + std::to_string(m_renderFinishedSemaphores.size()) +
                              ", fences=" + std::to_string(m_inFlightFences.size()) + ")");
    }
}

void VulkanContext::createRenderFinishedSemaphores()
{
    m_renderFinishedSemaphores.clear();
    m_renderFinishedSemaphores.reserve(m_swapchainImages.size());

    for (size_t i = 0; i < m_swapchainImages.size(); ++i) {
        m_renderFinishedSemaphores.emplace_back(m_device, vk::SemaphoreCreateInfo{});
    }
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void VulkanContext::updateUniformBuffer(uint32_t frameIndex)
{
    const float time = std::chrono::duration<float>(
        std::chrono::steady_clock::now() - m_startTime).count();

    const glm::mat4 model = glm::rotate(
        glm::mat4(1.0f),
        time * glm::radians(35.0f),
        glm::vec3(0.0f, 0.0f, 1.0f));

    const glm::mat4 view = glm::lookAt(
        glm::vec3(0.0f, 0.0f, 2.2f),
        glm::vec3(0.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 1.0f, 0.0f));

    const float aspect = (m_swapchainExtent.height > 0)
        ? static_cast<float>(m_swapchainExtent.width) / static_cast<float>(m_swapchainExtent.height)
        : 1.0f;

    glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);

    // Vulkan 的 NDC 是 Y 向下、深度 0..1；GLM 默认是 OpenGL 约定（Y 向上、-1..1）。
    // 这里翻转 Y；深度范围在 demo 里不参与比较（没有深度附件），所以先不处理。
    proj[1][1] *= -1.0f;

    UniformBufferObject ubo{ proj * view * model };

    void* data = m_uniformBuffersMemory[frameIndex].mapMemory(0, sizeof(ubo));
    std::memcpy(data, &ubo, sizeof(ubo));
    m_uniformBuffersMemory[frameIndex].unmapMemory();
}

void VulkanContext::recordCommandBuffer(vk::raii::CommandBuffer& commandBuffer, uint32_t imageIndex)
{
    commandBuffer.begin(vk::CommandBufferBeginInfo{});

    const std::array<float, 4> clearColor = { 0.04f, 0.055f, 0.09f, 1.0f };
    std::array<vk::ClearValue, 2> clearValues = {
        vk::ClearValue{ vk::ClearColorValue(clearColor) },
        vk::ClearValue{ vk::ClearDepthStencilValue(1.0f, 0) },
    };

    const vk::RenderPassBeginInfo renderPassInfo(
        *m_renderPass,
        *m_swapchainFramebuffers[imageIndex],
        vk::Rect2D({ 0, 0 }, m_swapchainExtent),
        m_enableDepth ? 2u : 1u,
        clearValues.data());

    commandBuffer.beginRenderPass(renderPassInfo, vk::SubpassContents::eInline);
    commandBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *m_graphicsPipeline);

    commandBuffer.bindDescriptorSets(
        vk::PipelineBindPoint::eGraphics,
        *m_pipelineLayout,
        0,
        *m_descriptorSets[m_currentFrame],
        {});

    commandBuffer.bindVertexBuffers(0, { *m_vertexBuffer }, { 0 });
    commandBuffer.bindIndexBuffer(*m_indexBuffer, 0, vk::IndexType::eUint32);

    if (m_splitViewport) {
        const float halfWidth = static_cast<float>(m_swapchainExtent.width) * 0.5f;

        const vk::Viewport left(0.0f, 0.0f, halfWidth,
                                static_cast<float>(m_swapchainExtent.height), 0.0f, 1.0f);
        const vk::Rect2D leftScissor({ 0, 0 },
                                     { static_cast<uint32_t>(halfWidth), m_swapchainExtent.height });
        commandBuffer.setViewport(0, left);
        commandBuffer.setScissor(0, leftScissor);
        commandBuffer.drawIndexed(m_indexCount, 1, 0, 0, 0);

        const vk::Viewport right(halfWidth, 0.0f, halfWidth,
                                 static_cast<float>(m_swapchainExtent.height), 0.0f, 1.0f);
        const vk::Rect2D rightScissor({ static_cast<int32_t>(halfWidth), 0 },
                                      { m_swapchainExtent.width - static_cast<uint32_t>(halfWidth),
                                        m_swapchainExtent.height });
        commandBuffer.setViewport(0, right);
        commandBuffer.setScissor(0, rightScissor);
        commandBuffer.drawIndexed(m_indexCount, 1, 0, 0, 0);
    } else {
        const vk::Viewport viewport(
            0.0f,
            0.0f,
            static_cast<float>(m_swapchainExtent.width),
            static_cast<float>(m_swapchainExtent.height),
            0.0f,
            1.0f);
        const vk::Rect2D scissor({ 0, 0 }, m_swapchainExtent);

        commandBuffer.setViewport(0, viewport);
        commandBuffer.setScissor(0, scissor);
        commandBuffer.drawIndexed(m_indexCount, 1, 0, 0, 0);
    }

    commandBuffer.endRenderPass();
    commandBuffer.end();
}

void VulkanContext::drawFrame()
{
    if (m_framebufferResized) {
        m_framebufferResized = false;
        recreateSwapchain();
        if (m_swapchainExtent.width == 0 || m_swapchainExtent.height == 0) {
            return;
        }
    }

    auto& fence = m_inFlightFences[m_currentFrame];
    (void)m_device.waitForFences({ *fence }, VK_TRUE, std::numeric_limits<uint64_t>::max());

    const auto [acquireResult, imageIndex] = m_swapchain.acquireNextImage(
        std::numeric_limits<uint64_t>::max(),
        *m_imageAvailableSemaphores[m_currentFrame],
        nullptr);

    if (acquireResult == vk::Result::eErrorOutOfDateKHR) {
        m_framebufferResized = true;
        return;
    }

    // VK_SUBOPTIMAL_KHR 仍然是“成功获取到图像”，信号量已经被 signal。
    // 如果这里直接 return，信号量会一直保持 signaled，下一帧 acquire 就会报
    // “Semaphore must not be currently signaled”。所以继续渲染/呈现，把信号量消费掉，
    // 只把 resize 标记留到下一帧处理。
    if (acquireResult == vk::Result::eSuboptimalKHR) {
        m_framebufferResized = true;
    } else if (acquireResult != vk::Result::eSuccess) {
        throw std::runtime_error("acquireNextImage failed: " + demo::resultToString(acquireResult));
    }

    m_imageIndex = imageIndex;

    if (m_imagesInFlight[imageIndex] != nullptr) {
        (void)m_device.waitForFences(
            { m_imagesInFlight[imageIndex] },
            VK_TRUE,
            std::numeric_limits<uint64_t>::max());
    }
    m_imagesInFlight[imageIndex] = *fence;

    updateUniformBuffer(m_currentFrame);

    m_commandBuffers[m_currentFrame].reset();
    recordCommandBuffer(m_commandBuffers[m_currentFrame], imageIndex);

    const vk::PipelineStageFlags waitStage =
        vk::PipelineStageFlagBits::eColorAttachmentOutput;

    const vk::SubmitInfo submitInfo(
        1,
        &*m_imageAvailableSemaphores[m_currentFrame],
        &waitStage,
        1,
        &*m_commandBuffers[m_currentFrame],
        1,
        &*m_renderFinishedSemaphores[imageIndex]);

    m_device.resetFences({ *fence });
    m_graphicsQueue.submit(submitInfo, *fence);

    const vk::PresentInfoKHR presentInfo(
        1,
        &*m_renderFinishedSemaphores[imageIndex],
        1,
        &*m_swapchain,
        &imageIndex);

    const vk::Result presentResult = m_presentQueue.presentKHR(presentInfo);

    if (presentResult == vk::Result::eErrorOutOfDateKHR ||
        presentResult == vk::Result::eSuboptimalKHR) {
        m_framebufferResized = true;
    }

    if (m_trace) {
        demo::log("[frame] i=" + std::to_string(m_currentFrame) +
                  " k=" + std::to_string(imageIndex) +
                  " result=" + demo::resultToString(presentResult));
    }

    if (m_frameCallback) {
        m_frameCallback(m_currentFrame, imageIndex);
    }

    m_currentFrame = (m_currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

void VulkanContext::onResize()
{
    m_framebufferResized = true;
}

void VulkanContext::cyclePresentMode()
{
    const SwapchainSupportDetails support = querySwapchainSupport(m_physicalDevice);
    if (support.presentModes.empty()) {
        return;
    }

    const auto it = std::find(
        support.presentModes.begin(),
        support.presentModes.end(),
        m_presentMode);

    const size_t next = (it == support.presentModes.end())
        ? 0
        : (static_cast<size_t>(std::distance(support.presentModes.begin(), it)) + 1) %
              support.presentModes.size();

    m_requestedPresentMode = support.presentModes[next];
    demo::log("[swapchain] request present mode = " + vk::to_string(m_requestedPresentMode.value()));
    requestSwapchainRecreate();
}

void VulkanContext::waitIdle()
{
    if (m_device != nullptr) {
        m_device.waitIdle();
    }
}

// ---------------------------------------------------------------------------
// Swapchain recreation
// ---------------------------------------------------------------------------

void VulkanContext::cleanupSwapchain()
{
    m_swapchainFramebuffers.clear();
    m_swapchainImageViews.clear();

    m_depthView = nullptr;
    m_depthMemory = nullptr;
    m_depthImage = nullptr;

    m_graphicsPipeline = nullptr;
    m_renderPass = nullptr;

    m_swapchain = nullptr;
    m_swapchainImages.clear();
}

void VulkanContext::recreateSwapchain()
{
    const vk::Extent2D newExtent = chooseSwapExtent(
        m_physicalDevice.getSurfaceCapabilitiesKHR(*m_surface));

    if (newExtent.width == 0 || newExtent.height == 0) {
        return;
    }

    m_device.waitIdle();
    cleanupSwapchain();

    createSwapchain();
    createImageViews();
    if (m_enableDepth) {
        createDepthResources();
    }
    createRenderPass();
    createGraphicsPipeline();
    createFramebuffers();
    createRenderFinishedSemaphores();

    m_imagesInFlight.assign(m_swapchainImages.size(), vk::Fence{});

    demo::log("[swapchain] recreated: " +
              std::to_string(m_swapchainExtent.width) + "x" +
              std::to_string(m_swapchainExtent.height) +
              ", images=" + std::to_string(m_swapchainImages.size()) +
              ", presentMode=" + vk::to_string(m_presentMode));
}
