# Vulkan 学习笔记 · Demo 工程

> 全书核心 demo：框架 + 第 01-18 章中的可运行实验（其余章节复用共享框架）。  
> 技术栈：Qt6 Widgets + `vulkan.hpp` RAII + glm（Vulkan SDK 自带）。

## 目录

```text
demos/
├─ CMakeLists.txt
├─ CMakePresets.json
├─ cmake/ShaderCompile.cmake
├─ common/                 # QWidget 窗口、日志、文件/着色器路径
├─ framework/              # VulkanContext：第 01/03 章共用
├─ chapters/
│  ├─ ch01_overview/
│  ├─ ch02_lifetime/
│  └─ ch03_code_walkthrough/
└─ build/                  # 生成目录（git 忽略）
```

## 环境

与 `F:\YalnEngine\.vscode` 保持一致：

| 依赖 | 路径 |
|---|---|
| Vulkan SDK | `D:/VulkanSDK/1.4.341.1` |
| Qt6 | `D:/QT6/6.11.0/mingw_64` |
| MinGW-w64 UCRT64 | `D:/msys64/ucrt64`（GCC 15.2） |
| CMake | `D:/cmake/bin/cmake.exe` |
| Ninja | `D:/QT6/Tools/Ninja/ninja.exe` |

## 构建

```powershell
cd F:\2026\Vulkan学习笔记\demos
D:\cmake\bin\cmake.exe --preset mingw-debug
D:\cmake\bin\cmake.exe --build build --parallel
```

## 运行

```powershell
$env:VK_LAYER_PATH = 'D:/VulkanSDK/1.4.341.1/Bin'
$env:QT_PLUGIN_PATH = 'D:/QT6/6.11.0/mingw_64/plugins'
$env:PATH = "D:/msys64/ucrt64/bin;D:/QT6/6.11.0/mingw_64/bin;D:/VulkanSDK/1.4.341.1/Bin;$env:PATH"

.\build\bin\ch01_overview.exe
.\build\bin\ch02_lifetime.exe
.\build\bin\ch03_code_walkthrough.exe

.\build\bin\ch05_instance.exe
.\build\bin\ch06_devices.exe
.\build\bin\ch07_device.exe
.\build\bin\ch08_surface.exe

.\build\bin\ch09_swapchain.exe
.\build\bin\ch10_swapchain_rebuild.exe
.\build\bin\ch11_image_view.exe
.\build\bin\ch12_renderpass.exe
.\build\bin\ch13_renderpass_dependency.exe
.\build\bin\ch14_framebuffer_viewport.exe
.\build\bin\ch18_raster_depth.exe
.\build\bin\ch24_texture.exe
.\build\bin\ch34_compute.exe
.\build\bin\ch35_dynamic_rendering.exe
```

05-08 是查询型 demo：主要看控制台输出；第 08 章可以拖动窗口观察 `currentExtent`。

所有 demo 支持 `--quit-after <秒>`，方便自动化/冒烟测试：

```powershell
.\build\bin\ch01_overview.exe --quit-after 2
```

第 02 章额外支持：

```powershell
.\build\bin\ch02_lifetime.exe --bad-order
```

## 各章说明

### ch01_overview

- 三角形 + 每帧日志。
- 观察 `[init N]` 只出现一次，`[frame] i=... k=...` 每帧出现。
- 重点：初始化 18 步、`i`（帧槽）与 `k`（交换链图像）两个索引。
- 代码入口：`chapters/ch01_overview/main.cpp`，Vulkan 流程在 `framework/vulkan_context.cpp`。

### ch02_lifetime

- 不渲染，只创建一条真实的 Vulkan 对象链，打印创建/销毁顺序。
- 默认逆序销毁；`--bad-order` 故意先销毁 ImageView 再销毁 Framebuffer。
- 重点：DAG、拓扑排序、RAII 的边界。
- 注意：Validation Layer 不保证抓到所有生命周期错误；`--bad-order` 可能静默通过，这正是本章要讲的“未定义行为”。

### ch03_code_walkthrough

- 与 ch01 相同的三角形，但打印完整 trace 和帧回调。
- 观察 `[frame] i=... k=...` 与 `[callback]`，以及 resize 后的 `[swapchain] recreated`。
- 重点：代码顺序与流程图节点的对照、`i/k` 双索引、交换链重建。

### ch05_instance

- 只创建 `VkInstance`，打印 Layer/Extension，枚举 GPU 数量。
- 重点：Layer 是中间件、Extension 是能力开关、Debug Messenger 的 `pNext`。

### ch06_devices

- 创建 Instance + Surface，枚举 GPU、队列族、内存堆、Surface 格式/呈现模式。
- 用评分选出最合适的 GPU；`--gpu=N` 可强制选择。
- 重点：队列族是功能分区；呈现支持要查 Surface。

### ch07_device

- 创建逻辑设备，打印 limits/features/device-local memory。
- 提交一条空命令缓冲并等待 Fence。
- 重点：物理设备只读、逻辑设备是执行上下文、队列族去重。

### ch08_surface

- 创建 Instance + Surface，打印 capabilities/formats/present modes。
- 拖动窗口，观察 `currentExtent` 变化。
- 重点：Surface 是实例级契约，交换链才是 GPU 图像队列。

### ch09_swapchain

- 旋转三角形，按 `1` 循环切换 present mode。
- 观察 `[swapchain] recreated`、image count、present mode。
- 重点：交换链是生产者/消费者队列，present mode 是排队策略。

### ch10_swapchain_rebuild

- 按 `R` 强制重建交换链；拖动窗口也会触发。
- 观察 `pipeline rebuild count`、`[swapchain] recreated`、extent。
- 重点：重建/保留清单；format 变才级联 RenderPass/Pipeline。

### ch11_image_view

- 创建 256×256 图像，清除、copy 到 readback buffer、保存 PPM。
- 控制台打印 first pixel、checksum、layout transitions。
- 重点：Image 是仓库、View 是解释、Layout 是用途。

### ch12_renderpass

- 创建双子通道 RenderPass：subpass 0 颜色、subpass 1 input，带 dependency。
- 只验证结构 + 录制 begin/next/end，不创建 pipeline。
- 重点：附件/子通道/attachment reference/load-store。

### ch13_renderpass_dependency

- 与 ch12 相同的双子通道，但故意不写 dependency。
- 观察“没有依赖也能提交”的反例。
- 重点：缺失依赖不一定报错，但真实绘制是未定义行为。

### ch14_framebuffer_viewport

- 按 `V` 分屏（两个 viewport 画同一个三角形），按 `R` 强制重建。
- 观察 `pipeline rebuild count`、`[swapchain] recreated`。
- 重点：Framebuffer 是规则实例；动态视口把尺寸从管线里拿出来。

### ch18_raster_depth

- 两个重叠三角形：前面的先画、后面的后画；开深度测试。
- 按 `R` 重建交换链/深度附件。
- 重点：光栅化覆盖 + 深度测试仲裁；关掉深度就会被后画的大三角形盖住。

### ch24_texture

- 程序化 64×64 棋盘格 → device-local image → linear/repeat Sampler。
- descriptor set：binding 0 = UBO，binding 1 = combined image sampler。
- 重点：纹理上传、Sampler、set/binding 对应。

### ch34_compute

- 256 个 float 的 SSBO，compute shader 执行 `value = value*2+1`。
- copy 到 readback buffer，CPU 验证前 5 个值。
- 重点：compute pipeline、workgroup/dispatch、SSBO/barrier。

### ch35_dynamic_rendering

- 离屏 256×256 颜色图，`vkCmdBeginRendering` → draw → `vkCmdEndRendering`。
- 不使用 RenderPass/Framebuffer；保存 `dynamic_rendering.ppm`。
- 需要 Vulkan 1.3 `dynamicRendering` 特性。

> 15-36 章以“共享框架 + 已有 demo/实验索引”为主：管线/顶点/描述符复用 `ch01`，内存复用 `ch06`，Image/layout/barrier 复用 `ch11`，RenderPass 复用 `ch12/13`，命令/同步/渲染循环复用 `ch01/ch03`。正文给出具体修改点和代码位置。

## 常见问题

- **找不到 `shaders/*.spv`**：确认从 `build/bin` 运行（或 exe 同目录下存在 `shaders/`），构建后 CMake 会复制。
- **Qt platform plugin "windows" not found**：设置 `QT_PLUGIN_PATH=D:/QT6/6.11.0/mingw_64/plugins`，或用 `windeployqt` 部署。
- **`0xC0000139` / libstdc++ 不匹配**：`D:/msys64/ucrt64/bin` 必须排在 Qt 的 bin 前面。
- **Validation Layer 未找到**：设置 `VK_LAYER_PATH=D:/VulkanSDK/1.4.341.1/Bin`。
- **`vkAcquireNextImageKHR: Semaphore must not be currently signaled`**：`VK_SUBOPTIMAL_KHR` 也是“成功获取”，不能直接 return；demo 已处理，详见第 01 章。

完整环境说明见 `../附录A-环境搭建与Demo运行.md`。
