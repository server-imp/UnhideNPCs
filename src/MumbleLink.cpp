#include "MumbleLink.hpp"

#include "nlohmann/json.hpp"

nlohmann::json MumbleLink::getIdentity() const
{
    auto string = util::wstringToString(identity);
    return nlohmann::json::parse(string);
}

float MumbleLink::getFov() const
{
    static auto cachedFov = 1.222f;
    static u64  lastUpdate {};

    if (GetTickCount64() - lastUpdate < 1000)
    {
        return cachedFov;
    }

    lastUpdate = GetTickCount64();
    auto json  = getIdentity();
    if (json.contains("fov") && json["fov"].is_number())
    {
        cachedFov = json["fov"].get<float>();
    }

    return cachedFov;
}
