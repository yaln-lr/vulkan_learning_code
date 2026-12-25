#include "vulkan_inspector.h"

#include "common/demo_log.h"
#include "common/demo_util.h"

#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>

namespace {

std::string queueFlagsToString(vk::QueueFlags flags)
{
    std::string text;
    if (flags & vk::QueueFlagBits::eGraphics) text += "GRAPHICS ";
    if (flags & vk::QueueFlagBits::eCompute) text += "COMPUTE ";
    if (flags & vk::QueueFlagBits::eTransfer) text += "TRANSFER ";
    if (flags & vk::QueueFlagBits::eSparseBinding) text += "SPARSE ";
    if (flags & vk::QueueFlagBits::eProtected) text += "PROTECTED ";
    if (text.empty()) text = "NONE ";
    text.pop_back();
    return text;
}

std::string heapFlagsToString(vk::MemoryHeapFlags flags)
{
    std::string text;
    if (flags & vk::MemoryHeapFlagBits::eDeviceLocal) text += "DEVICE_LOCAL ";
    if (flags & vk::MemoryHeapFlagBits::eMultiInstance) text += "MULTI_INSTANCE ";
    if (text.empty()) text = "NONE ";
    text.pop_back();
    return text;
}

std::string mb(vk::DeviceSize bytes)
{
    return std::to_string(bytes / (1024ull * 1024ull)) + " MB";
}

} // namespace

VulkanInspector::VulkanInspector(QWidget* window, std::string appName)
    : m_window(window)
    , m_appName(std::move(appName))
{
}

VulkanInspector::~VulkanInspector()
{
    if (m_device != nullptr) {
        try {
            m_device.waitIdle();
        } catch (const std::exception& e) {
            demo::logError(std::string("[cleanup] waitIdle failed: ") + e.what());
        }
    }
}

const std::vector<const char*>& VulkanInspector::validationLayers()
{
    static const std::vector<const char*> layers{ "VK_LAYER_KHRONOS_validation" };
    return layers;
}

bool VulkanInspector::checkValidationLayerSupport() const
{
    const auto available = m_context.enumerateInstanceLayerProperties();

    std::set<std::string> required;
    for (const char* name : validationLayers()) {
        required.emplace(name);
    }

    for (const auto& layer : available) {
        required.erase(layer.layerName.data());
    }

    return required.empty();
}

vk::DebugUtilsMessengerCreateInfoEXT VulkanInspector::populateDebugMessengerCreateInfo()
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

VKAPI_ATTR vk::Bool32 VKAPI_CALL VulkanInspector::debugCallback(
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

bool VulkanInspector::createInstance(bool enableValidation, uint32_t apiVersion)
{
    m_enableValidation = enableValidation;

    if (m_enableValidation && !checkValidationLayerSupport()) {
        demo::logError("[warn] VK_LAYER_KHRONOS_validation not found; validation disabled.");
        demo::logError("       Set VK_LAYER_PATH to <VulkanSDK>/Bin to enable it.");
        m_enableValidation = false;
    }

    const vk::ApplicationInfo appInfo(
        m_appName.c_str(), 1,
        "Vulkan Learning Notes", 1,
        apiVersion);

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
        createInfo.pNext = &debugCreateInfo;
    }

    try {
        m_instance = vk::raii::Instance(m_context, createInfo);
    } catch (const vk::SystemError& e) {
        demo::logError(std::string("[instance] ") + e.what());
        return false;
    }

    if (m_enableValidation) {
        m_debugMessenger = m_instance.createDebugUtilsMessengerEXT(debugCreateInfo);
    }

    return true;
}

void VulkanInspector::printInstanceInfo() const
{
    if (m_instance == nullptr) {
        return;
    }

    const auto layers = m_context.enumerateInstanceLayerProperties();
    const auto extensions = m_context.enumerateInstanceExtensionProperties();

    demo::log("");
    demo::log("== Instance ==");
    demo::log("layers: " + std::to_string(layers.size()));
    for (const auto& layer : layers) {
        demo::log(std::string("  - ") + layer.layerName.data());
    }

    demo::log("extensions: " + std::to_string(extensions.size()));
    for (const auto& ext : extensions) {
        demo::log(std::string("  - ") + ext.extensionName.data());
    }

    demo::log(std::string("validation: ") + (m_enableValidation ? "on" : "off"));
}

bool VulkanInspector::createSurface()
{
#ifdef _WIN32
    const vk::Win32SurfaceCreateInfoKHR createInfo(
        {},
        GetModuleHandle(nullptr),
        reinterpret_cast<HWND>(m_window->winId()));

    try {
        m_surface = m_instance.createWin32SurfaceKHR(createInfo);
    } catch (const vk::SystemError& e) {
        demo::logError(std::string("[surface] ") + e.what());
        return false;
    }
    return true;
#else
    demo::logError("[surface] Only Win32 is implemented in these demos.");
    return false;
#endif
}

bool VulkanInspector::enumerateDevices()
{
    if (m_instance == nullptr) {
        return false;
    }

    m_physicalDevices = m_instance.enumeratePhysicalDevices();
    return !m_physicalDevices.empty();
}

InspectorQueueFamilies VulkanInspector::findQueueFamilies(
    const vk::raii::PhysicalDevice& device) const
{
    InspectorQueueFamilies indices;

    const auto families = device.getQueueFamilyProperties();
    for (uint32_t i = 0; i < static_cast<uint32_t>(families.size()); ++i) {
        if (families[i].queueFlags & vk::QueueFlagBits::eGraphics) {
            indices.graphics = i;
        }

        if (m_surface != nullptr && device.getSurfaceSupportKHR(i, *m_surface)) {
            indices.present = i;
        }

        if (indices.complete()) {
            break;
        }
    }

    return indices;
}

bool VulkanInspector::checkDeviceExtensionSupport(
    const vk::raii::PhysicalDevice& device) const
{
    const auto available = device.enumerateDeviceExtensionProperties();

    std::set<std::string> required{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    for (const auto& ext : available) {
        required.erase(ext.extensionName.data());
    }

    return required.empty();
}

bool VulkanInspector::hasSwapchainSupport(const vk::raii::PhysicalDevice& device) const
{
    if (m_surface == nullptr) {
        return false;
    }

    const auto formats = device.getSurfaceFormatsKHR(*m_surface);
    const auto modes = device.getSurfacePresentModesKHR(*m_surface);
    return !formats.empty() && !modes.empty();
}

bool VulkanInspector::isDeviceSuitable(const vk::raii::PhysicalDevice& device) const
{
    return findQueueFamilies(device).complete() &&
           checkDeviceExtensionSupport(device) &&
           hasSwapchainSupport(device);
}

int VulkanInspector::scoreDevice(const vk::raii::PhysicalDevice& device) const
{
    const auto props = device.getProperties();
    const auto memory = device.getMemoryProperties();

    int score = 0;
    switch (props.deviceType) {
    case vk::PhysicalDeviceType::eDiscreteGpu:   score += 40; break;
    case vk::PhysicalDeviceType::eIntegratedGpu: score += 20; break;
    case vk::PhysicalDeviceType::eVirtualGpu:    score += 10; break;
    default:                                     score += 2;  break;
    }

    vk::DeviceSize deviceLocalBytes = 0;
    for (uint32_t i = 0; i < memory.memoryHeapCount; ++i) {
        if (memory.memoryHeaps[i].flags & vk::MemoryHeapFlagBits::eDeviceLocal) {
            deviceLocalBytes += memory.memoryHeaps[i].size;
        }
    }
    score += static_cast<int>(deviceLocalBytes / (256ull * 1024ull * 1024ull));

    const auto families = device.getQueueFamilyProperties();
    score += static_cast<int>(std::min<size_t>(families.size(), 4));

    if (m_surface != nullptr) {
        score += static_cast<int>(device.getSurfaceFormatsKHR(*m_surface).size());
        score += static_cast<int>(device.getSurfacePresentModesKHR(*m_surface).size());
    }

    return score;
}

void VulkanInspector::printAllDevices() const
{
    demo::log("");
    demo::log("== Physical devices ==");
    demo::log("count: " + std::to_string(m_physicalDevices.size()));

    for (uint32_t d = 0; d < static_cast<uint32_t>(m_physicalDevices.size()); ++d) {
        const auto& device = m_physicalDevices[d];
        const auto props = device.getProperties();
        const auto families = device.getQueueFamilyProperties();
        const auto memory = device.getMemoryProperties();

        demo::log("");
        demo::log("[" + std::to_string(d) + "] " + props.deviceName.data());
        demo::log("    type: " + vk::to_string(props.deviceType));
        demo::log("    api: " +
                  std::to_string(VK_API_VERSION_MAJOR(props.apiVersion)) + "." +
                  std::to_string(VK_API_VERSION_MINOR(props.apiVersion)) + "." +
                  std::to_string(VK_API_VERSION_PATCH(props.apiVersion)));
        demo::log("    vendorID=" + std::to_string(props.vendorID) +
                  " deviceID=" + std::to_string(props.deviceID));
        demo::log("    queues: " + std::to_string(families.size()));

        for (uint32_t i = 0; i < static_cast<uint32_t>(families.size()); ++i) {
            const bool present = (m_surface != nullptr) &&
                                 device.getSurfaceSupportKHR(i, *m_surface);
            demo::log("      family " + std::to_string(i) +
                      ": count=" + std::to_string(families[i].queueCount) +
                      " flags=[" + queueFlagsToString(families[i].queueFlags) + "]" +
                      " present=" + (present ? "yes" : "no"));
        }

        demo::log("    memory heaps: " + std::to_string(memory.memoryHeapCount));
        for (uint32_t i = 0; i < memory.memoryHeapCount; ++i) {
            demo::log("      heap " + std::to_string(i) +
                      ": " + mb(memory.memoryHeaps[i].size) +
                      " [" + heapFlagsToString(memory.memoryHeaps[i].flags) + "]");
        }

        demo::log("    memory types: " + std::to_string(memory.memoryTypeCount));
        for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
            const auto flags = memory.memoryTypes[i].propertyFlags;
            std::string text;
            if (flags & vk::MemoryPropertyFlagBits::eDeviceLocal) text += "DEVICE_LOCAL ";
            if (flags & vk::MemoryPropertyFlagBits::eHostVisible) text += "HOST_VISIBLE ";
            if (flags & vk::MemoryPropertyFlagBits::eHostCoherent) text += "HOST_COHERENT ";
            if (flags & vk::MemoryPropertyFlagBits::eHostCached) text += "HOST_CACHED ";
            if (flags & vk::MemoryPropertyFlagBits::eLazilyAllocated) text += "LAZILY_ALLOCATED ";
            if (!text.empty()) text.pop_back();
            demo::log("      type " + std::to_string(i) +
                      ": heap=" + std::to_string(memory.memoryTypes[i].heapIndex) +
                      " [" + text + "]");
        }

        if (m_surface != nullptr) {
            const auto cap = device.getSurfaceCapabilitiesKHR(*m_surface);
            const auto formats = device.getSurfaceFormatsKHR(*m_surface);
            const auto modes = device.getSurfacePresentModesKHR(*m_surface);

            demo::log("    surface:");
            demo::log("      imageCount: " + std::to_string(cap.minImageCount) +
                      " .. " + std::to_string(cap.maxImageCount) + " (0=max unlimited)");
            demo::log("      extent: " + std::to_string(cap.minImageExtent.width) + "x" +
                      std::to_string(cap.minImageExtent.height) + " .. " +
                      std::to_string(cap.maxImageExtent.width) + "x" +
                      std::to_string(cap.maxImageExtent.height));
            demo::log("      currentExtent: " + std::to_string(cap.currentExtent.width) + "x" +
                      std::to_string(cap.currentExtent.height));
            demo::log("      formats: " + std::to_string(formats.size()));
            for (const auto& f : formats) {
                demo::log(std::string("        - ") + vk::to_string(f.format) +
                          " / " + vk::to_string(f.colorSpace));
            }
            demo::log("      presentModes: " + std::to_string(modes.size()));
            for (const auto mode : modes) {
                demo::log(std::string("        - ") + vk::to_string(mode));
            }
        }
    }
}

void VulkanInspector::printSurfaceInfo(uint32_t deviceIndex) const
{
    if (m_surface == nullptr || deviceIndex >= m_physicalDevices.size()) {
        return;
    }

    const auto& device = m_physicalDevices[deviceIndex];
    const auto props = device.getProperties();
    const auto cap = device.getSurfaceCapabilitiesKHR(*m_surface);
    const auto formats = device.getSurfaceFormatsKHR(*m_surface);
    const auto modes = device.getSurfacePresentModesKHR(*m_surface);

    demo::log("");
    demo::log("== Surface ==");
    demo::log(std::string("gpu: ") + props.deviceName.data());
    demo::log("currentExtent: " + std::to_string(cap.currentExtent.width) + "x" +
              std::to_string(cap.currentExtent.height));
    demo::log("minImageExtent: " + std::to_string(cap.minImageExtent.width) + "x" +
              std::to_string(cap.minImageExtent.height));
    demo::log("maxImageExtent: " + std::to_string(cap.maxImageExtent.width) + "x" +
              std::to_string(cap.maxImageExtent.height));
    demo::log("imageCount: " + std::to_string(cap.minImageCount) + " .. " +
              std::to_string(cap.maxImageCount) + " (0=max unlimited)");
    demo::log("supportedUsageFlags: " + vk::to_string(cap.supportedUsageFlags));
    demo::log("currentTransform: " + vk::to_string(cap.currentTransform));

    const auto families = device.getQueueFamilyProperties();
    for (uint32_t i = 0; i < static_cast<uint32_t>(families.size()); ++i) {
        demo::log("present support family " + std::to_string(i) + ": " +
                  (device.getSurfaceSupportKHR(i, *m_surface) ? "yes" : "no"));
    }

    demo::log("formats: " + std::to_string(formats.size()));
    for (const auto& f : formats) {
        demo::log(std::string("  - ") + vk::to_string(f.format) +
                  " / " + vk::to_string(f.colorSpace));
    }

    demo::log("presentModes: " + std::to_string(modes.size()));
    for (const auto mode : modes) {
        demo::log(std::string("  - ") + vk::to_string(mode));
    }
}

std::optional<uint32_t> VulkanInspector::findBestDevice() const
{
    std::optional<uint32_t> best;
    int bestScore = -1;

    for (uint32_t i = 0; i < static_cast<uint32_t>(m_physicalDevices.size()); ++i) {
        if (!isDeviceSuitable(m_physicalDevices[i])) {
            continue;
        }

        const int score = scoreDevice(m_physicalDevices[i]);
        demo::log("[score] device " + std::to_string(i) + " -> " + std::to_string(score));
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }

    return best;
}

bool VulkanInspector::createDevice(uint32_t deviceIndex)
{
    if (deviceIndex >= m_physicalDevices.size()) {
        demo::logError("[device] invalid index.");
        return false;
    }

    const auto& device = m_physicalDevices[deviceIndex];
    const InspectorQueueFamilies families = findQueueFamilies(device);
    if (!families.complete()) {
        demo::logError("[device] queue families incomplete.");
        return false;
    }

    m_deviceIndex = deviceIndex;
    m_graphicsFamily = families.graphics.value();
    m_presentFamily = families.present.value();

    const std::set<uint32_t> uniqueFamilies = { m_graphicsFamily, m_presentFamily };
    float priority = 1.0f;
    std::vector<vk::DeviceQueueCreateInfo> queueCreateInfos;
    for (uint32_t family : uniqueFamilies) {
        queueCreateInfos.push_back({ {}, family, 1, &priority });
    }

    const std::vector<const char*> deviceExtensions = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    const vk::PhysicalDeviceFeatures features{};

    uint32_t layerCount = 0;
    const char* const* layerNames = nullptr;
    if (m_enableValidation) {
        layerCount = static_cast<uint32_t>(validationLayers().size());
        layerNames = validationLayers().data();
    }

    const vk::DeviceCreateInfo createInfo(
        {},
        static_cast<uint32_t>(queueCreateInfos.size()),
        queueCreateInfos.data(),
        layerCount,
        layerNames,
        static_cast<uint32_t>(deviceExtensions.size()),
        deviceExtensions.data(),
        &features);

    try {
        m_device = vk::raii::Device(device, createInfo);
    } catch (const vk::SystemError& e) {
        demo::logError(std::string("[device] ") + e.what());
        return false;
    }

    m_graphicsQueue = vk::raii::Queue(m_device, m_graphicsFamily, 0);
    m_presentQueue = vk::raii::Queue(m_device, m_presentFamily, 0);
    return true;
}

void VulkanInspector::printDeviceInfo() const
{
    if (m_device == nullptr) {
        return;
    }

    const auto props = m_physicalDevices[m_deviceIndex].getProperties();
    const auto limits = props.limits;
    const auto memory = m_physicalDevices[m_deviceIndex].getMemoryProperties();
    const auto features = m_physicalDevices[m_deviceIndex].getFeatures();

    demo::log("");
    demo::log("== Logical device ==");
    demo::log(std::string("gpu: ") + props.deviceName.data());
    demo::log("graphics family=" + std::to_string(m_graphicsFamily) +
              ", present family=" + std::to_string(m_presentFamily));
    demo::log("maxImageDimension2D=" + std::to_string(limits.maxImageDimension2D));
    demo::log("maxUniformBufferRange=" + std::to_string(limits.maxUniformBufferRange));
    demo::log("maxPushConstantsSize=" + std::to_string(limits.maxPushConstantsSize));
    demo::log("maxMemoryAllocationCount=" + std::to_string(limits.maxMemoryAllocationCount));
    demo::log("samplerAnisotropy=" + std::string(features.samplerAnisotropy ? "yes" : "no"));
    demo::log("fillModeNonSolid=" + std::string(features.fillModeNonSolid ? "yes" : "no"));

    vk::DeviceSize deviceLocal = 0;
    for (uint32_t i = 0; i < memory.memoryHeapCount; ++i) {
        if (memory.memoryHeaps[i].flags & vk::MemoryHeapFlagBits::eDeviceLocal) {
            deviceLocal += memory.memoryHeaps[i].size;
        }
    }
    demo::log("device-local memory: " + mb(deviceLocal));
}

void VulkanInspector::submitEmptyCommandBuffer() const
{
    if (m_device == nullptr) {
        return;
    }

    const vk::CommandPoolCreateInfo poolInfo(
        vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
        m_graphicsFamily);
    const vk::raii::CommandPool pool(m_device, poolInfo);

    const vk::CommandBufferAllocateInfo allocInfo(
        *pool, vk::CommandBufferLevel::ePrimary, 1);
    auto buffers = m_device.allocateCommandBuffers(allocInfo);
    vk::raii::CommandBuffer commandBuffer = std::move(buffers.front());

    commandBuffer.begin(vk::CommandBufferBeginInfo{});
    commandBuffer.end();

    const vk::raii::Fence fence(m_device, vk::FenceCreateInfo{});

    const vk::SubmitInfo submitInfo(
        0, nullptr, nullptr,
        1, &*commandBuffer,
        0, nullptr);

    m_graphicsQueue.submit(submitInfo, *fence);
    const vk::Result result = m_device.waitForFences(
        { *fence }, VK_TRUE, std::numeric_limits<uint64_t>::max());

    demo::log("");
    demo::log("== Empty submit ==");
    demo::log("command buffer submitted, fence wait = " +
              demo::resultToString(result));
}

void VulkanInspector::waitIdle() const
{
    if (m_device != nullptr) {
        m_device.waitIdle();
    }
}
