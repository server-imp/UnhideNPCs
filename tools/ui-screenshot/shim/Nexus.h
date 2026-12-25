#ifndef UNPC_SCREENSHOT_SHIM_NEXUS_H
#define UNPC_SCREENSHOT_SHIM_NEXUS_H
#pragma once

#ifndef __declspec
#define __declspec(x)
#endif

struct AddonDefinition
{
};

struct AddonAPI
{
    struct
    {
        void (*SendAlert)(const char* message);
    } UI;
};

#endif // UNPC_SCREENSHOT_SHIM_NEXUS_H
