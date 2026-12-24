#ifndef UNPC_UI_PREVIEW_UTIL_HPP
#define UNPC_UI_PREVIEW_UTIL_HPP
#pragma once

#include <string>

namespace util
{
    inline std::string getStartupArgValue(const std::string&)
    {
        return {};
    }

    inline std::string getFileName(const char* path)
    {
        std::string s     = path ? path : "";
        const auto  slash = s.find_last_of("/\\");
        return slash == std::string::npos ? s : s.substr(slash + 1);
    }
} // namespace util

#endif
