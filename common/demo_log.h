#pragma once

#include <chrono>
#include <iostream>
#include <string>

namespace demo {

inline void log(const std::string& message)
{
    std::cout << message << std::endl;
}

inline void logError(const std::string& message)
{
    std::cerr << message << std::endl;
}

inline void logStep(int step, const std::string& message)
{
    std::cout << "[init " << step << "] " << message << std::endl;
}

// 简单的耗时打印：只在需要时构造，作用域结束时输出。
class ScopedTimer
{
public:
    explicit ScopedTimer(std::string label)
        : m_label(std::move(label))
        , m_start(std::chrono::steady_clock::now())
    {
    }

    ~ScopedTimer()
    {
        const auto end = std::chrono::steady_clock::now();
        const auto ms = std::chrono::duration_cast<std::chrono::microseconds>(end - m_start).count() / 1000.0;
        std::cout << "[time] " << m_label << ": " << ms << " ms" << std::endl;
    }

private:
    std::string m_label;
    std::chrono::steady_clock::time_point m_start;
};

} // namespace demo
