#pragma once

#include <vulkan/vulkan.hpp>

#include <string>
#include <vector>

namespace demo {

// 读取整个文件；失败时抛 std::runtime_error。
std::vector<char> readFile(const std::string& path);

// 返回 <exe_dir>/shaders/<name>，构建时 CMake 会把 .spv 复制到那里。
std::string shaderPath(const std::string& name);

// 把 vk::Result 转成可读字符串，方便日志。
std::string resultToString(vk::Result result);

} // namespace demo
