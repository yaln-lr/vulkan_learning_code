#pragma once

#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>

#include <string>

class VulkanInspector;

// ---------------------------------------------------------------------------
// RenderStructureProbe
//
// 创建一个双子通道 RenderPass：
//   subpass 0: 颜色附件
//   subpass 1: 同一附件的 input attachment
// 可选地加入 subpass dependency（ch12 正确版本 / ch13 缺失版本）。
// 不创建 pipeline，只验证结构 + 录制 begin/next/end。
// ---------------------------------------------------------------------------
class RenderStructureProbe
{
public:
    RenderStructureProbe(VulkanInspector& inspector, bool useDependency, std::string label);

    void run();

private:
    void createImage();
    void createRenderPass();
    void createFramebuffer();
    void createCommands();
    void recordAndSubmit();
    void print() const;

    VulkanInspector& m_inspector;
    bool m_useDependency = true;
    std::string m_label;

    vk::raii::Image m_image{ nullptr };
    vk::raii::DeviceMemory m_imageMemory{ nullptr };
    vk::raii::ImageView m_view{ nullptr };
    vk::raii::RenderPass m_renderPass{ nullptr };
    vk::raii::Framebuffer m_framebuffer{ nullptr };
    vk::raii::CommandPool m_pool{ nullptr };
    vk::raii::CommandBuffer m_commandBuffer{ nullptr };
    vk::raii::Fence m_fence{ nullptr };
};
