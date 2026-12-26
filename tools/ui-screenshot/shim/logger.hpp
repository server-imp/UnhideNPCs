#ifndef UNPC_UI_PREVIEW_LOGGER_HPP
#define UNPC_UI_PREVIEW_LOGGER_HPP
#pragma once

#include <filesystem>
#include <string>

namespace logging
{
    enum class LogLevel
    {
        Debug,
        Info,
        Warning,
        Error
    };

    class Logger
    {
    public:
        Logger() = default;

        explicit Logger(const std::string&, const std::filesystem::path&, LogLevel = LogLevel::Debug, bool = false) {}

        void setLevel(LogLevel) {}

        [[nodiscard]] LogLevel level() const
        {
            return LogLevel::Debug;
        }

        bool setConsole(bool)
        {
            return true;
        }
    };
} // namespace logging

#define LOG_DBG(...)     ((void)0)
#define LOG_INFO(...)    ((void)0)
#define LOG_WARN(...)    ((void)0)
#define LOG_ERR(...)     ((void)0)

#define LOG_THREAD(what) ((void)0)

#endif
