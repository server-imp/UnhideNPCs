#ifndef UNPC_UI_PREVIEW_FW_HPP
#define UNPC_UI_PREVIEW_FW_HPP
#pragma once

// Lightweight replacement for fw.hpp for the screenshot tool. It implements the
// parts of fw::Settings and the hook types referenced by the UI translation
// units, without pulling in Windows/D3D11/MinHook dependencies.

#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include <windows.h>

namespace memory
{
    struct Handle
    {
    };

    struct Module
    {
    };

    struct Detour
    {
    };

    namespace hooks
    {
        struct D3D11
        {
            [[nodiscard]] HWND hWnd() const
            {
                return nullptr;
            }

            [[nodiscard]] void* device() const
            {
                return nullptr;
            }

            [[nodiscard]] void* context() const
            {
                return nullptr;
            }
        };

        struct WndProc
        {
            explicit WndProc(HWND) {}

            template<typename F>
            void addCallback(F&&)
            {
            }

            bool enable()
            {
                return true;
            }

            bool enabled() const
            {
                return true;
            }

            bool disable()
            {
                return true;
            }
        };
    } // namespace hooks
} // namespace memory

namespace fw
{
    class Settings;

    template<typename T>
    class Setting;

    using SettingVariant =
        std::variant<std::unique_ptr<Setting<int>>, std::unique_ptr<Setting<float>>, std::unique_ptr<Setting<bool>>>;
    using SettingRefVariant = std::variant<Setting<int>*, Setting<float>*, Setting<bool>*>;

    using OnSettingChangedFn = void (*)(SettingRefVariant&);

    template<typename T>
    class Setting
    {
    protected:
        Settings* _owner {};

        std::atomic<T> _value {};
        std::atomic<T> _default {};
        std::string    _name {};
        std::string    _description {};

        std::function<void(SettingRefVariant&)> _onChanged {};
        std::function<void(std::atomic<T>&)>    _validator {};

    public:
        virtual ~Setting() = default;

        Setting(Settings* owner, T value, std::string name, std::string description)
            : _owner(owner), _value(value), _default(value), _name(std::move(name)),
              _description(std::move(description))
        {
        }

        [[nodiscard]] const std::string& name() const
        {
            return _name;
        }

        [[nodiscard]] const std::string& description() const
        {
            return _description;
        }

        T set(T value, bool = true)
        {
            _value.store(value, std::memory_order_relaxed);

            if (_validator)
            {
                _validator(_value);
            }

            if (_onChanged)
            {
                auto refVariant = SettingRefVariant(this);
                _onChanged(refVariant);
            }

            return _value.load(std::memory_order_relaxed);
        }

        [[nodiscard]] T get() const
        {
            return _value.load(std::memory_order_relaxed);
        }

        [[nodiscard]] T defaultValue() const
        {
            return _default.load(std::memory_order_relaxed);
        }

        // Copies only the value: does not validate, save or trigger the change callback.
        void copyValueFrom(const Setting& other)
        {
            _value.store(other.get(), std::memory_order_relaxed);
        }

        Setting& onChanged(const OnSettingChangedFn callback)
        {
            _onChanged = callback;
            return *this;
        }

        Setting& validator(const std::function<void(std::atomic<T>&)>& callback)
        {
            _validator = callback;
            return *this;
        }
    };

    class Settings
    {
    protected:
        Settings* _owner {};

        std::string                            _name {};
        std::vector<SettingVariant>            _settings {};
        std::vector<std::unique_ptr<Settings>> _children {};

        mutable std::mutex    _childrenMutex {};
        std::mutex            _mutex {};
        bool                  _needSave = false;
        bool                  _loaded   = false;
        std::filesystem::path _filePath;

        template<typename T, typename... Args>
        Setting<T>& add(Args&&... args)
        {
            auto        ptr = std::make_unique<Setting<T>>(this, std::forward<Args>(args)...);
            Setting<T>& ref = *ptr;
            _settings.emplace_back(std::move(ptr));
            return ref;
        }

        template<typename T, typename... Args>
        T& addChild(Args&&... args)
        {
            static_assert(std::is_base_of_v<Settings, T>, "Child must derive from Settings");
            auto ptr = std::make_unique<T>(std::forward<Args>(args)...);
            T&   ref = *ptr;
            _children.emplace_back(std::move(ptr));
            return ref;
        }

        void appendChild(std::unique_ptr<Settings> child)
        {
            _children.push_back(std::move(child));
        }

        bool retireChild(const std::string& name)
        {
            return std::erase_if(_children,
                                 [&](const auto& child)
                                 {
                                     return child->name() == name;
                                 })
                 > 0;
        }

        [[nodiscard]] std::vector<Settings*> childPointers() const
        {
            std::vector<Settings*> result;
            for (const auto& child : _children)
            {
                result.push_back(child.get());
            }
            return result;
        }

        virtual std::unique_ptr<Settings> createChild(const std::string& name)
        {
            return std::make_unique<Settings>(this, name);
        }

    public:
        virtual ~Settings() = default;

        explicit Settings(Settings* owner = nullptr, std::string name = "", std::filesystem::path filePath = "")
            : _owner(owner), _name(std::move(name)), _loaded(true), _filePath(std::move(filePath))
        {
        }

        void needSave() {}

        void save(bool = false) {}

        void load() {}

        void copyValuesFrom(const Settings& other)
        {
            for (auto& setting : _settings)
            {
                std::visit(
                    [&other](auto& target)
                    {
                        for (const auto& candidate : other._settings)
                        {
                            const auto* source = std::get_if<std::decay_t<decltype(target)>>(&candidate);
                            if (source && (*source)->name() == target->name())
                            {
                                target->copyValueFrom(**source);
                                return;
                            }
                        }
                    },
                    setting);
            }
        }

        [[nodiscard]] bool loaded() const
        {
            return _loaded;
        }

        [[nodiscard]] std::string name() const
        {
            return _name;
        }

        void setName(const std::string& name)
        {
            _name = name;
        }

        std::vector<SettingVariant>& settings()
        {
            return _settings;
        }

        [[nodiscard]] size_t childCount() const
        {
            return _children.size();
        }

        [[nodiscard]] std::string childName(const size_t index) const
        {
            return index < _children.size() ? _children[index]->name() : std::string {};
        }

        [[nodiscard]] std::vector<std::string> childNames() const
        {
            std::vector<std::string> result;
            for (const auto& child : _children)
            {
                result.push_back(child->name());
            }
            return result;
        }
    };
} // namespace fw

#endif
