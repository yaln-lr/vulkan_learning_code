#include <QApplication>

#include <array>
#include <cstdint>
#include <cstring>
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
// 第 34 章：计算管线
//
// 256 个 float 的 SSBO，compute shader 执行 value = value*2+1，
// 然后 copy 到 readback buffer，CPU 验证结果。
// 不画三角形，只验证 compute pipeline / descriptor / dispatch / barrier。
// ---------------------------------------------------------------------------
namespace {

constexpr uint32_t kCount = 256;
constexpr uint32_t kLocalSize = 64;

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

class ComputeProbe
{
public:
    explicit ComputeProbe(VulkanInspector& inspector)
        : m_inspector(inspector)
    {
    }

    void run()
    {
        createCommandPool();
        createBuffers();
        uploadInitialData();
        createDescriptors();
        createPipeline();
        dispatchAndReadback();
    }

private:
    void createCommandPool()
    {
        m_pool = vk::raii::CommandPool(
            m_inspector.device(),
            vk::CommandPoolCreateInfo(
                vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
                m_inspector.graphicsFamily()));
    }

    void createBuffer(
        vk::DeviceSize size,
        vk::BufferUsageFlags usage,
        vk::MemoryPropertyFlags properties,
        vk::raii::Buffer& buffer,
        vk::raii::DeviceMemory& memory)
    {
        buffer = vk::raii::Buffer(
            m_inspector.device(),
            vk::BufferCreateInfo({}, size, usage, vk::SharingMode::eExclusive));

        const auto req = (*m_inspector.device()).getBufferMemoryRequirements(*buffer);
        memory = vk::raii::DeviceMemory(
            m_inspector.device(),
            vk::MemoryAllocateInfo(
                req.size,
                findMemoryType(m_inspector.physicalDevice(), req.memoryTypeBits, properties)));

        (*m_inspector.device()).bindBufferMemory(*buffer, *memory, 0);
    }

    void createBuffers()
    {
        const vk::DeviceSize bytes = kCount * sizeof(float);

        createBuffer(
            bytes,
            vk::BufferUsageFlagBits::eTransferSrc,
            vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
            m_staging, m_stagingMemory);

        createBuffer(
            bytes,
            vk::BufferUsageFlagBits::eStorageBuffer |
                vk::BufferUsageFlagBits::eTransferDst |
                vk::BufferUsageFlagBits::eTransferSrc,
            vk::MemoryPropertyFlagBits::eDeviceLocal,
            m_ssbo, m_ssboMemory);

        createBuffer(
            bytes,
            vk::BufferUsageFlagBits::eTransferDst,
            vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
            m_readback, m_readbackMemory);

        std::vector<float> initial(kCount);
        for (uint32_t i = 0; i < kCount; ++i) {
            initial[i] = static_cast<float>(i);
        }

        void* data = m_stagingMemory.mapMemory(0, bytes);
        std::memcpy(data, initial.data(), static_cast<size_t>(bytes));
        m_stagingMemory.unmapMemory();
    }

    void uploadInitialData()
    {
        const vk::CommandBufferAllocateInfo allocInfo(
            *m_pool, vk::CommandBufferLevel::ePrimary, 1);
        auto buffers = m_inspector.device().allocateCommandBuffers(allocInfo);
        vk::raii::CommandBuffer cmd = std::move(buffers.front());

        const vk::DeviceSize bytes = kCount * sizeof(float);
        cmd.begin(vk::CommandBufferBeginInfo{});
        cmd.copyBuffer(*m_staging, *m_ssbo, vk::BufferCopy(0, 0, bytes));
        cmd.end();

        const vk::SubmitInfo submitInfo(0, nullptr, nullptr, 1, &*cmd, 0, nullptr);
        m_inspector.device().getQueue(m_inspector.graphicsFamily(), 0)
            .submit(submitInfo, nullptr);
        m_inspector.waitIdle();
    }

    void createDescriptors()
    {
        const vk::DescriptorSetLayoutBinding binding(
            0, vk::DescriptorType::eStorageBuffer, 1,
            vk::ShaderStageFlagBits::eCompute, nullptr);

        m_setLayout = vk::raii::DescriptorSetLayout(
            m_inspector.device(),
            vk::DescriptorSetLayoutCreateInfo({}, 1, &binding));

        const vk::DescriptorPoolSize poolSize(
            vk::DescriptorType::eStorageBuffer, 1);
        m_descriptorPool = vk::raii::DescriptorPool(
            m_inspector.device(),
            vk::DescriptorPoolCreateInfo(
                vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
                1, 1, &poolSize));

        const vk::DescriptorSetAllocateInfo allocInfo(
            *m_descriptorPool, 1, &*m_setLayout);
        auto sets = m_inspector.device().allocateDescriptorSets(allocInfo);
        m_set = std::move(sets.front());

        const vk::DescriptorBufferInfo bufferInfo(
            *m_ssbo, 0, kCount * sizeof(float));
        const vk::WriteDescriptorSet write(
            *m_set, 0, 0, 1, vk::DescriptorType::eStorageBuffer,
            nullptr, &bufferInfo, nullptr);
        m_inspector.device().updateDescriptorSets(write, {});

        m_pipelineLayout = vk::raii::PipelineLayout(
            m_inspector.device(),
            vk::PipelineLayoutCreateInfo({}, 1, &*m_setLayout, 0, nullptr));
    }

    void createPipeline()
    {
        const auto code = demo::readFile(demo::shaderPath("compute.comp.spv"));
        const vk::raii::ShaderModule module(
            m_inspector.device(),
            vk::ShaderModuleCreateInfo(
                {}, code.size(),
                reinterpret_cast<const uint32_t*>(code.data())));

        const vk::PipelineShaderStageCreateInfo stage(
            {}, vk::ShaderStageFlagBits::eCompute, *module, "main");

        const vk::ComputePipelineCreateInfo info(
            {}, stage, *m_pipelineLayout, nullptr, -1);

        m_pipeline = vk::raii::Pipeline(m_inspector.device(), nullptr, info);
    }

    void dispatchAndReadback()
    {
        const vk::CommandBufferAllocateInfo allocInfo(
            *m_pool, vk::CommandBufferLevel::ePrimary, 1);
        auto buffers = m_inspector.device().allocateCommandBuffers(allocInfo);
        vk::raii::CommandBuffer cmd = std::move(buffers.front());

        const vk::DeviceSize bytes = kCount * sizeof(float);

        const vk::BufferMemoryBarrier toCompute(
            vk::AccessFlagBits::eTransferWrite,
            vk::AccessFlagBits::eShaderRead | vk::AccessFlagBits::eShaderWrite,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
            *m_ssbo, 0, bytes);

        const vk::BufferMemoryBarrier toTransfer(
            vk::AccessFlagBits::eShaderWrite,
            vk::AccessFlagBits::eTransferRead,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
            *m_ssbo, 0, bytes);

        const vk::BufferMemoryBarrier toHost(
            vk::AccessFlagBits::eTransferWrite,
            vk::AccessFlagBits::eHostRead,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
            *m_readback, 0, bytes);

        cmd.begin(vk::CommandBufferBeginInfo{});
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                            vk::PipelineStageFlagBits::eComputeShader,
                            {}, {}, toCompute, {});
        cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *m_pipeline);
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                               *m_pipelineLayout, 0, *m_set, {});
        cmd.dispatch((kCount + kLocalSize - 1) / kLocalSize, 1, 1);
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eComputeShader,
                            vk::PipelineStageFlagBits::eTransfer,
                            {}, {}, toTransfer, {});
        cmd.copyBuffer(*m_ssbo, *m_readback, vk::BufferCopy(0, 0, bytes));
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                            vk::PipelineStageFlagBits::eHost,
                            {}, {}, toHost, {});
        cmd.end();

        const vk::raii::Fence fence(m_inspector.device(), vk::FenceCreateInfo{});
        const vk::SubmitInfo submitInfo(0, nullptr, nullptr, 1, &*cmd, 0, nullptr);
        m_inspector.device().getQueue(m_inspector.graphicsFamily(), 0)
            .submit(submitInfo, *fence);
        (void)m_inspector.device().waitForFences(
            { *fence }, VK_TRUE, std::numeric_limits<uint64_t>::max());

        void* data = m_readbackMemory.mapMemory(0, bytes);
        const auto* values = static_cast<const float*>(data);

        demo::log("");
        demo::log("== Compute result ==");
        for (uint32_t i = 0; i < 5; ++i) {
            demo::log("values[" + std::to_string(i) + "] = " +
                      std::to_string(values[i]) +
                      " (expected " + std::to_string(i * 2.0f + 1.0f) + ")");
        }
        demo::log("dispatch: " + std::to_string((kCount + kLocalSize - 1) / kLocalSize) +
                  " groups x local_size " + std::to_string(kLocalSize) +
                  " = " + std::to_string(kCount) + " invocations");
        demo::log("SSBO -> readback complete.");

        m_readbackMemory.unmapMemory();
    }

    VulkanInspector& m_inspector;
    vk::raii::CommandPool m_pool{ nullptr };
    vk::raii::Buffer m_staging{ nullptr };
    vk::raii::DeviceMemory m_stagingMemory{ nullptr };
    vk::raii::Buffer m_ssbo{ nullptr };
    vk::raii::DeviceMemory m_ssboMemory{ nullptr };
    vk::raii::Buffer m_readback{ nullptr };
    vk::raii::DeviceMemory m_readbackMemory{ nullptr };
    vk::raii::DescriptorSetLayout m_setLayout{ nullptr };
    vk::raii::DescriptorPool m_descriptorPool{ nullptr };
    vk::raii::DescriptorSet m_set{ nullptr };
    vk::raii::PipelineLayout m_pipelineLayout{ nullptr };
    vk::raii::Pipeline m_pipeline{ nullptr };
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch34");

    InspectWindow window;
    window.setWindowTitle("Ch34 - Compute Pipeline");
    window.setStatus("Dispatching compute shader...\n\nSee console for SSBO readback.");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch34 - Compute");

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
            ComputeProbe probe(*inspector);
            probe.run();
            window.setStatus(
                "Compute dispatch complete.\n"
                "256 floats: value = value * 2 + 1.\n"
                "Check console for first 5 results.\n\n"
                "Esc = quit.");
        } catch (const std::exception& e) {
            demo::logError(std::string("[ch34] ") + e.what());
            window.setStatus("Compute probe failed. See console.");
        }
    });

    window.setOnClose([&]() { inspector->waitIdle(); });
    window.showAndRun();
    return app.exec();
}
