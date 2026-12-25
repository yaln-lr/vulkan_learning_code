#include <QApplication>

#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "common/demo_log.h"
#include "common/inspect_window.h"
#include "framework/vulkan_inspector.h"

// ---------------------------------------------------------------------------
// 第 11 章：Image 与 ImageView
//
// 创建一张 256x256 的 2D 图像，用命令缓冲做：
//   UNDEFINED -> TRANSFER_DST_OPTIMAL -> 清除颜色
//   -> TRANSFER_SRC_OPTIMAL -> copy 到 readback buffer
//   -> SHADER_READ_ONLY_OPTIMAL
// 然后读回像素、打印校验和、保存 PPM。
// ---------------------------------------------------------------------------
namespace {

constexpr uint32_t kImageSize = 256;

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

class ImageProbe
{
public:
    explicit ImageProbe(VulkanInspector& inspector)
        : m_inspector(inspector)
    {
    }

    void run()
    {
        createImage();
        createReadbackBuffer();
        createCommands();
        recordAndSubmit();
        readbackAndSave();
        print();
    }

private:
    void createImage()
    {
        const vk::ImageCreateInfo imageInfo(
            {},
            vk::ImageType::e2D,
            vk::Format::eR8G8B8A8Unorm,
            vk::Extent3D(kImageSize, kImageSize, 1),
            1,
            1,
            vk::SampleCountFlagBits::e1,
            vk::ImageTiling::eOptimal,
            vk::ImageUsageFlagBits::eColorAttachment |
                vk::ImageUsageFlagBits::eTransferSrc |
                vk::ImageUsageFlagBits::eTransferDst |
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

        m_memory = vk::raii::DeviceMemory(m_inspector.device(), allocInfo);
        (*m_inspector.device()).bindImageMemory(*m_image, *m_memory, 0);

        m_view = vk::raii::ImageView(
            m_inspector.device(),
            vk::ImageViewCreateInfo(
                {},
                *m_image,
                vk::ImageViewType::e2D,
                vk::Format::eR8G8B8A8Unorm,
                {},
                { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }));
    }

    void createReadbackBuffer()
    {
        const vk::DeviceSize size = kImageSize * kImageSize * 4;

        m_buffer = vk::raii::Buffer(
            m_inspector.device(),
            vk::BufferCreateInfo(
                {},
                size,
                vk::BufferUsageFlagBits::eTransferDst,
                vk::SharingMode::eExclusive));

        const auto requirements = (*m_inspector.device()).getBufferMemoryRequirements(*m_buffer);
        const vk::MemoryAllocateInfo allocInfo(
            requirements.size,
            findMemoryType(
                m_inspector.physicalDevice(),
                requirements.memoryTypeBits,
                vk::MemoryPropertyFlagBits::eHostVisible |
                    vk::MemoryPropertyFlagBits::eHostCoherent));

        m_bufferMemory = vk::raii::DeviceMemory(m_inspector.device(), allocInfo);
        (*m_inspector.device()).bindBufferMemory(*m_buffer, *m_bufferMemory, 0);
    }

    void createCommands()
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

        m_fence = vk::raii::Fence(
            m_inspector.device(),
            vk::FenceCreateInfo{});
    }

    void recordAndSubmit()
    {
        const vk::ImageSubresourceRange range(
            vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);

        m_commandBuffer.begin(vk::CommandBufferBeginInfo{});

        transition(
            vk::ImageLayout::eUndefined,
            vk::ImageLayout::eTransferDstOptimal,
            vk::PipelineStageFlagBits::eTopOfPipe,
            vk::PipelineStageFlagBits::eTransfer,
            {},
            vk::AccessFlagBits::eTransferWrite,
            range);

        const std::array<float, 4> color = { 0.20f, 0.45f, 0.85f, 1.0f };
        m_commandBuffer.clearColorImage(
            *m_image,
            vk::ImageLayout::eTransferDstOptimal,
            vk::ClearColorValue(color),
            range);

        transition(
            vk::ImageLayout::eTransferDstOptimal,
            vk::ImageLayout::eTransferSrcOptimal,
            vk::PipelineStageFlagBits::eTransfer,
            vk::PipelineStageFlagBits::eTransfer,
            vk::AccessFlagBits::eTransferWrite,
            vk::AccessFlagBits::eTransferRead,
            range);

        const vk::BufferImageCopy copy(
            0,
            0,
            0,
            vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
            vk::Offset3D(0, 0, 0),
            vk::Extent3D(kImageSize, kImageSize, 1));

        m_commandBuffer.copyImageToBuffer(
            *m_image,
            vk::ImageLayout::eTransferSrcOptimal,
            *m_buffer,
            copy);

        transition(
            vk::ImageLayout::eTransferSrcOptimal,
            vk::ImageLayout::eShaderReadOnlyOptimal,
            vk::PipelineStageFlagBits::eTransfer,
            vk::PipelineStageFlagBits::eFragmentShader,
            vk::AccessFlagBits::eTransferRead,
            vk::AccessFlagBits::eShaderRead,
            range);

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

    void transition(
        vk::ImageLayout oldLayout,
        vk::ImageLayout newLayout,
        vk::PipelineStageFlags srcStage,
        vk::PipelineStageFlags dstStage,
        vk::AccessFlags srcAccess,
        vk::AccessFlags dstAccess,
        const vk::ImageSubresourceRange& range)
    {
        const vk::ImageMemoryBarrier barrier(
            srcAccess,
            dstAccess,
            oldLayout,
            newLayout,
            VK_QUEUE_FAMILY_IGNORED,
            VK_QUEUE_FAMILY_IGNORED,
            *m_image,
            range);

        m_commandBuffer.pipelineBarrier(
            srcStage,
            dstStage,
            {},
            {},
            {},
            barrier);
    }

    void readbackAndSave()
    {
        const vk::DeviceSize size = kImageSize * kImageSize * 4;
        void* data = m_bufferMemory.mapMemory(0, size);

        const auto* pixels = static_cast<const uint8_t*>(data);
        uint64_t checksum = 0;
        for (vk::DeviceSize i = 0; i < size; ++i) {
            checksum += pixels[i];
        }

        demo::log("");
        demo::log("== Readback ==");
        demo::log("first pixel RGBA: " +
                  std::to_string(pixels[0]) + "," +
                  std::to_string(pixels[1]) + "," +
                  std::to_string(pixels[2]) + "," +
                  std::to_string(pixels[3]));
        demo::log("checksum: " + std::to_string(checksum));

        std::ofstream ppm("image_probe.ppm", std::ios::binary);
        ppm << "P6\n" << kImageSize << " " << kImageSize << "\n255\n";
        for (uint32_t y = 0; y < kImageSize; ++y) {
            for (uint32_t x = 0; x < kImageSize; ++x) {
                const uint8_t* p = pixels + (y * kImageSize + x) * 4;
                ppm.put(static_cast<char>(p[0]));
                ppm.put(static_cast<char>(p[1]));
                ppm.put(static_cast<char>(p[2]));
            }
        }
        demo::log("saved: image_probe.ppm");

        m_bufferMemory.unmapMemory();
    }

    void print() const
    {
        demo::log("");
        demo::log("== Image ==");
        demo::log("format: R8G8B8A8_UNORM");
        demo::log("extent: 256x256, mips=1, layers=1, samples=1");
        demo::log("tiling: OPTIMAL, usage: COLOR_ATTACHMENT | TRANSFER_SRC | TRANSFER_DST | SAMPLED");
        demo::log("layout transitions:");
        demo::log("  UNDEFINED -> TRANSFER_DST_OPTIMAL");
        demo::log("  TRANSFER_DST_OPTIMAL -> TRANSFER_SRC_OPTIMAL");
        demo::log("  TRANSFER_SRC_OPTIMAL -> SHADER_READ_ONLY_OPTIMAL");
        demo::log("view: 2D, aspect=COLOR, level=0..1, layer=0..1");
    }

    VulkanInspector& m_inspector;
    vk::raii::Image m_image{ nullptr };
    vk::raii::DeviceMemory m_memory{ nullptr };
    vk::raii::ImageView m_view{ nullptr };
    vk::raii::Buffer m_buffer{ nullptr };
    vk::raii::DeviceMemory m_bufferMemory{ nullptr };
    vk::raii::CommandPool m_pool{ nullptr };
    vk::raii::CommandBuffer m_commandBuffer{ nullptr };
    vk::raii::Fence m_fence{ nullptr };
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch11");

    InspectWindow window;
    window.setWindowTitle("Ch11 - Image and ImageView");
    window.setStatus("Creating image, clearing, reading back...\n\nSee console for layouts/checksum.");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch11 - Image");

    window.setOnReady([&]() {
        if (!inspector->createInstance(true) ||
            !inspector->createSurface() ||
            !inspector->enumerateDevices()) {
            window.setStatus("Vulkan init failed. See console.");
            return;
        }

        const auto best = inspector->findBestDevice();
        if (!best.has_value() || !inspector->createDevice(best.value())) {
            window.setStatus("No suitable GPU / device creation failed.");
            return;
        }

        try {
            ImageProbe probe(*inspector);
            probe.run();
            window.setStatus(
                "Image created, cleared and read back.\n"
                "Check console for layout transitions/checksum.\n"
                "PPM saved next to the executable: image_probe.ppm\n\n"
                "Esc = quit.");
        } catch (const std::exception& e) {
            demo::logError(std::string("[ch11] ") + e.what());
            window.setStatus("Image probe failed. See console.");
        }
    });

    window.setOnClose([&]() { inspector->waitIdle(); });
    window.showAndRun();
    return app.exec();
}
