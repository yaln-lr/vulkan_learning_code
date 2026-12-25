#include <QApplication>

#include <array>
#include <cstdint>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "common/demo_log.h"
#include "common/demo_util.h"
#include "common/inspect_window.h"
#include "framework/vulkan_inspector.h"

// ---------------------------------------------------------------------------
// 第 35 章：动态渲染（Vulkan 1.3 / VK_KHR_dynamic_rendering）
//
// 不使用 RenderPass/Framebuffer：
//   1. 创建一张离屏颜色图
//   2. 创建带 VkPipelineRenderingCreateInfo 的 graphics pipeline
//   3. vkCmdBeginRendering -> draw -> vkCmdEndRendering
//   4. copy 到 readback buffer，保存 PPM
// 如果设备不支持 Vulkan 1.3 dynamicRendering，会打印 unsupported 并退出。
// ---------------------------------------------------------------------------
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

class DynamicRenderingProbe
{
public:
    DynamicRenderingProbe(
        const vk::raii::PhysicalDevice& physical,
        vk::raii::Device& device,
        uint32_t queueFamily)
        : m_physical(physical)
        , m_device(device)
        , m_queueFamily(queueFamily)
    {
    }

    void run()
    {
        createImage();
        createReadback();
        createPipeline();
        createCommands();
        recordAndReadback();
    }

private:
    void createImage()
    {
        m_image = vk::raii::Image(
            m_device,
            vk::ImageCreateInfo(
                {},
                vk::ImageType::e2D,
                vk::Format::eR8G8B8A8Unorm,
                vk::Extent3D(kSize, kSize, 1),
                1, 1,
                vk::SampleCountFlagBits::e1,
                vk::ImageTiling::eOptimal,
                vk::ImageUsageFlagBits::eColorAttachment |
                    vk::ImageUsageFlagBits::eTransferSrc,
                vk::SharingMode::eExclusive,
                0, nullptr,
                vk::ImageLayout::eUndefined));

        const auto req = (*m_device).getImageMemoryRequirements(*m_image);
        m_imageMemory = vk::raii::DeviceMemory(
            m_device,
            vk::MemoryAllocateInfo(
                req.size,
                findMemoryType(m_physical, req.memoryTypeBits,
                               vk::MemoryPropertyFlagBits::eDeviceLocal)));
        (*m_device).bindImageMemory(*m_image, *m_imageMemory, 0);

        m_view = vk::raii::ImageView(
            m_device,
            vk::ImageViewCreateInfo(
                {}, *m_image, vk::ImageViewType::e2D,
                vk::Format::eR8G8B8A8Unorm, {},
                { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }));
    }

    void createReadback()
    {
        const vk::DeviceSize bytes = kSize * kSize * 4;
        m_readback = vk::raii::Buffer(
            m_device,
            vk::BufferCreateInfo(
                {}, bytes, vk::BufferUsageFlagBits::eTransferDst,
                vk::SharingMode::eExclusive));

        const auto req = (*m_device).getBufferMemoryRequirements(*m_readback);
        m_readbackMemory = vk::raii::DeviceMemory(
            m_device,
            vk::MemoryAllocateInfo(
                req.size,
                findMemoryType(m_physical, req.memoryTypeBits,
                               vk::MemoryPropertyFlagBits::eHostVisible |
                                   vk::MemoryPropertyFlagBits::eHostCoherent)));
        (*m_device).bindBufferMemory(*m_readback, *m_readbackMemory, 0);
    }

    void createPipeline()
    {
        const auto vertCode = demo::readFile(demo::shaderPath("dyn.vert.spv"));
        const auto fragCode = demo::readFile(demo::shaderPath("dyn.frag.spv"));

        const vk::raii::ShaderModule vert(
            m_device,
            vk::ShaderModuleCreateInfo(
                {}, vertCode.size(),
                reinterpret_cast<const uint32_t*>(vertCode.data())));
        const vk::raii::ShaderModule frag(
            m_device,
            vk::ShaderModuleCreateInfo(
                {}, fragCode.size(),
                reinterpret_cast<const uint32_t*>(fragCode.data())));

        const vk::PipelineShaderStageCreateInfo stages[] = {
            { {}, vk::ShaderStageFlagBits::eVertex, *vert, "main" },
            { {}, vk::ShaderStageFlagBits::eFragment, *frag, "main" },
        };

        const vk::PipelineVertexInputStateCreateInfo vertexInput;
        const vk::PipelineInputAssemblyStateCreateInfo inputAssembly(
            {}, vk::PrimitiveTopology::eTriangleList, VK_FALSE);

        const vk::Viewport viewport(
            0, 0, static_cast<float>(kSize), static_cast<float>(kSize), 0, 1);
        const vk::Rect2D scissor({ 0, 0 }, { kSize, kSize });
        const vk::PipelineViewportStateCreateInfo viewportState(
            {}, 1, &viewport, 1, &scissor);

        const vk::PipelineRasterizationStateCreateInfo rasterizer(
            {}, VK_FALSE, VK_FALSE, vk::PolygonMode::eFill,
            vk::CullModeFlagBits::eNone, vk::FrontFace::eCounterClockwise,
            VK_FALSE, 0, 0, 0, 1.0f);

        const vk::PipelineMultisampleStateCreateInfo multisampling(
            {}, vk::SampleCountFlagBits::e1, VK_FALSE, 1.0f,
            nullptr, VK_FALSE, VK_FALSE);

        const vk::PipelineColorBlendAttachmentState blend(
            VK_FALSE, vk::BlendFactor::eZero, vk::BlendFactor::eOne,
            vk::BlendOp::eAdd, vk::BlendFactor::eZero, vk::BlendFactor::eOne,
            vk::BlendOp::eAdd,
            vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);

        const vk::PipelineColorBlendStateCreateInfo colorBlending(
            {}, VK_FALSE, vk::LogicOp::eCopy, 1, &blend, { 0, 0, 0, 0 });

        const vk::PipelineLayoutCreateInfo layoutInfo;
        m_pipelineLayout = vk::raii::PipelineLayout(m_device, layoutInfo);

        const vk::Format colorFormat = vk::Format::eR8G8B8A8Unorm;
        const vk::PipelineRenderingCreateInfo renderingInfo(
            0, 1, &colorFormat,
            vk::Format::eUndefined, vk::Format::eUndefined);

        vk::GraphicsPipelineCreateInfo info(
            {}, stages, &vertexInput, &inputAssembly, nullptr,
            &viewportState, &rasterizer, &multisampling, nullptr,
            &colorBlending, nullptr, *m_pipelineLayout,
            nullptr, 0, nullptr, -1);
        info.pNext = &renderingInfo;

        m_pipeline = vk::raii::Pipeline(m_device, nullptr, info);
    }

    void createCommands()
    {
        m_pool = vk::raii::CommandPool(
            m_device,
            vk::CommandPoolCreateInfo(
                vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
                m_queueFamily));

        const vk::CommandBufferAllocateInfo allocInfo(
            *m_pool, vk::CommandBufferLevel::ePrimary, 1);
        auto buffers = m_device.allocateCommandBuffers(allocInfo);
        m_commandBuffer = std::move(buffers.front());
    }

    void recordAndReadback()
    {
        const vk::ImageSubresourceRange range(
            vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);

        const vk::ImageMemoryBarrier toColor(
            {}, vk::AccessFlagBits::eColorAttachmentWrite,
            vk::ImageLayout::eUndefined,
            vk::ImageLayout::eColorAttachmentOptimal,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
            *m_image, range);

        const vk::ImageMemoryBarrier toTransfer(
            vk::AccessFlagBits::eColorAttachmentWrite,
            vk::AccessFlagBits::eTransferRead,
            vk::ImageLayout::eColorAttachmentOptimal,
            vk::ImageLayout::eTransferSrcOptimal,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
            *m_image, range);

        const vk::BufferMemoryBarrier toHost(
            vk::AccessFlagBits::eTransferWrite,
            vk::AccessFlagBits::eHostRead,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
            *m_readback, 0, kSize * kSize * 4);

        const std::array<float, 4> clear = { 0.05f, 0.06f, 0.08f, 1.0f };
        const vk::RenderingAttachmentInfo colorAttachment(
            *m_view, vk::ImageLayout::eColorAttachmentOptimal,
            vk::ResolveModeFlagBits::eNone, {}, vk::ImageLayout::eUndefined,
            vk::AttachmentLoadOp::eClear, vk::AttachmentStoreOp::eStore,
            vk::ClearValue{ vk::ClearColorValue(clear) });

        const vk::RenderingInfo renderingInfo(
            {}, vk::Rect2D({ 0, 0 }, { kSize, kSize }),
            1, 0, 1, &colorAttachment);

        const vk::BufferImageCopy copy(
            0, 0, 0,
            vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
            vk::Offset3D(0, 0, 0),
            vk::Extent3D(kSize, kSize, 1));

        m_commandBuffer.begin(vk::CommandBufferBeginInfo{});
        m_commandBuffer.pipelineBarrier(
            vk::PipelineStageFlagBits::eTopOfPipe,
            vk::PipelineStageFlagBits::eColorAttachmentOutput,
            {}, {}, {}, toColor);

        m_commandBuffer.beginRendering(renderingInfo);
        m_commandBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *m_pipeline);
        m_commandBuffer.draw(3, 1, 0, 0);
        m_commandBuffer.endRendering();

        m_commandBuffer.pipelineBarrier(
            vk::PipelineStageFlagBits::eColorAttachmentOutput,
            vk::PipelineStageFlagBits::eTransfer,
            {}, {}, {}, toTransfer);
        m_commandBuffer.copyImageToBuffer(
            *m_image, vk::ImageLayout::eTransferSrcOptimal, *m_readback, copy);
        m_commandBuffer.pipelineBarrier(
            vk::PipelineStageFlagBits::eTransfer,
            vk::PipelineStageFlagBits::eHost,
            {}, {}, toHost, {});
        m_commandBuffer.end();

        const vk::raii::Fence fence(m_device, vk::FenceCreateInfo{});
        const vk::SubmitInfo submitInfo(
            0, nullptr, nullptr, 1, &*m_commandBuffer, 0, nullptr);
        (*m_device).getQueue(m_queueFamily, 0).submit(submitInfo, *fence);
        (void)m_device.waitForFences(
            { *fence }, VK_TRUE, std::numeric_limits<uint64_t>::max());

        const vk::DeviceSize bytes = kSize * kSize * 4;
        void* data = m_readbackMemory.mapMemory(0, bytes);
        const auto* pixels = static_cast<const uint8_t*>(data);

        uint64_t checksum = 0;
        for (vk::DeviceSize i = 0; i < bytes; ++i) {
            checksum += pixels[i];
        }

        demo::log("");
        demo::log("== Dynamic rendering readback ==");
        demo::log("first pixel RGBA: " +
                  std::to_string(pixels[0]) + "," +
                  std::to_string(pixels[1]) + "," +
                  std::to_string(pixels[2]) + "," +
                  std::to_string(pixels[3]));
        demo::log("checksum: " + std::to_string(checksum));

        std::ofstream ppm("dynamic_rendering.ppm", std::ios::binary);
        ppm << "P6\n" << kSize << " " << kSize << "\n255\n";
        for (uint32_t y = 0; y < kSize; ++y) {
            for (uint32_t x = 0; x < kSize; ++x) {
                const uint8_t* p = pixels + (y * kSize + x) * 4;
                ppm.put(static_cast<char>(p[0]));
                ppm.put(static_cast<char>(p[1]));
                ppm.put(static_cast<char>(p[2]));
            }
        }
        demo::log("saved: dynamic_rendering.ppm");

        m_readbackMemory.unmapMemory();
    }

    const vk::raii::PhysicalDevice& m_physical;
    vk::raii::Device& m_device;
    uint32_t m_queueFamily = 0;
    vk::raii::Image m_image{ nullptr };
    vk::raii::DeviceMemory m_imageMemory{ nullptr };
    vk::raii::ImageView m_view{ nullptr };
    vk::raii::Buffer m_readback{ nullptr };
    vk::raii::DeviceMemory m_readbackMemory{ nullptr };
    vk::raii::PipelineLayout m_pipelineLayout{ nullptr };
    vk::raii::Pipeline m_pipeline{ nullptr };
    vk::raii::CommandPool m_pool{ nullptr };
    vk::raii::CommandBuffer m_commandBuffer{ nullptr };
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch35");

    InspectWindow window;
    window.setWindowTitle("Ch35 - Dynamic Rendering");
    window.setStatus("Checking Vulkan 1.3 dynamicRendering support...\n\nSee console.");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch35 - Dynamic Rendering");

    window.setOnReady([&]() {
        if (!inspector->createInstance(true, VK_API_VERSION_1_3) ||
            !inspector->createSurface() ||
            !inspector->enumerateDevices()) {
            window.setStatus("Vulkan init failed. See console.");
            return;
        }

        const auto best = inspector->findBestDevice();
        if (!best.has_value()) {
            window.setStatus("No suitable GPU.");
            return;
        }

        const auto& physical = inspector->physicalDevices()[best.value()];
        const auto props = physical.getProperties();
        if (props.apiVersion < VK_API_VERSION_1_3) {
            window.setStatus("Device does not support Vulkan 1.3 dynamicRendering.");
            demo::logError("[ch35] Vulkan 1.3 required for this demo.");
            return;
        }

        auto supported = physical.getFeatures2<
            vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan13Features>();
        if (!supported.get<vk::PhysicalDeviceVulkan13Features>().dynamicRendering) {
            window.setStatus("dynamicRendering feature not supported.");
            demo::logError("[ch35] dynamicRendering feature not supported.");
            return;
        }

        auto families = physical.getQueueFamilyProperties();
        uint32_t graphicsFamily = 0;
        bool found = false;
        for (uint32_t i = 0; i < static_cast<uint32_t>(families.size()); ++i) {
            if (families[i].queueFlags & vk::QueueFlagBits::eGraphics) {
                graphicsFamily = i;
                found = true;
                break;
            }
        }
        if (!found) {
            window.setStatus("No graphics queue family.");
            return;
        }

        float priority = 1.0f;
        const vk::DeviceQueueCreateInfo queueInfo(
            {}, graphicsFamily, 1, &priority);

        vk::PhysicalDeviceVulkan13Features enabled{};
        enabled.dynamicRendering = VK_TRUE;
        vk::PhysicalDeviceFeatures2 features2{};
        features2.pNext = &enabled;

        vk::DeviceCreateInfo deviceInfo(
            {}, 1, &queueInfo, 0, nullptr, 0, nullptr, nullptr);
        deviceInfo.pNext = &features2;

        try {
            vk::raii::Device device(physical, deviceInfo);
            DynamicRenderingProbe probe(physical, device, graphicsFamily);
            probe.run();

            window.setStatus(
                "Dynamic rendering done.\n"
                "No RenderPass/Framebuffer objects were used.\n"
                "PPM: dynamic_rendering.ppm\n\n"
                "Esc = quit.");
        } catch (const std::exception& e) {
            demo::logError(std::string("[ch35] ") + e.what());
            window.setStatus("Dynamic rendering probe failed. See console.");
        }
    });

    window.showAndRun();
    return app.exec();
}
