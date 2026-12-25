#pragma once

#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class QWidget;

struct InspectorQueueFamilies
{
    std::optional<uint32_t> graphics;
    std::optional<uint32_t> present;

    bool complete() const { return graphics.has_value() && present.has_value(); }
};

// ---------------------------------------------------------------------------
// VulkanInspector
//
// 05-08 章的“查询型”框架：创建 Instance/Surface/Device，枚举 GPU、队列族、
// 内存堆、Surface 能力，并提交一条空命令缓冲验证设备可用。
//
// 它不渲染，只负责把“设备/表面/队列”的信息摊开给你看。
// ---------------------------------------------------------------------------
class VulkanInspector
{
public:
    VulkanInspector(QWidget* window, std::string appName);
    ~VulkanInspector();

    VulkanInspector(const VulkanInspector&) = delete;
    VulkanInspector& operator=(const VulkanInspector&) = delete;

    bool createInstance(bool enableValidation = true, uint32_t apiVersion = VK_API_VERSION_1_0);
    bool createSurface();
    bool enumerateDevices();

    void printInstanceInfo() const;
    void printAllDevices() const;
    void printSurfaceInfo(uint32_t deviceIndex) const;

    std::optional<uint32_t> findBestDevice() const;
    bool createDevice(uint32_t deviceIndex);

    void printDeviceInfo() const;
    void submitEmptyCommandBuffer() const;
    void waitIdle() const;

    const vk::raii::Instance& instance() const { return m_instance; }
    const vk::raii::SurfaceKHR& surface() const { return m_surface; }
    const std::vector<vk::raii::PhysicalDevice>& physicalDevices() const { return m_physicalDevices; }
    const vk::raii::PhysicalDevice& physicalDevice() const { return m_physicalDevices.at(m_deviceIndex); }
    const vk::raii::Device& device() const { return m_device; }

    uint32_t graphicsFamily() const { return m_graphicsFamily; }
    uint32_t presentFamily() const { return m_presentFamily; }
    bool hasSurface() const { return m_surface != nullptr; }
    bool validationEnabled() const { return m_enableValidation; }
    uint32_t deviceIndex() const { return m_deviceIndex; }

private:
    InspectorQueueFamilies findQueueFamilies(const vk::raii::PhysicalDevice& device) const;
    bool checkDeviceExtensionSupport(const vk::raii::PhysicalDevice& device) const;
    bool hasSwapchainSupport(const vk::raii::PhysicalDevice& device) const;
    bool isDeviceSuitable(const vk::raii::PhysicalDevice& device) const;
    int scoreDevice(const vk::raii::PhysicalDevice& device) const;

    bool checkValidationLayerSupport() const;
    static const std::vector<const char*>& validationLayers();
    static vk::DebugUtilsMessengerCreateInfoEXT populateDebugMessengerCreateInfo();
    static VKAPI_ATTR vk::Bool32 VKAPI_CALL debugCallback(
        vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
        vk::DebugUtilsMessageTypeFlagsEXT types,
        const vk::DebugUtilsMessengerCallbackDataEXT* callbackData,
        void* userData);

    QWidget* m_window = nullptr;
    std::string m_appName;

    vk::raii::Context m_context;
    vk::raii::Instance m_instance{ nullptr };
    vk::raii::DebugUtilsMessengerEXT m_debugMessenger{ nullptr };
    vk::raii::SurfaceKHR m_surface{ nullptr };
    std::vector<vk::raii::PhysicalDevice> m_physicalDevices;
    vk::raii::Device m_device{ nullptr };
    vk::raii::Queue m_graphicsQueue{ nullptr };
    vk::raii::Queue m_presentQueue{ nullptr };

    uint32_t m_deviceIndex = 0;
    uint32_t m_graphicsFamily = 0;
    uint32_t m_presentFamily = 0;
    bool m_enableValidation = false;
};
