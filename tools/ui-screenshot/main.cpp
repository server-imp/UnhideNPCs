#include "png_writer.hpp"
#include "software_renderer.hpp"

#include "hotkey.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "ui.hpp"
#include "unpc.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

namespace
{
    constexpr const char* kWindowTitle = "UnhideNPCs [ ALT+SHIFT+U ]";
    const char* const     kTabs[]      = {"Characters", "Limits", "Nametags", "Misc", "Players", "Hotkeys"};

    struct Options
    {
        std::string output      = "unhidenpcs-ui.png";
        std::string outDir      = ".";
        std::string tab         = "Characters";
        bool        allTabs     = false;
        bool        outputSet   = false;
        int         width       = 900;
        int         height      = 700;
        float       windowX     = 24.0f;
        float       windowY     = 24.0f;
        float       fontSize    = 14.0f;
        uint8_t     bgR         = 0x23;
        uint8_t     bgG         = 0x28;
        uint8_t     bgB         = 0x33;
        bool        transparent = false;
        bool        cropWindow  = false;
        std::string mode        = "injected";
        bool        listTabs    = false;
        bool        showHelp    = false;
    };

    void printUsage(const char* argv0)
    {
        std::cout << "Usage: " << argv0 << " [options]\n\n"
                  << "Renders the real UnhideNPCs ImGui overlay off-screen and writes PNG screenshot(s).\n\n"
                  << "Options:\n"
                  << "  -o, --output PATH       Output PNG path (default: unhidenpcs-ui.png)\n"
                  << "  -t, --tab NAME          Tab to show: Characters, Limits, Nametags, Misc, Players, Hotkeys\n"
                  << "                          (default: Characters)\n"
                  << "      --all-tabs          Render one screenshot per tab\n"
                  << "      --out-dir DIR       Directory for --all-tabs output (default: .)\n"
                  << "      --width N           Canvas width in pixels (default: 900)\n"
                  << "      --height N          Canvas height in pixels (default: 700)\n"
                  << "      --window-pos X,Y    Overlay window position in pixels (default: 24,24)\n"
                  << "      --font-size N       Overlay font size (default: 14)\n"
                  << "      --background COLOR  Background color as #RRGGBB (default: #232833)\n"
                  << "      --transparent       Use a transparent background instead of a solid color\n"
                  << "      --crop-window       Crop the screenshot to the UnhideNPCs window bounds\n"
                  << "      --mode NAME         injected, proxy, nexus or arcdps (default: injected)\n"
                  << "      --list-tabs         Print the available tab names and exit\n"
                  << "  -h, --help              Show this help\n";
    }

    bool parseColor(const std::string& value, uint8_t& r, uint8_t& g, uint8_t& b)
    {
        std::string hex = value;
        if (!hex.empty() && hex[0] == '#')
        {
            hex.erase(hex.begin());
        }
        if (hex.size() != 6)
        {
            return false;
        }
        char*               end = nullptr;
        const unsigned long rgb = std::strtoul(hex.c_str(), &end, 16);
        if (!end || *end != '\0')
        {
            return false;
        }
        r = static_cast<uint8_t>((rgb >> 16) & 0xFFu);
        g = static_cast<uint8_t>((rgb >> 8) & 0xFFu);
        b = static_cast<uint8_t>(rgb & 0xFFu);
        return true;
    }

    bool parseFloatPair(const std::string& value, float& a, float& b)
    {
        const auto comma = value.find(',');
        if (comma == std::string::npos)
        {
            return false;
        }
        try
        {
            size_t            used   = 0;
            const std::string first  = value.substr(0, comma);
            const std::string second = value.substr(comma + 1);
            a                        = std::stof(first, &used);
            if (used != first.size())
            {
                return false;
            }
            b = std::stof(second, &used);
            return used == second.size();
        }
        catch (...)
        {
            return false;
        }
    }

    bool parseArgs(const int argc, char** argv, Options& options)
    {
        auto needsValue = [&](const int index, const char* name) -> const char*
        {
            if (index + 1 >= argc)
            {
                std::cerr << "error: missing value for " << name << "\n";
                return nullptr;
            }
            return argv[index + 1];
        };

        for (int i = 1; i < argc; ++i)
        {
            const std::string arg = argv[i];
            if (arg == "-h" || arg == "--help")
            {
                options.showHelp = true;
            }
            else if (arg == "--list-tabs")
            {
                options.listTabs = true;
            }
            else if (arg == "--all-tabs")
            {
                options.allTabs = true;
            }
            else if (arg == "--transparent")
            {
                options.transparent = true;
            }
            else if (arg == "--crop-window")
            {
                options.cropWindow = true;
            }
            else if (arg == "-o" || arg == "--output")
            {
                const char* value = needsValue(i, arg.c_str());
                if (!value)
                {
                    return false;
                }
                options.output    = value;
                options.outputSet = true;
                ++i;
            }
            else if (arg == "-t" || arg == "--tab")
            {
                const char* value = needsValue(i, arg.c_str());
                if (!value)
                {
                    return false;
                }
                options.tab = value;
                ++i;
            }
            else if (arg == "--out-dir")
            {
                const char* value = needsValue(i, arg.c_str());
                if (!value)
                {
                    return false;
                }
                options.outDir = value;
                ++i;
            }
            else if (arg == "--width" || arg == "--height" || arg == "--font-size")
            {
                const char* value = needsValue(i, arg.c_str());
                if (!value)
                {
                    return false;
                }
                try
                {
                    if (arg == "--width")
                    {
                        options.width = std::stoi(value);
                    }
                    else if (arg == "--height")
                    {
                        options.height = std::stoi(value);
                    }
                    else
                    {
                        options.fontSize = std::stof(value);
                    }
                }
                catch (...)
                {
                    std::cerr << "error: invalid value for " << arg << ": " << value << "\n";
                    return false;
                }
                ++i;
            }
            else if (arg == "--window-pos")
            {
                const char* value = needsValue(i, arg.c_str());
                if (!value || !parseFloatPair(value, options.windowX, options.windowY))
                {
                    std::cerr << "error: invalid --window-pos, expected X,Y\n";
                    return false;
                }
                ++i;
            }
            else if (arg == "--background")
            {
                const char* value = needsValue(i, arg.c_str());
                if (!value || !parseColor(value, options.bgR, options.bgG, options.bgB))
                {
                    std::cerr << "error: invalid --background, expected #RRGGBB\n";
                    return false;
                }
                ++i;
            }
            else if (arg == "--mode")
            {
                const char* value = needsValue(i, arg.c_str());
                if (!value)
                {
                    return false;
                }
                options.mode = value;
                ++i;
            }
            else if (!arg.empty() && arg[0] != '-' && !options.outputSet)
            {
                options.output    = arg;
                options.outputSet = true;
            }
            else
            {
                std::cerr << "error: unknown option: " << arg << "\n";
                return false;
            }
        }

        if (options.width <= 0 || options.height <= 0)
        {
            std::cerr << "error: width and height must be positive\n";
            return false;
        }
        if (options.fontSize <= 0.0f)
        {
            std::cerr << "error: font size must be positive\n";
            return false;
        }
        return true;
    }

    std::string toLower(std::string value)
    {
        std::transform(value.begin(),
                       value.end(),
                       value.begin(),
                       [](const unsigned char c)
                       {
                           return static_cast<char>(std::tolower(c));
                       });
        return value;
    }

    const char* canonicalTab(const std::string& input)
    {
        const std::string lower = toLower(input);
        for (const char* tab : kTabs)
        {
            if (toLower(tab) == lower)
            {
                return tab;
            }
        }
        return nullptr;
    }

    std::string slugify(const std::string& value)
    {
        std::string out;
        for (const unsigned char c : value)
        {
            if (std::isalnum(c))
            {
                out.push_back(static_cast<char>(std::tolower(c)));
            }
            else if (!out.empty() && out.back() != '-')
            {
                out.push_back('-');
            }
        }
        while (!out.empty() && out.back() == '-')
        {
            out.pop_back();
        }
        return out;
    }

    void registerBoolHotkeys(fw::Settings& settings)
    {
        for (auto& variant : settings.settings())
        {
            std::visit(
                [&](auto&& setting)
                {
                    using T = std::decay_t<decltype(*setting)>;
                    if constexpr (std::is_same_v<T, fw::Setting<bool>>)
                    {
                        unpc::hotkeyManager.registerHotkey(setting->name(), setting->description());
                    }
                },
                variant);
        }
    }

    void initializeApplication(const Options& options)
    {
        unpc::settings.emplace(std::filesystem::path {});
        unpc::settings->profile().CharacterPriorityMode.set(1);
        unpc::logger.emplace("UnhideNPCs", std::filesystem::path {});

        unpc::playerList.emplace();
        PlayerListDigest sampleA {};
        sampleA[0] = 0x9f;
        sampleA[1] = 0x2c;
        sampleA[2] = 0x4a;
        sampleA[3] = 0x1b;
        PlayerListDigest sampleB {};
        sampleB[0] = 0x41;
        sampleB[1] = 0xab;
        sampleB[2] = 0x73;
        sampleB[3] = 0xe8;
        unpc::playerList->addDigest(sampleA, "Annoying guy", PlayerListAction::Hide, true, true);
        unpc::playerList->addDigest(sampleB, "Raid friend", PlayerListAction::Show, false, false);

        static MumbleLink mumbleLink {};
        std::memset(&mumbleLink, 0, sizeof(mumbleLink));
        unpc::mumbleLink = &mumbleLink;

        const std::string mode = toLower(options.mode);
        if (mode == "proxy")
        {
            unpc::mode = unpc::EMode::Proxy;
        }
        else if (mode == "nexus")
        {
            unpc::mode = unpc::EMode::Nexus;
        }
        else if (mode == "arcdps")
        {
            unpc::mode = unpc::EMode::ArcDps;
        }
        else
        {
            unpc::mode = unpc::EMode::Injected;
        }

        unpc::hotkeyManager.registerHotkey("ForceVisibility", "Force Visibility");
        unpc::hotkeyManager.registerHotkey("ToggleOverlay", "Alt. Overlay Toggle");
        unpc::hotkeyManager.registerHotkey("SwitchProfile", "Switches to the next profile");
        registerBoolHotkeys(*unpc::settings);
        registerBoolHotkeys(unpc::settings->profile());
    }

    void selectTab(const std::string& name)
    {
        if (!GImGui)
        {
            return;
        }

        ImGuiContext& g = *GImGui;
        for (int i = 0; i < g.TabBars.GetSize(); ++i)
        {
            ImGuiTabBar* tabBar = g.TabBars.GetByIndex(i);
            if (!tabBar)
            {
                continue;
            }
            for (int t = 0; t < tabBar->Tabs.Size; ++t)
            {
                const ImGuiTabItem& item = tabBar->Tabs[t];
                if (item.NameOffset < 0 || !tabBar->TabsNames.Buf.Data || item.NameOffset >= tabBar->TabsNames.Buf.Size)
                {
                    continue;
                }
                const char* tabName = tabBar->TabsNames.Buf.Data + item.NameOffset;
                if (name == tabName)
                {
                    if (tabBar->SelectedTabId != item.ID)
                    {
                        tabBar->NextSelectedTabId = item.ID;
                    }
                    return;
                }
            }
        }
    }

    void renderOneFrame(const Options& options, const ImVec2 displaySize)
    {
        ImGuiIO& io                = ImGui::GetIO();
        io.DisplaySize             = displaySize;
        io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
        io.DeltaTime               = 1.0f / 60.0f;
        io.MousePos                = ImVec2(-FLT_MAX, -FLT_MAX);

        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(options.windowX, options.windowY), ImGuiCond_Always);
        ui::renderWindow();
        ImGui::Render();
    }

    void renderTabToPng(const Options& options, const std::string& tab, const std::string& outputPath)
    {
        unpc_ui_preview::Texture atlas {};
        std::vector<uint8_t>     pixels;
        ImDrawData*              drawData = nullptr;

        ImGui::CreateContext();
        ImGuiIO& io                          = ImGui::GetIO();
        io.IniFilename                       = nullptr;
        io.LogFilename                       = nullptr;
        io.ConfigWindowsMoveFromTitleBarOnly = true;
        io.Fonts->Clear();
        ImFontConfig fontConfig {};
        fontConfig.SizePixels = options.fontSize;
        io.FontDefault        = io.Fonts->AddFontDefault(&fontConfig);
        io.Fonts->Build();

        unsigned char* alphaPixels = nullptr;
        int            atlasWidth  = 0;
        int            atlasHeight = 0;
        io.Fonts->GetTexDataAsAlpha8(&alphaPixels, &atlasWidth, &atlasHeight);
        io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(1)));
        atlas.width  = atlasWidth;
        atlas.height = atlasHeight;
        if (alphaPixels && atlasWidth > 0 && atlasHeight > 0)
        {
            atlas.alpha.assign(alphaPixels,
                               alphaPixels + static_cast<size_t>(atlasWidth) * static_cast<size_t>(atlasHeight));
        }

        ui::labelOffset = -1.0f;
        ui::fieldWidth  = -1.0f;
        ui::applyTheme();

        const ImVec2 displaySize(static_cast<float>(options.width), static_cast<float>(options.height));

        // Let ImGui create the window/tab bar and settle the auto-sized width.
        for (int i = 0; i < 4; ++i)
        {
            renderOneFrame(options, displaySize);
        }

        selectTab(tab);

        for (int i = 0; i < 5; ++i)
        {
            renderOneFrame(options, displaySize);
            if (i == 4)
            {
                drawData = ImGui::GetDrawData();
            }
        }

        int cropX = 0;
        int cropY = 0;
        int cropW = options.width;
        int cropH = options.height;
        if (options.cropWindow)
        {
            if (const ImGuiWindow* window = ImGui::FindWindowByName(kWindowTitle))
            {
                const int x1 = std::max(0, static_cast<int>(std::floor(window->Pos.x)) - 1);
                const int y1 = std::max(0, static_cast<int>(std::floor(window->Pos.y)) - 1);
                const int x2 = std::min(options.width, static_cast<int>(std::ceil(window->Pos.x + window->Size.x)) + 1);
                const int y2 =
                    std::min(options.height, static_cast<int>(std::ceil(window->Pos.y + window->Size.y)) + 1);
                if (x2 > x1 && y2 > y1)
                {
                    cropX = x1;
                    cropY = y1;
                    cropW = x2 - x1;
                    cropH = y2 - y1;
                }
            }
        }

        std::vector<uint8_t> rgba;
        unpc_ui_preview::renderImGui(drawData,
                                     options.width,
                                     options.height,
                                     atlas,
                                     options.bgR,
                                     options.bgG,
                                     options.bgB,
                                     options.transparent,
                                     rgba);

        ImGui::DestroyContext();

        if (cropW != options.width || cropH != options.height)
        {
            std::vector<uint8_t> cropped(static_cast<size_t>(cropW) * static_cast<size_t>(cropH) * 4u);
            for (int y = 0; y < cropH; ++y)
            {
                const auto* src =
                    rgba.data()
                    + (static_cast<size_t>(cropY + y) * static_cast<size_t>(options.width) + static_cast<size_t>(cropX))
                          * 4u;
                auto* dst = cropped.data() + static_cast<size_t>(y) * static_cast<size_t>(cropW) * 4u;
                std::copy(src, src + static_cast<size_t>(cropW) * 4u, dst);
            }
            rgba.swap(cropped);
        }

        const std::filesystem::path path(outputPath);
        if (path.has_parent_path())
        {
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
        }
        unpc_ui_preview::writePng(outputPath, cropW, cropH, rgba);
        std::cout << "Wrote " << outputPath << " (" << cropW << "x" << cropH << ", tab: " << tab << ")\n";
    }
} // namespace

int main(const int argc, char** argv)
{
    Options options;
    if (!parseArgs(argc, argv, options))
    {
        return 2;
    }

    if (options.showHelp)
    {
        printUsage(argv[0]);
        return 0;
    }

    if (options.listTabs)
    {
        for (const char* tab : kTabs)
        {
            std::cout << tab << "\n";
        }
        return 0;
    }

    const char* selectedTab = canonicalTab(options.tab);
    if (!selectedTab)
    {
        std::cerr << "error: unknown tab \"" << options.tab << "\". Available tabs:";
        for (const char* tab : kTabs)
        {
            std::cerr << " " << tab;
        }
        std::cerr << "\n";
        return 2;
    }

    initializeApplication(options);

    if (!options.allTabs)
    {
        renderTabToPng(options, selectedTab, options.output);
        return 0;
    }

    std::filesystem::path prefix;
    if (options.outputSet)
    {
        prefix = std::filesystem::path(options.output);
        prefix.replace_extension();
    }
    else
    {
        prefix = std::filesystem::path(options.outDir) / "unhidenpcs";
    }

    for (const char* tab : kTabs)
    {
        const std::string filename = prefix.string() + "-" + slugify(tab) + ".png";
        renderTabToPng(options, tab, filename);
    }

    return 0;
}
