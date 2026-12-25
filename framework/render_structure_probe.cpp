#include "render_structure_probe.h"

#include "common/demo_log.h"
#include "vulkan_inspector.h"

#include <array>
#include <limits>
#include <stdexcept>
#include <utility>

namespace {

constexpr uint32_t kSize = 256;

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

} // namespace

RenderStructureProbe::RenderStructureProbe(
    VulkanInspector& inspector,
    bool useDependency,
    std::string label)
    : m_inspector(inspector)
    , m_useDependency(useDependency)
    , m_label(std::move(label))
{
}

void RenderStructureProbe::run()
{
    createImage();
    createRenderPass();
    createFramebuffer();
    createCommands();
    recordAndSubmit();
    print();
}

void RenderStructureProbe::createImage()
{
    const vk::ImageCreateInfo imageInfo(
        {},
        vk::ImageType::e2D,
        vk::Format::eB8G8R8A8Unorm,
        vk::Extent3D(kSize, kSize, 1),
        1,
        1,
        vk::SampleCountFlagBits::e1,
        vk::ImageTiling::eOptimal,
        vk::ImageUsageFlagBits::eColorAttachment |
            vk::ImageUsageFlagBits::eInputAttachment |
            vk::ImageUsageFlagBits::eSampled,
        vk::SharingMode::eExclusive,
        0,
        nullptr,
        vk::ImageLayout::eUndefined);

    m_image = vk::raii::Image(m_inspector.device(), imageInfo);

    const auto requirements = (*m_inspector.device()).getImageMemoryRequirements(*m_image);
    const vk::MemoryAllocateInfo allocInfo(
        requirements.size,
        findMemoryType(
            m_inspector.physicalDevice(),
            requirements.memoryTypeBits,
            vk::MemoryPropertyFlagBits::eDeviceLocal));

    m_imageMemory = vk::raii::DeviceMemory(m_inspector.device(), allocInfo);
    (*m_inspector.device()).bindImageMemory(*m_image, *m_imageMemory, 0);

    m_view = vk::raii::ImageView(
        m_inspector.device(),
        vk::ImageViewCreateInfo(
            {},
            *m_image,
            vk::ImageViewType::e2D,
            vk::Format::eB8G8R8A8Unorm,
            {},
            { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }));
}

void RenderStructureProbe::createRenderPass()
{
    const vk::AttachmentDescription colorAttachment(
        {},
        vk::Format::eB8G8R8A8Unorm,
        vk::SampleCountFlagBits::e1,
        vk::AttachmentLoadOp::eClear,
        vk::AttachmentStoreOp::eStore,
        vk::AttachmentLoadOp::eDontCare,
        vk::AttachmentStoreOp::eDontCare,
        vk::ImageLayout::eUndefined,
        vk::ImageLayout::eShaderReadOnlyOptimal);

    const vk::AttachmentReference colorRef(0, vk::ImageLayout::eColorAttachmentOptimal);
    const vk::AttachmentReference inputRef(0, vk::ImageLayout::eShaderReadOnlyOptimal);

    const vk::SubpassDescription subpass0(
        {},
        vk::PipelineBindPoint::eGraphics,
        0, nullptr,
        1, &colorRef);

    const vk::SubpassDescription subpass1(
        {},
        vk::PipelineBindPoint::eGraphics,
        1, &inputRef,
        0, nullptr);

    const std::array<vk::SubpassDescription, 2> subpasses = { subpass0, subpass1 };

    const vk::SubpassDependency dependency(
        0,
        1,
        vk::PipelineStageFlagBits::eColorAttachmentOutput,
        vk::PipelineStageFlagBits::eFragmentShader,
        vk::AccessFlagBits::eColorAttachmentWrite,
        vk::AccessFlagBits::eInputAttachmentRead,
        vk::DependencyFlagBits::eByRegion);

    const vk::RenderPassCreateInfo createInfo(
        {},
        1,
        &colorAttachment,
        static_cast<uint32_t>(subpasses.size()),
        subpasses.data(),
        m_useDependency ? 1u : 0u,
        m_useDependency ? &dependency : nullptr);

    m_renderPass = vk::raii::RenderPass(m_inspector.device(), createInfo);
}

void RenderStructureProbe::createFramebuffer()
{
    m_framebuffer = vk::raii::Framebuffer(
        m_inspector.device(),
        vk::FramebufferCreateInfo(
            {},
            *m_renderPass,
            1,
            &*m_view,
            kSize,
            kSize,
            1));
}

void RenderStructureProbe::createCommands()
{
    m_pool = vk::raii::CommandPool(
        m_inspector.device(),
        vk::CommandPoolCreateInfo(
            vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
            m_inspector.graphicsFamily()));

    const vk::CommandBufferAllocateInfo allocInfo(
        *m_pool, vk::CommandBufferLevel::ePrimary, 1);
    auto buffers = m_inspector.device().allocateCommandBuffers(allocInfo);
    m_commandBuffer = std::move(buffers.front());

    m_fence = vk::raii::Fence(m_inspector.device(), vk::FenceCreateInfo{});
}

void RenderStructureProbe::recordAndSubmit()
{
    const std::array<float, 4> clearColor = { 0.1f, 0.1f, 0.1f, 1.0f };
    const vk::ClearValue clearValue{ vk::ClearColorValue(clearColor) };

    const vk::RenderPassBeginInfo beginInfo(
        *m_renderPass,
        *m_framebuffer,
        vk::Rect2D({ 0, 0 }, { kSize, kSize }),
        1,
        &clearValue);

    m_commandBuffer.begin(vk::CommandBufferBeginInfo{});
    m_commandBuffer.beginRenderPass(beginInfo, vk::SubpassContents::eInline);
    m_commandBuffer.nextSubpass(vk::SubpassContents::eInline);
    m_commandBuffer.endRenderPass();
    m_commandBuffer.end();

    const vk::SubmitInfo submitInfo(
        0, nullptr, nullptr,
        1, &*m_commandBuffer,
        0, nullptr);

    m_inspector.device().getQueue(m_inspector.graphicsFamily(), 0)
        .submit(submitInfo, *m_fence);
    (void)m_inspector.device().waitForFences(
        { *m_fence }, VK_TRUE, std::numeric_limits<uint64_t>::max());
}

void RenderStructureProbe::print() const
{
    demo::log("");
    demo::log("== " + m_label + " ==");
    demo::log("attachment 0: B8G8R8A8_UNORM, samples=1");
    demo::log("  loadOp=CLEAR, storeOp=STORE");
    demo::log("  initialLayout=UNDEFINED, finalLayout=SHADER_READ_ONLY_OPTIMAL");
    demo::log("subpass 0: color attachment 0 @ COLOR_ATTACHMENT_OPTIMAL");
    demo::log("subpass 1: input attachment 0 @ SHADER_READ_ONLY_OPTIMAL");

    if (m_useDependency) {
        demo::log("dependency: subpass 0 -> 1");
        demo::log("  srcStage=COLOR_ATTACHMENT_OUTPUT, dstStage=FRAGMENT_SHADER");
        demo::log("  srcAccess=COLOR_ATTACHMENT_WRITE, dstAccess=INPUT_ATTACHMENT_READ");
        demo::log("  flags=BY_REGION");
    } else {
        demo::log("dependency: NONE (subpass 0 -> 1 没有同步)");
        demo::log("  !!! 这是在演示反例：读取 input attachment 前没有保证写入可见");
    }

    demo::log("framebuffer: 256x256, 1 attachment");
    demo::log("command buffer: beginRenderPass -> nextSubpass -> endRenderPass");
    demo::log("submit + fence: OK");
}
