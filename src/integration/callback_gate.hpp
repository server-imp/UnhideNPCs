#ifndef UNHIDENPCS_CALLBACK_GATE_HPP
#define UNHIDENPCS_CALLBACK_GATE_HPP
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

// Guards callbacks that are invoked by a host (Nexus, ArcDPS). Hosts may keep calling a callback
// after it has been deregistered, e.g. from a cached pointer, so the addon state may only be
// created before the gate is opened and destroyed after it has been closed and drained.
namespace callback_gate
{
    inline std::atomic_bool     isOpen {};
    inline std::atomic_uint32_t active {};

    inline void open()
    {
        isOpen.store(true);
    }

    inline void close()
    {
        isOpen.store(false);
    }

    // Waits for running callbacks to return. Only meaningful after close().
    inline bool drain(const std::chrono::milliseconds timeout = std::chrono::milliseconds(5000))
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (active.load() != 0)
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    // Must be the first local of a callback, which has to return right away if it evaluates to false.
    class Scope
    {
    public:
        Scope()
        {
            // Count first, then check: close() followed by drain() can not miss us.
            active.fetch_add(1);
            _entered = isOpen.load();
        }

        ~Scope()
        {
            active.fetch_sub(1);
        }

        Scope(const Scope&)            = delete;
        Scope& operator=(const Scope&) = delete;

        explicit operator bool() const
        {
            return _entered;
        }

    private:
        bool _entered {};
    };
} // namespace callback_gate

#endif // UNHIDENPCS_CALLBACK_GATE_HPP
