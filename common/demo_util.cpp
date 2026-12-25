#include "demo_util.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QString>

#include <stdexcept>

namespace demo {

std::vector<char> readFile(const std::string& path)
{
    QFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::ReadOnly)) {
        throw std::runtime_error("Failed to open file: " + path);
    }

    const QByteArray data = file.readAll();
    return std::vector<char>(data.begin(), data.end());
}

std::string shaderPath(const std::string& name)
{
    // 每个 target 的 SPIR-V 复制到 <exe_dir>/shaders/<target>/，
    // 避免多个章节共享同名 shader 时互相覆盖。
    const QString targetName = QFileInfo(QCoreApplication::applicationFilePath()).baseName();
    const QString path = QCoreApplication::applicationDirPath()
        + "/shaders/" + targetName
        + "/" + QString::fromStdString(name);
    return path.toStdString();
}

std::string resultToString(vk::Result result)
{
    switch (result) {
    case vk::Result::eSuccess:                 return "VK_SUCCESS";
    case vk::Result::eNotReady:                return "VK_NOT_READY";
    case vk::Result::eTimeout:                 return "VK_TIMEOUT";
    case vk::Result::eEventSet:                return "VK_EVENT_SET";
    case vk::Result::eEventReset:              return "VK_EVENT_RESET";
    case vk::Result::eIncomplete:              return "VK_INCOMPLETE";
    case vk::Result::eErrorOutOfHostMemory:    return "VK_ERROR_OUT_OF_HOST_MEMORY";
    case vk::Result::eErrorOutOfDeviceMemory:  return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
    case vk::Result::eErrorInitializationFailed: return "VK_ERROR_INITIALIZATION_FAILED";
    case vk::Result::eErrorDeviceLost:         return "VK_ERROR_DEVICE_LOST";
    case vk::Result::eErrorMemoryMapFailed:    return "VK_ERROR_MEMORY_MAP_FAILED";
    case vk::Result::eErrorLayerNotPresent:    return "VK_ERROR_LAYER_NOT_PRESENT";
    case vk::Result::eErrorExtensionNotPresent:return "VK_ERROR_EXTENSION_NOT_PRESENT";
    case vk::Result::eErrorFeatureNotPresent:  return "VK_ERROR_FEATURE_NOT_PRESENT";
    case vk::Result::eErrorIncompatibleDriver: return "VK_ERROR_INCOMPATIBLE_DRIVER";
    case vk::Result::eErrorTooManyObjects:     return "VK_ERROR_TOO_MANY_OBJECTS";
    case vk::Result::eErrorFormatNotSupported: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
    case vk::Result::eErrorFragmentedPool:     return "VK_ERROR_FRAGMENTED_POOL";
    case vk::Result::eErrorOutOfPoolMemory:    return "VK_ERROR_OUT_OF_POOL_MEMORY";
    case vk::Result::eErrorSurfaceLostKHR:     return "VK_ERROR_SURFACE_LOST_KHR";
    case vk::Result::eErrorNativeWindowInUseKHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
    case vk::Result::eSuboptimalKHR:           return "VK_SUBOPTIMAL_KHR";
    case vk::Result::eErrorOutOfDateKHR:       return "VK_ERROR_OUT_OF_DATE_KHR";
    default:                                   return "VK_RESULT_" + std::to_string(static_cast<int>(result));
    }
}

} // namespace demo
