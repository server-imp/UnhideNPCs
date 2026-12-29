#include "ui.hpp"

#include "MumbleLink.hpp"
#include "hook.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "integration/nexus.hpp"
#include "unpc.hpp"

#include <shellapi.h>
#include <version.hpp>

namespace
{
    constexpr size_t CheckboxGroupColumns = 3;

    // All checkbox groups inside one settings window share a single column layout so the
    // checkboxes align vertically across groups. Each frame we track the widest entry label
    // rendered by any group; the all-time maximum becomes the shared label column for every
    // group. Spacing is only spread for multi-column groups, so single-item groups stay
    // aligned with their column counterpart.
    float checkboxGroupMaxLabelWidth             = 0.0f;
    float checkboxGroupCurrentFrameMaxLabelWidth = 0.0f;
    int   checkboxGroupLastFrame                 = -1;

    // The window's content is laid out on a fixed column (label + field). We cache the total
    // horizontal extent needed on each frame so the window can auto-size its width; the window
    // height is fixed by ui.cpp.
    float lastContentWidth = 0.0f;

    void beginCheckboxGroupFrame()
    {
        const int frame = ImGui::GetFrameCount();
        if (frame == checkboxGroupLastFrame)
        {
            return;
        }

        if (checkboxGroupCurrentFrameMaxLabelWidth > checkboxGroupMaxLabelWidth)
        {
            checkboxGroupMaxLabelWidth = checkboxGroupCurrentFrameMaxLabelWidth;
        }
        checkboxGroupCurrentFrameMaxLabelWidth = 0.0f;
        checkboxGroupLastFrame                 = frame;
    }

    float checkboxGroupColumnSpacing(const float maxLabelWidth)
    {
        return maxLabelWidth + ImGui::GetStyle().ItemSpacing.x * 2.0f + ImGui::GetFrameHeight();
    }

    struct WindowBounds
    {
        ImVec2 min;
        ImVec2 max;
    };

    WindowBounds currentWindowBounds()
    {
        const ImVec2 min  = ImGui::GetWindowPos();
        const ImVec2 size = ImGui::GetWindowSize();
        return {min, ImVec2(min.x + size.x, min.y + size.y)};
    }

    void positionNextPopupInBounds(const WindowBounds& bounds, const ImVec2& popupSize)
    {
        if (popupSize.x <= 0.0f || popupSize.y <= 0.0f)
        {
            // Size is not known before the first frame; center with ImGui's pivot so the
            // initial popup size still lands in the middle of the window.
            ImGui::SetNextWindowPos(ImVec2((bounds.min.x + bounds.max.x) * 0.5f, (bounds.min.y + bounds.max.y) * 0.5f),
                                    ImGuiCond_Always,
                                    ImVec2(0.5f, 0.5f));
            return;
        }

        ImVec2      pos((bounds.min.x + bounds.max.x - popupSize.x) * 0.5f,
                        (bounds.min.y + bounds.max.y - popupSize.y) * 0.5f);
        const float maxX = std::max(bounds.min.x, bounds.max.x - popupSize.x);
        const float maxY = std::max(bounds.min.y, bounds.max.y - popupSize.y);
        pos.x            = std::clamp(pos.x, bounds.min.x, maxX);
        pos.y            = std::clamp(pos.y, bounds.min.y, maxY);
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    }
} // namespace

float ui::contentWidth()
{
    // Fall back to a sensible default on the first frame(s) before renderOptions has run.
    return lastContentWidth > 0.0f ? lastContentWidth : ImGui::GetFontSize() * 22.0f;
}

void ui::tooltip(const char* text)
{
    if (!ImGui::IsItemHovered())
    {
        return;
    }

    ImGui::BeginTooltip();
    ImGui::TextUnformatted(text);
    ImGui::EndTooltip();
}

bool ui::checkbox(const char* label, const char* id, bool& value, const char* tip)
{
    const float initialCursorX = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", label);
    tooltip(tip);
    ImGui::SameLine();
    ImGui::SetCursorPosX(initialCursorX + labelOffset);
    return ImGui::Checkbox(id, &value);
}

ui::CheckboxGroupEntry::CheckboxGroupEntry(const char* label, const char* tooltip, bool* value, bool* changed)
    : label(label), tooltip(tooltip), value(value), changed(changed)
{
}

bool ui::checkboxGroup(const char* label, const char* tooltip, const std::vector<CheckboxGroupEntry>& items)
{
    const size_t count = items.size();

    if (count == 0)
    {
        return false;
    }

    beginCheckboxGroupFrame();

    // Track the widest entry label rendered in the settings window so all groups share the same column spacing.
    float groupLabelWidth = 0.0f;
    for (const auto& item : items)
    {
        if (!item.label)
        {
            continue;
        }

        const float labelWidth = ImGui::CalcTextSize(item.label).x;
        if (labelWidth > groupLabelWidth)
        {
            groupLabelWidth = labelWidth;
        }
    }

    if (groupLabelWidth > checkboxGroupCurrentFrameMaxLabelWidth)
    {
        checkboxGroupCurrentFrameMaxLabelWidth = groupLabelWidth;
    }

    float maxLabelWidth = checkboxGroupMaxLabelWidth;
    if (groupLabelWidth > maxLabelWidth)
    {
        maxLabelWidth = groupLabelWidth;
    }
    if (checkboxGroupCurrentFrameMaxLabelWidth > maxLabelWidth)
    {
        maxLabelWidth = checkboxGroupCurrentFrameMaxLabelWidth;
    }

    if (count == 1)
    {
        if (label)
        {
            ImGui::TextUnformatted(label);
            if (tooltip)
            {
                ui::tooltip(tooltip);
            }
        }

        char id[32];
        snprintf(id, sizeof(id), "##%p", static_cast<void*>(items[0].value));
        const auto result = ui::checkbox(items[0].label, id, *items[0].value, items[0].tooltip);
        if (result)
        {
            *items[0].changed = true;
        }
        return result;
    }

    const ImVec2 initialCursorPos = ImGui::GetCursorPos();
    const ImVec2 initialScreenPos = ImGui::GetCursorScreenPos();
    const ImVec2 spacing          = ImGui::GetStyle().ItemSpacing;
    const float  checkBoxSize     = ImGui::GetFrameHeight();
    const float  rowHeight        = spacing.y + checkBoxSize;
    const float  borderInset      = spacing.x;
    const float  firstCheckboxX   = borderInset + maxLabelWidth + spacing.x;

    float columnSpacing = checkboxGroupColumnSpacing(maxLabelWidth);
    if (CheckboxGroupColumns > 1)
    {
        // Spread the columns across the full content width (but never closer than the
        // label-based spacing) so multi-column groups line up with single-item groups.
        const float contentWidth = ui::labelOffset + ui::fieldWidth;
        const float spreadSpacing =
            (contentWidth - borderInset - firstCheckboxX - checkBoxSize) / static_cast<float>(CheckboxGroupColumns - 1);
        if (spreadSpacing > columnSpacing)
        {
            columnSpacing = spreadSpacing;
        }
    }

    float headerHeight = 0.0f;
    if (label)
    {
        ImGui::TextUnformatted(label);
        if (tooltip)
        {
            ui::tooltip(tooltip);
        }
        headerHeight = ImGui::GetTextLineHeight() + spacing.y;
    }

    auto result = false;

    const float rowsStartY = initialCursorPos.y + headerHeight;
    for (size_t i = 0; i < count; ++i)
    {
        const size_t column = i % CheckboxGroupColumns;
        const size_t row    = i / CheckboxGroupColumns;

        const auto& item = items[i];

        const float y = rowsStartY + static_cast<float>(row) * rowHeight;
        const float x = initialCursorPos.x + firstCheckboxX + static_cast<float>(column) * columnSpacing;

        if (item.label)
        {
            const ImVec2 labelSize = ImGui::CalcTextSize(item.label);
            const float  labelX    = x - spacing.x - labelSize.x;

            ImGui::SetCursorPos(ImVec2(labelX, y + ImGui::GetStyle().FramePadding.y));
            ImGui::TextUnformatted(item.label);
            if (item.tooltip)
            {
                ui::tooltip(item.tooltip);
            }
        }

        ImGui::SetCursorPos(ImVec2(x, y));
        char id[32];
        snprintf(id, sizeof(id), "##%p", static_cast<void*>(item.value));

        if (ImGui::Checkbox(id, item.value))
        {
            *item.changed = true;
            result        = true;
        }
    }

    const size_t totalRows = (count + CheckboxGroupColumns - 1) / CheckboxGroupColumns;

    const float  rowsStartScreenY = initialScreenPos.y + headerHeight;
    const ImVec2 groupMin(initialScreenPos.x, rowsStartScreenY - spacing.y);
    const ImVec2 groupMax(initialScreenPos.x + ui::labelOffset + ui::fieldWidth,
                          rowsStartScreenY + static_cast<float>(totalRows) * rowHeight);

    ImVec4 borderColor = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
    borderColor.x += 0.12f;
    borderColor.y += 0.12f;
    borderColor.z += 0.12f;
    borderColor.w = 1.0f;

    const bool  hovered        = ImGui::IsMouseHoveringRect(groupMin, groupMax);
    const ImU32 borderColorU32 = hovered ? ImGui::GetColorU32(ImGuiCol_ButtonHovered) : ImGui::GetColorU32(borderColor);

    ImGui::GetWindowDrawList()->AddRect(groupMin, groupMax, borderColorU32, ImGui::GetStyle().ChildRounding);

    // Move cursor below entire group with a small gap before the next widget
    ImGui::SetCursorPos(ImVec2(initialCursorPos.x, rowsStartY + static_cast<float>(totalRows) * rowHeight + spacing.y));

    return result;
}

bool
ui::combo(const char* label, const char* id, int& value, const char* const* items, const size_t count, const char* tip)
{
    const float initialCursorX = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", label);
    tooltip(tip);
    ImGui::SameLine();
    ImGui::SetCursorPosX(initialCursorX + labelOffset);
    ImGui::PushItemWidth(fieldWidth);
    const bool result = ImGui::Combo(id, &value, items, static_cast<int32_t>(count));
    ImGui::PopItemWidth();
    return result;
}

bool ui::sliderInt(const char*   label,
                   const char*   id,
                   int32_t&      value,
                   const int32_t min,
                   const int32_t max,
                   const char*   fmt,
                   const char*   tip)
{
    const float initialCursorX = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", label);
    tooltip(tip);
    ImGui::SameLine();
    ImGui::SetCursorPosX(initialCursorX + labelOffset);
    ImGui::PushItemWidth(fieldWidth);
    const bool result = ImGui::SliderInt(id, &value, min, max, fmt);
    ImGui::PopItemWidth();
    return result;
}

bool ui::sliderFloat(
    const char* label, const char* id, float& value, const float min, const float max, const char* fmt, const char* tip)
{
    const float initialCursorX = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", label);
    tooltip(tip);
    ImGui::SameLine();
    ImGui::SetCursorPosX(initialCursorX + labelOffset);
    ImGui::PushItemWidth(fieldWidth);
    const bool result = ImGui::SliderFloat(id, &value, min, max, fmt);
    ImGui::PopItemWidth();
    return result;
}

bool ui::button(const char* label)
{
    return ImGui::Button(label, {labelOffset + fieldWidth, 30});
}

bool ui::textbox(const char* tag, char* buffer, const size_t bufferSize)
{
    ImGui::PushItemWidth(labelOffset + fieldWidth);
    const auto result = ImGui::InputText(tag, buffer, bufferSize);
    ImGui::PopItemWidth();
    return result;
}

bool ui::textboxButton(const char* tag, const char* hint, char* buffer, const size_t bufferSize, const char* buttonText)
{
    const float initialCursorX = ImGui::GetCursorPosX();
    const auto  width          = labelOffset - ImGui::GetStyle().ItemSpacing.x;
    ImGui::PushItemWidth(width);
    ImGui::InputTextWithHint(tag, hint, buffer, bufferSize);
    ImGui::PopItemWidth();
    tooltip(hint);
    ImGui::SameLine();
    ImGui::SetCursorPosX(initialCursorX + width + ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button(buttonText, {fieldWidth, 30}))
    {
        return true;
    }

    return false;
}

void ui::separatorText(const char* text)
{
    const ImGuiStyle& style = ImGui::GetStyle();

    const float fullWidth  = ImGui::GetContentRegionAvail().x;
    const float textWidth  = ImGui::CalcTextSize(text).x;
    const float lineHeight = ImGui::GetTextLineHeight();

    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    ImDrawList*  draw   = ImGui::GetWindowDrawList();

    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_ButtonHovered);
    const ImU32 lineColor = ImGui::GetColorU32(ImGuiCol_Separator);

    draw->AddText(cursor, textColor, text);

    const float textEndX   = cursor.x + textWidth;
    const float lineY      = cursor.y + lineHeight * 0.5f;
    const float lineStartX = textEndX + style.ItemSpacing.x;

    if (lineStartX < cursor.x + fullWidth)
    {
        draw->AddLine(ImVec2(lineStartX, lineY), ImVec2(cursor.x + fullWidth, lineY), lineColor);
    }

    ImGui::Dummy(ImVec2(textWidth, lineHeight));
}

bool ui::textLink(const char* label, const bool centered)
{
    const ImVec2 textSize = ImGui::CalcTextSize(label);
    const float  startX   = ImGui::GetCursorPosX();

    if (centered)
    {
        const float avail = ImGui::GetContentRegionAvail().x;
        ImGui::SetCursorPosX(startX + (avail - textSize.x) * 0.5f);
    }

    const ImVec2 pos = ImGui::GetCursorScreenPos();

    ImGui::InvisibleButton(label, textSize);
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked();

    const ImU32 color = ImGui::GetColorU32(hovered ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered);

    ImGui::GetWindowDrawList()->AddText(pos, color, label);

    if (hovered)
    {
        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(pos.x, pos.y + textSize.y), ImVec2(pos.x + textSize.x, pos.y + textSize.y), color, 1.0f);
    }

    return clicked;
}

void ui::errorText(const char* text, bool& trigger, const size_t displayTime = 5000)
{
    static std::unordered_map<const char*, uint64_t> _errors {};

    const auto currentTick = GetTickCount64();

    if (!trigger)
    {
        if (const auto it = _errors.find(text); it != _errors.end())
        {
            if (currentTick - it->second < displayTime)
            {
                goto render;
            }
        }

        return;
    }

    _errors[text] = currentTick;
    trigger       = false;

render:
    ImGui::TextColored({0.9f, 0.35f, 0.35f, 1.0f}, "%s", text);
}

static const char* ranks[] = {"Normal", "Veteran", "Elite", "Champion", "Legendary"};
static const char* modes[] = {"Both", "Attackable", "Non-Attackable"};

static const char* instanceModes[] = {"Always On", "Disabled in instances", "Instances only"};

static const char* characterPriorityModes[] = {"Original", "Custom"};

static std::vector<std::string> profileOptions {};

static void renderProfileOptions()
{
    static char   profileNameBuffer[64] {};
    static bool   profileNameIsNew = false;
    static bool   profileNameError = false;
    static ImVec2 removePopupSize {};
    static ImVec2 renamePopupSize {};
    static ImVec2 resetPopupSize {};
    int           selected = unpc::settings->ActiveProfile.get();

    if (profileOptions.empty())
    {
        profileOptions = unpc::settings->childNames();
    }

    const ImGuiStyle& style             = ImGui::GetStyle();
    const float       initialCursorX    = ImGui::GetCursorPosX();
    const float       profileLabelWidth = ImGui::CalcTextSize("Profile").x;
    const float       newWidth          = ImGui::CalcTextSize("New").x + style.FramePadding.x * 2.0f;
    const float       removeWidth       = ImGui::CalcTextSize("Remove").x + style.FramePadding.x * 2.0f;
    const float       renameWidth       = ImGui::CalcTextSize("Rename").x + style.FramePadding.x * 2.0f;
    const float       resetWidth        = ImGui::CalcTextSize("Reset").x + style.FramePadding.x * 2.0f;
    const float       comboStartX       = initialCursorX + profileLabelWidth + style.ItemSpacing.x;
    const float       rowRightX         = initialCursorX + ui::labelOffset + ui::fieldWidth;
    const float       comboWidth = std::max(70.0f,
                                            rowRightX - comboStartX - newWidth - renameWidth - removeWidth - resetWidth
                                                - style.ItemSpacing.x * 4.0f);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Profile");
    ui::tooltip("The profile to use");
    ImGui::SameLine();

    ImGui::PushItemWidth(comboWidth);
    std::vector<const char*> profileNames;
    profileNames.reserve(profileOptions.size());
    for (const auto& name : profileOptions)
    {
        profileNames.push_back(name.c_str());
    }
    if (ImGui::Combo("##profile", &selected, profileNames.data(), static_cast<int>(profileNames.size())))
    {
        unpc::settings->ActiveProfile.set(selected);
        profileOptions.clear();
        ++re::forceVisibility;
        nexus::alertActiveProfile();
    }
    ImGui::PopItemWidth();

    ImGui::SameLine();
    if (ImGui::Button("New", ImVec2(newWidth, 0.0f)))
    {
        const char* newName = "Profile";
        auto        i       = 0;
        auto        name    = std::format("{}", newName);
        while (unpc::settings->profileExists(name))
        {
            ++i;
            name = std::format("{} {}", newName, i);
        }
        strcpy_s(profileNameBuffer, sizeof(profileNameBuffer), name.c_str());
        profileNameIsNew = true;
        profileNameError = false;
        ImGui::OpenPopup("Rename Profile");
    }
    ui::tooltip("Create a new profile from the current settings");

    ImGui::SameLine();
    const int activeProfile = unpc::settings->ActiveProfile.get();
    if (ImGui::Button("Rename", ImVec2(renameWidth, 0.0f)))
    {
        if (activeProfile > 0)
        {
            strcpy_s(profileNameBuffer, sizeof(profileNameBuffer), unpc::settings->childName(activeProfile).c_str());
            profileNameIsNew = false;
            profileNameError = false;
            ImGui::OpenPopup("Rename Profile");
        }
    }
    ui::tooltip(activeProfile > 0 ? "Rename current profile" : "The default profile cannot be renamed");

    ImGui::SameLine();
    if (ImGui::Button("Remove", ImVec2(removeWidth, 0.0f)))
    {
        if (activeProfile > 0)
        {
            ImGui::OpenPopup("Remove Profile");
        }
    }
    ui::tooltip(activeProfile > 0 ? "Remove current profile" : "The default profile cannot be removed");

    ImGui::SameLine();
    if (ImGui::Button("Reset", ImVec2(resetWidth, 0.0f)))
    {
        ImGui::OpenPopup("Reset Profile");
    }
    ui::tooltip("Reset current profile to default settings");

    const WindowBounds resetBounds = currentWindowBounds();
    positionNextPopupInBounds(resetBounds, resetPopupSize);
    if (ImGui::BeginPopupModal("Reset Profile", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        resetPopupSize = ImGui::GetWindowSize();
        const int i    = unpc::settings->ActiveProfile.get();
        ImGui::TextWrapped("Reset profile \"%s\" to default settings?\nThis cannot be undone.",
                           unpc::settings->childName(i).c_str());
        ImGui::Spacing();
        if (ImGui::Button("Reset", ImVec2(resetWidth + 20.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Enter))
        {
            unpc::settings->resetProfile(unpc::settings->childName(i));
            ++re::forceVisibility;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(resetWidth + 20.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    const WindowBounds removeBounds = currentWindowBounds();
    positionNextPopupInBounds(removeBounds, removePopupSize);
    if (ImGui::BeginPopupModal("Remove Profile", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        removePopupSize = ImGui::GetWindowSize();
        const int i     = unpc::settings->ActiveProfile.get();
        if (i > 0)
        {
            ImGui::TextWrapped("Remove profile \"%s\"?\nThis cannot be undone.", unpc::settings->childName(i).c_str());
            ImGui::Spacing();
            if (ImGui::Button("Remove", ImVec2(removeWidth + 20.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Enter))
            {
                unpc::settings->ActiveProfile.set(i - 1);
                unpc::settings->removeProfile(unpc::settings->childName(i));
                profileOptions.clear();
                ++re::forceVisibility;
                nexus::alertActiveProfile();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(removeWidth + 20.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    const WindowBounds renameBounds = currentWindowBounds();
    positionNextPopupInBounds(renameBounds, renamePopupSize);
    if (ImGui::BeginPopupModal("Rename Profile", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        renamePopupSize = ImGui::GetWindowSize();
        ImGui::TextUnformatted("Profile name");
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }

        ImGui::PushItemWidth(220.0f);
        bool confirm = ImGui::InputText("##renameProfileName",
                                        profileNameBuffer,
                                        std::size(profileNameBuffer),
                                        ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::IsItemEdited())
        {
            profileNameError = false;
        }
        ImGui::PopItemWidth();

        if (profileNameError)
        {
            ImGui::TextColored({0.9f, 0.35f, 0.35f, 1.0f}, "%s", "Enter a unique profile name");
        }

        ImGui::Spacing();
        if (ImGui::Button(profileNameIsNew ? "Create" : "Rename", ImVec2(renameWidth + 20.0f, 0.0f)))
        {
            confirm = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(renameWidth + 20.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }

        if (confirm)
        {
            const int active = unpc::settings->ActiveProfile.get();
            bool      valid  = profileNameBuffer[0] != '\0';
            if (valid)
            {
                if (profileNameIsNew)
                {
                    valid = !unpc::settings->profileExists(profileNameBuffer);
                }
                else if (active > 0)
                {
                    const auto oldName = unpc::settings->childName(active);
                    valid = oldName == profileNameBuffer || !unpc::settings->profileExists(profileNameBuffer);
                }
            }

            if (!valid)
            {
                profileNameError = true;
            }
            else
            {
                if (profileNameIsNew)
                {
                    unpc::settings->addProfile(profileNameBuffer);
                    unpc::settings->ActiveProfile.set(static_cast<int32_t>(unpc::settings->childCount()) - 1);
                    nexus::alertActiveProfile();
                }
                else if (active > 0)
                {
                    unpc::settings->renameProfile(unpc::settings->childName(active), profileNameBuffer);
                }
                profileOptions.clear();
                ++re::forceVisibility;
                ImGui::CloseCurrentPopup();
            }
        }

        ImGui::EndPopup();
    }
}

static void renderPlayerListTab()
{
    if (!unpc::playerList)
    {
        return;
    }

    auto& list = *unpc::playerList;

    static char                            addNameBuffer[64] {};
    static char                            renameBuffer[64] {};
    static std::optional<PlayerId>         addTargetId {};
    static bool                            addNameError {};
    static bool                            addEntryError {};
    static bool                            renameNameError {};
    static std::optional<PlayerListEntry>  renameEntry {};
    static std::optional<PlayerListEntry>  removeEntry {};
    static std::optional<PlayerListDigest> pendingScrollTo {};
    static std::optional<PlayerId>         cachedTargetId {};
    static std::optional<PlayerListDigest> cachedTargetDigest {};
    static ImVec2                          addPopupSize {};
    static ImVec2                          renamePopupSize {};
    static ImVec2                          removePopupSize {};

    auto defaultLabel = [&list]()
    {
        return std::format("Player {}", list.entries().size() + 1);
    };

    auto entries = list.entries();

    ImGui::TextDisabled("Manual entries override the normal hide/show rules.");

    const auto targetInfo = re::gw2::getTargetPlayerInfo();
    const auto targetId =
        targetInfo ? std::optional<PlayerId>(PlayerId {targetInfo->idHi, targetInfo->idLo}) : std::nullopt;
    if (targetId != cachedTargetId)
    {
        cachedTargetId     = targetId;
        cachedTargetDigest = targetId ? list.digestFor(*targetId) : std::nullopt;
    }
    const auto& targetDigest = cachedTargetDigest;
    bool        targetInList = false;
    if (targetDigest)
    {
        targetInList = std::any_of(entries.begin(),
                                   entries.end(),
                                   [&](const PlayerListEntry& entry)
                                   {
                                       return entry.id == *targetDigest;
                                   });
    }

    const auto targetName =
        targetInfo && !targetInfo->name.empty() ? std::optional<std::string>(targetInfo->name) : std::nullopt;
    std::string addButtonLabel = "Select A Player";
    if (targetId)
    {
        std::string labelName = targetName ? *targetName : defaultLabel();
        std::replace(labelName.begin(), labelName.end(), '#', ' ');
        addButtonLabel = std::format("Add \"{}\"###AddTargetPlayer", labelName);
    }
    else
    {
        addButtonLabel += "###AddTargetPlayer";
    }
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (targetId.has_value() ? 1.0f : 0.5f));
    const bool addTargetClicked = ui::button(addButtonLabel.c_str());
    ImGui::PopStyleVar();
    if (addTargetClicked && targetId && !targetInList)
    {
        addTargetId = *targetId;
        if (targetName && !targetName->empty())
        {
            snprintf(addNameBuffer, sizeof(addNameBuffer), "%s", targetName->c_str());
        }
        else
        {
            snprintf(addNameBuffer, sizeof(addNameBuffer), "%s", defaultLabel().c_str());
        }
        addNameError  = false;
        addEntryError = false;
        ImGui::OpenPopup("Add Player Entry");
    }
    ui::tooltip(targetId ? "Add the current target to the list as hidden" : "Target another player first");

    if (unpc::settings)
    {
        bool        confirmRemove = unpc::settings->ConfirmRemovePlayerEntry.get();
        const auto& style         = ImGui::GetStyle();
        const float widgetWidth =
            ImGui::CalcTextSize("Confirm Remove").x + style.ItemInnerSpacing.x + ImGui::GetFrameHeight();
        const float contentRight = ImGui::GetCursorPosX() + ui::labelOffset + ui::fieldWidth;
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), contentRight - widgetWidth));
        if (ImGui::Checkbox("Confirm Remove", &confirmRemove))
        {
            unpc::settings->ConfirmRemovePlayerEntry.set(confirmRemove);
        }
        ui::tooltip(unpc::settings->ConfirmRemovePlayerEntry.description().c_str());
    }

    const WindowBounds addBounds = currentWindowBounds();
    positionNextPopupInBounds(addBounds, addPopupSize);
    if (ImGui::BeginPopupModal(
            "Add Player Entry", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        addPopupSize = ImGui::GetWindowSize();
        if (!addTargetId)
        {
            ImGui::CloseCurrentPopup();
        }
        else
        {
            ImGui::TextUnformatted("Entry name");
            if (ImGui::IsWindowAppearing())
            {
                ImGui::SetKeyboardFocusHere();
            }

            ImGui::PushItemWidth(220.0f);
            bool confirm = ImGui::InputText(
                "##addPlayerEntry", addNameBuffer, std::size(addNameBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
            if (ImGui::IsItemEdited())
            {
                addNameError  = false;
                addEntryError = false;
            }
            ImGui::PopItemWidth();

            if (addNameError)
            {
                ImGui::TextColored({0.9f, 0.35f, 0.35f, 1.0f}, "%s", "Enter a name");
            }
            else if (addEntryError)
            {
                ImGui::TextColored({0.9f, 0.35f, 0.35f, 1.0f}, "%s", "Unable to add player");
            }
            ImGui::Spacing();
            if (ImGui::Button("Add", ImVec2(90.0f, 0.0f)))
            {
                confirm = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(90.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                addTargetId.reset();
                ImGui::CloseCurrentPopup();
            }

            if (confirm)
            {
                if (addNameBuffer[0] == '\0')
                {
                    addNameError = true;
                }
                else if (addTargetId)
                {
                    if (list.addEntry(*addTargetId, addNameBuffer, PlayerListAction::Hide, true, false))
                    {
                        list.save();
                        pendingScrollTo = list.digestFor(*addTargetId);
                        addTargetId.reset();
                        addEntryError = false;
                        ImGui::CloseCurrentPopup();
                    }
                    else
                    {
                        addEntryError = true;
                    }
                }
            }
        }
        ImGui::EndPopup();
    }

    bool openRename = false;
    bool openRemove = false;

    if (entries.empty())
    {
        ImGui::TextDisabled("No custom entries yet.");
    }
    else
    {
        ImGuiWindow* scrollWindow = ImGui::GetCurrentWindow();
        if (ImGui::BeginTable("##playerListTable",
                              5,
                              ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg,
                              ImVec2(ui::labelOffset + ui::fieldWidth, 0.0f)))
        {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 62.0f);
            ImGui::TableSetupColumn("Owned", ImGuiTableColumnFlags_WidthFixed, 42.0f);
            ImGui::TableSetupColumn("Nametag", ImGuiTableColumnFlags_WidthFixed, 64.0f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 124.0f);
            ImGui::TableHeadersRow();

            for (size_t i = 0; i < entries.size(); ++i)
            {
                const auto entry             = entries[i];
                const bool shouldScrollToRow = pendingScrollTo && entry.id == *pendingScrollTo;
                ImGui::TableNextRow();
                if (targetDigest && entry.id == *targetDigest)
                {
                    // Blue-tinted selection so it stays distinct from the emerald action buttons.
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                                           ImGui::GetColorU32(ImVec4(0.18f, 0.42f, 0.62f, 0.55f)));
                }
                ImGui::PushID(static_cast<int>(i));

                ImGui::TableSetColumnIndex(0);
                const float rowTop = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().CellPadding.y;
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(entry.label.c_str());

                ImGui::TableSetColumnIndex(1);
                const bool  isHidden   = entry.action == PlayerListAction::Hide;
                const char* actionText = isHidden ? "Hide" : "Show";
                if (ImGui::Button(actionText, ImVec2(56.0f, 0.0f)))
                {
                    const auto next = isHidden ? PlayerListAction::Show : PlayerListAction::Hide;
                    if (list.updateEntry(entry.id, entry.label, next, entry.applyToOwned, entry.applyToNameTag))
                    {
                        list.save();
                    }
                }
                ui::tooltip("Click to toggle between Hide and Always Show");

                ImGui::TableSetColumnIndex(2);
                bool applyToOwned = entry.applyToOwned;
                if (ImGui::Checkbox("##owned", &applyToOwned))
                {
                    if (list.updateEntry(entry.id, entry.label, entry.action, applyToOwned, entry.applyToNameTag))
                    {
                        list.save();
                    }
                }
                ui::tooltip("Also apply to this player's pets, clones, minis, etc.");

                ImGui::TableSetColumnIndex(3);
                bool applyToNameTag = entry.applyToNameTag;
                if (ImGui::Checkbox("##nametag", &applyToNameTag))
                {
                    if (list.updateEntry(entry.id, entry.label, entry.action, entry.applyToOwned, applyToNameTag))
                    {
                        list.save();
                    }
                }
                ui::tooltip("Also apply Hide/Show to this player's nametag.");

                ImGui::TableSetColumnIndex(4);
                if (ImGui::Button("Rename", ImVec2(58.0f, 0.0f)))
                {
                    renameEntry = entry;
                    snprintf(renameBuffer, sizeof(renameBuffer), "%s", entry.label.c_str());
                    renameNameError = false;
                    openRename      = true;
                }
                ImGui::SameLine(0.0f, 4.0f);
                if (ImGui::Button("Remove", ImVec2(58.0f, 0.0f)))
                {
                    if (!unpc::settings || unpc::settings->ConfirmRemovePlayerEntry.get())
                    {
                        removeEntry = entry;
                        openRemove  = true;
                    }
                    else if (list.removeEntry(entry.id))
                    {
                        list.save();
                    }
                }

                if (shouldScrollToRow)
                {
                    const float rowBottom = rowTop + ImGui::GetFrameHeight() + ImGui::GetStyle().CellPadding.y * 2.0f;
                    ImGui::ScrollToBringRectIntoView(scrollWindow,
                                                     ImRect(ImVec2(scrollWindow->InnerRect.Min.x, rowTop),
                                                            ImVec2(scrollWindow->InnerRect.Max.x, rowBottom)));
                    pendingScrollTo.reset();
                }

                ImGui::PopID();
            }

            ImGui::EndTable();
        }
    }

    if (openRename)
    {
        ImGui::OpenPopup("Rename Player Entry");
    }
    if (openRemove)
    {
        ImGui::OpenPopup("Remove Player Entry");
    }

    const WindowBounds renameBounds = currentWindowBounds();
    positionNextPopupInBounds(renameBounds, renamePopupSize);
    if (ImGui::BeginPopupModal(
            "Rename Player Entry", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        renamePopupSize = ImGui::GetWindowSize();
        ImGui::TextUnformatted("Entry name");
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }

        ImGui::PushItemWidth(220.0f);
        bool confirm = ImGui::InputText(
            "##renamePlayerEntry", renameBuffer, std::size(renameBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::IsItemEdited())
        {
            renameNameError = false;
        }
        ImGui::PopItemWidth();

        if (renameNameError)
        {
            ImGui::TextColored({0.9f, 0.35f, 0.35f, 1.0f}, "%s", "Enter a name");
        }

        ImGui::Spacing();
        if (ImGui::Button("Rename", ImVec2(90.0f, 0.0f)))
        {
            confirm = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(90.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            renameEntry.reset();
            ImGui::CloseCurrentPopup();
        }

        if (confirm)
        {
            if (renameBuffer[0] == '\0')
            {
                renameNameError = true;
            }
            else if (renameEntry)
            {
                if (list.updateEntry(renameEntry->id,
                                     renameBuffer,
                                     renameEntry->action,
                                     renameEntry->applyToOwned,
                                     renameEntry->applyToNameTag))
                {
                    list.save();
                }
                renameEntry.reset();
                ImGui::CloseCurrentPopup();
            }
        }

        ImGui::EndPopup();
    }

    const WindowBounds removeBounds = currentWindowBounds();
    positionNextPopupInBounds(removeBounds, removePopupSize);
    if (ImGui::BeginPopupModal(
            "Remove Player Entry", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        removePopupSize = ImGui::GetWindowSize();
        if (removeEntry)
        {
            ImGui::TextWrapped("Remove \"%s\" from the custom player list?", removeEntry->label.c_str());
            ImGui::Spacing();
            if (ImGui::Button("Remove", ImVec2(100.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Enter))
            {
                if (list.removeEntry(removeEntry->id))
                {
                    list.save();
                }
                removeEntry.reset();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                removeEntry.reset();
                ImGui::CloseCurrentPopup();
            }
        }
        else
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void ui::renderOptions()
{
    LOG_THREAD("rendering (options)");

    if (!unpc::settings || !unpc::settings->loaded())
    {
        return;
    }

    const auto& settings = *unpc::settings;
    const auto& profile  = settings.profile();

    if (!unpc::mumbleLink || unpc::mumbleLink->getContext().isCompetitiveMode())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 100, 100, 255));
        ImGui::Text("Disabled in Competitive");
        ImGui::PopStyleColor();
        return;
    }

    if (labelOffset < 0)
    {
        labelOffset = ImGui::GetFontSize() * 12;
    }

    beginCheckboxGroupFrame();

    const float checkBoxSize = ImGui::GetFrameHeight();
    fieldWidth = static_cast<float>(CheckboxGroupColumns - 1) * checkboxGroupColumnSpacing(checkboxGroupMaxLabelWidth)
               + checkBoxSize;

    // Cache the full intended content width so the window frame (rendered from ui.cpp) can
    // auto-size its width to fit the column; the window height is fixed by ui.cpp.
    const ImGuiStyle& contentStyle = ImGui::GetStyle();
    lastContentWidth               = labelOffset + fieldWidth + contentStyle.WindowPadding.x * 2.0f;

    renderProfileOptions();

    // Reserve room for the footer so the tab content scrolls independently of it, and pin the
    // footer to the window bottom by giving the tab area the remaining vertical space.
    // The footer is a (zero-height) separator followed by one text line, so its true vertical
    // footprint is: ItemSpacing.y (separator advance) + TextLineHeight + ItemSpacing.y (text
    // advance). Over-reserving this leaves blank space below the footer in the fixed-height
    // window.
    const float footerHeight = ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y * 2.0f;

    bool        hotkeysTabActive = false;
    static bool restoreLastTab   = true;
    const auto  lastTab          = std::clamp(settings.LastTab.get(), 0, kSettingsTabCount - 1);
    auto        tabFlags         = [&](const int32_t index) -> ImGuiTabItemFlags
    {
        return restoreLastTab && index == lastTab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
    };
    auto markTabActive = [&](const int32_t index)
    {
        if (settings.LastTab.get() != index)
        {
            settings.LastTab.set(index);
        }
    };

    const float tabAvailHeight = std::max(50.0f, ImGui::GetContentRegionAvail().y - footerHeight);
    if (ImGui::BeginChild("##settingsTabsScroll", ImVec2(0.0f, tabAvailHeight), false, ImGuiWindowFlags_NoMove))
    {
        if (ImGui::BeginTabBar("##settingsTabs"))
        {
            if (ImGui::BeginTabItem("Characters", nullptr, tabFlags(0)))
            {
                markTabActive(0);
                separatorText("Show");

                bool unhideNPCsChanged {}, unhidePlayersChanged {}, playerOwnedChanged {}, alwaysShowTargetChanged {};
                bool unhideNPCs       = profile.UnhideNPCs.get();
                bool unhidePlayers    = profile.UnhidePlayers.get();
                bool playerOwned      = profile.PlayerOwned.get();
                bool alwaysShowTarget = profile.AlwaysShowTarget.get();

                bool hideOffScreen = profile.HideOffScreen.get();
                bool error1 = false, error2 = false, error3 = false;

                if (checkboxGroup(
                        "Unhide",
                        "The selected will be unhidden",
                        std::vector<CheckboxGroupEntry> {
                            {        "NPCs",profile.UnhideNPCs.description().c_str(),&unhideNPCs,         &unhideNPCsChanged             },
                            {     "Players",
                             profile.UnhidePlayers.description().c_str(),
                             &unhidePlayers,
                             &unhidePlayersChanged   },
                            {"Player-Owned",
                             profile.PlayerOwned.description().c_str(),
                             &playerOwned,
                             &playerOwnedChanged     },
                            {      "Target",
                             profile.AlwaysShowTarget.description().c_str(),
                             &alwaysShowTarget,
                             &alwaysShowTargetChanged}
                }))
                {
                    if (unhideNPCsChanged)
                    {
                        if (hideOffScreen)
                        {
                            unhideNPCs = true;
                            error1     = true;
                        }
                        else
                        {
                            profile.UnhideNPCs.set(unhideNPCs);
                        }
                    }
                    if (unhidePlayersChanged)
                    {
                        if (hideOffScreen)
                        {
                            unhidePlayers = true;
                            error2        = true;
                        }
                        else
                        {
                            profile.UnhidePlayers.set(unhidePlayers);
                        }
                    }
                    if (playerOwnedChanged)
                    {
                        if (hideOffScreen)
                        {
                            playerOwned = true;
                            error3      = true;
                        }
                        else
                        {
                            profile.PlayerOwned.set(playerOwned);
                        }
                    }
                    if (alwaysShowTargetChanged)
                    {
                        profile.AlwaysShowTarget.set(alwaysShowTarget);
                    }
                }
                ui::errorText("NPCs is required by \"Hide Off-Screen\"\nTry using \"Max NPCs\" before disabling this",
                              error1);
                ui::errorText(
                    "Players is required by \"Hide Off-Screen\"\nTry using \"Max Players\" before disabling this",
                    error2);
                ui::errorText("Player-Owned is required by \"Hide Off-Screen\"\nTry using \"Max Player-Owned\" before "
                              "disabling\nthis",
                              error3);

                bool unhideLowQuality      = profile.UnhideLowQuality.get();
                bool unhideMountLowQuality = profile.UnhideMountLowQuality.get();
                bool unhideLowQualityChanged {}, unhideMountLowQualityChanged {};

                if (checkboxGroup("Basic Models",
                                  "Use basic models when unhiding",
                                  std::vector<CheckboxGroupEntry> {
                                      {   "All",
                                       profile.UnhideLowQuality.description().c_str(),
                                       &unhideLowQuality,
                                       &unhideLowQualityChanged     },
                                      {"Mounts",
                                       profile.UnhideMountLowQuality.description().c_str(),
                                       &unhideMountLowQuality,
                                       &unhideMountLowQualityChanged}
                }))
                {
                    if (unhideLowQualityChanged)
                    {
                        profile.UnhideLowQuality.set(unhideLowQuality);
                    }
                    if (unhideMountLowQualityChanged)
                    {
                        profile.UnhideMountLowQuality.set(unhideMountLowQuality);
                    }
                }
                separatorText("Hide");

                if (checkbox("Hide Off-Screen",
                             "##hideOffScreen",
                             hideOffScreen,
                             profile.HideOffScreen.description().c_str()))
                {
                    if (!unhideNPCs)
                    {
                        profile.UnhideNPCs.set(true);
                    }
                    if (!unhidePlayers)
                    {
                        profile.UnhidePlayers.set(true);
                    }
                    if (!playerOwned)
                    {
                        profile.PlayerOwned.set(true);
                    }
                    profile.HideOffScreen.set(hideOffScreen);
                }

                ImGui::Spacing();
                if (ImGui::BeginTable("##hideCharacterMatrix",
                                      3,
                                      ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg,
                                      ImVec2(ui::labelOffset + ui::fieldWidth, 0.0f)))
                {
                    ImGui::TableSetupColumn("Rule", ImGuiTableColumnFlags_WidthStretch, 1.8f);
                    ImGui::TableSetupColumn("Players", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                    ImGui::TableSetupColumn("Player-Owned", ImGuiTableColumnFlags_WidthStretch, 1.4f);
                    ImGui::TableHeadersRow();

                    auto renderCell = [](const char* id, auto& setting)
                    {
                        bool value = setting.get();
                        if (ImGui::Checkbox(id, &value))
                        {
                            setting.set(value);
                        }
                        ui::tooltip(setting.description().c_str());
                    };

                    auto renderRuleRow =
                        [&](const char* rule, const bool hasPlayers, auto* playersSetting, auto& ownedSetting)
                    {
                        ImGui::TableNextRow();
                        ImGui::PushID(rule);
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted(rule);

                        ImGui::TableSetColumnIndex(1);
                        if (hasPlayers)
                        {
                            renderCell("##players", *playersSetting);
                        }
                        else
                        {
                            ImGui::TextDisabled("-");
                        }

                        ImGui::TableSetColumnIndex(2);
                        renderCell("##owned", ownedSetting);
                        ImGui::PopID();
                    };

                    renderRuleRow("All", true, &profile.HidePlayers, profile.HidePlayerOwned);
                    renderRuleRow("Blocked", true, &profile.HideBlockedPlayers, profile.HideBlockedPlayersOwned);
                    renderRuleRow("Non-Group", true, &profile.HideNonGroupMembers, profile.HideNonGroupMembersOwned);
                    renderRuleRow("Strangers", true, &profile.HideStrangers, profile.HideStrangersOwned);
                    renderRuleRow("Non-Guild", true, &profile.HideNonGuildMembers, profile.HideNonGuildMembersOwned);
                    renderRuleRow("Non-Friends", true, &profile.HideNonFriends, profile.HideNonFriendsOwned);
                    renderRuleRow("Mine", false, &profile.HidePlayers, profile.HidePlayerOwnedSelf);
                    renderRuleRow("Instances", false, &profile.HidePlayers, profile.HideOwnedInstances);

                    ImGui::EndTable();
                }

                bool hidePlayersInCombatChanged {}, hidePlayerOwnedInCombatChanged {};
                bool hidePlayersInCombat     = profile.HidePlayersInCombat.get();
                bool hidePlayerOwnedInCombat = profile.HidePlayerOwnedInCombat.get();
                if (checkboxGroup("In Combat",
                                  "When in combat, hide the following",
                                  std::vector<CheckboxGroupEntry> {
                                      {     "Players",
                                       profile.HidePlayersInCombat.description().c_str(),
                                       &hidePlayersInCombat,
                                       &hidePlayersInCombatChanged    },
                                      {"Player-Owned",
                                       profile.HidePlayerOwnedInCombat.description().c_str(),
                                       &hidePlayerOwnedInCombat,
                                       &hidePlayerOwnedInCombatChanged}
                }))
                {
                    if (hidePlayersInCombatChanged)
                    {
                        profile.HidePlayersInCombat.set(hidePlayersInCombat);
                    }
                    if (hidePlayerOwnedInCombatChanged)
                    {
                        profile.HidePlayerOwnedInCombat.set(hidePlayerOwnedInCombat);
                    }
                }

                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Limits", nullptr, tabFlags(1)))
            {
                markTabActive(1);
                separatorText("Filter");

                if (auto maxDistance = static_cast<int32_t>(profile.MaximumDistance.get());
                    sliderInt("Max Distance",
                              "##maxDistance",
                              maxDistance,
                              0,
                              175,
                              maxDistance == 0 ? "Unlimited" : "%d meters",
                              profile.MaximumDistance.description().c_str()))
                {
                    profile.MaximumDistance.set(static_cast<float>(maxDistance));
                }

                int minimumRank = profile.MinimumRank.get();
                if (combo("Minimum Rank",
                          "##minRank",
                          minimumRank,
                          ranks,
                          IM_ARRAYSIZE(ranks),
                          profile.MinimumRank.description().c_str()))
                {
                    profile.MinimumRank.set(minimumRank);
                }

                int attackable = profile.Attackable.get();
                if (combo("Attackable",
                          "##attackable",
                          attackable,
                          modes,
                          IM_ARRAYSIZE(modes),
                          profile.Attackable.description().c_str()))
                {
                    profile.Attackable.set(attackable);
                }

                separatorText("Priority");

                int characterPriorityMode = profile.CharacterPriorityMode.get();
                if (combo("Priority Mode",
                          "##characterPriorityMode",
                          characterPriorityMode,
                          characterPriorityModes,
                          IM_ARRAYSIZE(characterPriorityModes),
                          profile.CharacterPriorityMode.description().c_str()))
                {
                    profile.CharacterPriorityMode.set(characterPriorityMode);
                }

                if (characterPriorityMode == 1)
                {
                    struct PriorityCategory
                    {
                        const char*           label;
                        const char*           description;
                        fw::Setting<int32_t>* rank; // 0 = highest priority
                    };

                    const PriorityCategory categories[] = {
                        {      "Target","The character you currently have targeted",      &profile.PriorityTarget                                        },
                        {       "Party",                     "Members of your party",       &profile.PriorityParty},
                        {       "Squad",                     "Members of your squad",       &profile.PrioritySquad},
                        {     "Friends",              "Players on your friends list",     &profile.PriorityFriends},
                        {"Active Guild",              "Members of your active guild", &profile.PriorityActiveGuild},
                        {   "Strangers",
                         "Everyone else, including other guilds, players and NPCs",   &profile.PriorityStrangers  },
                    };

                    ImGui::TextDisabled("Order left to right - drag to reorder");
                    ui::tooltip("Drag a chip onto another to swap, or between chips to reorder.\n"
                                "Higher priority characters are processed first and consume the finite "
                                "Max Players / Max NPCs quotas first.");

                    // Show the categories in their current priority order
                    std::vector<const PriorityCategory*> order;
                    order.reserve(IM_ARRAYSIZE(categories));
                    for (const auto& category : categories)
                    {
                        order.push_back(&category);
                    }
                    std::stable_sort(order.begin(),
                                     order.end(),
                                     [](const PriorityCategory* lhs, const PriorityCategory* rhs)
                                     {
                                         return lhs->rank->get() < rhs->rank->get();
                                     });

                    // Horizontal chips reordered by drag & drop. Each chip is color coded by
                    // priority level and acts as a drop target: dropping on a chip swaps the two
                    // categories, while dropping in the gaps/margins inserts between chips (shown
                    // with an insertion bar).
                    const char*  priorityDragPayload = "UNHIDENPCS_PRIORITY_CATEGORY";
                    const int    priorityCount       = static_cast<int>(order.size());
                    const ImVec4 priorityHigh        = ImVec4(0.13f, 0.70f, 0.52f, 1.0f); // emerald
                    const ImVec4 priorityLow         = ImVec4(0.10f, 0.13f, 0.17f, 1.0f); // dark slate
                    const ImU32  highlight           = ImGui::GetColorU32(ImVec4(0.30f, 1.00f, 0.80f, 1.00f));
                    const ImU32  chipTextColor       = IM_COL32(255, 255, 255, 235);
                    const float  chipHeight          = ImGui::GetFrameHeight();
                    const float  chipPadding         = 5.0f;
                    const float  chipGap             = 4.0f;
                    const float  chipRounding        = ImGui::GetStyle().FrameRounding;

                    // Make sure the window is wide enough to keep all chips on one row.
                    float chipsTotalWidth = 0.0f;
                    for (const auto* category : order)
                    {
                        chipsTotalWidth += ImGui::CalcTextSize(category->label).x + chipPadding * 2.0f;
                    }
                    chipsTotalWidth += chipGap * static_cast<float>(std::max(0, priorityCount - 1));
                    const float neededWindowWidth = chipsTotalWidth + ImGui::GetStyle().WindowPadding.x * 2.0f + 2.0f;
                    if (neededWindowWidth > lastContentWidth)
                    {
                        lastContentWidth = neededWindowWidth;
                    }

                    const ImGuiPayload* activePayload = ImGui::GetDragDropPayload();
                    const bool draggingPriority       = activePayload && activePayload->IsDataType(priorityDragPayload)
                                                     && activePayload->DataSize == static_cast<int>(sizeof(int));
                    const int  draggedFrom = draggingPriority ? *static_cast<const int*>(activePayload->Data) : -1;

                    for (size_t i = 0; i < order.size(); ++i)
                    {
                        if (i > 0)
                        {
                            ImGui::SameLine(0.0f, chipGap);
                        }

                        const auto* category = order[i];
                        ImGui::PushID(category->label);

                        const float chipWidth = ImGui::CalcTextSize(category->label).x + chipPadding * 2.0f;
                        ImGui::InvisibleButton(category->label, ImVec2(chipWidth, chipHeight));

                        const ImVec2 min      = ImGui::GetItemRectMin();
                        const ImVec2 max      = ImGui::GetItemRectMax();
                        const bool   hovered  = ImGui::IsItemHovered();
                        const bool   active   = ImGui::IsItemActive();
                        const bool   isSource = draggingPriority && draggedFrom == static_cast<int>(i);
                        auto*        drawList = ImGui::GetWindowDrawList();

                        // Color code each chip by its current priority level
                        const float progress =
                            priorityCount > 1 ? static_cast<float>(i) / static_cast<float>(priorityCount - 1) : 0.0f;
                        ImVec4 chipColor = ImLerp(priorityHigh, priorityLow, progress);
                        if (hovered || active)
                        {
                            chipColor.x = ImMin(1.0f, chipColor.x + 0.12f);
                            chipColor.y = ImMin(1.0f, chipColor.y + 0.12f);
                            chipColor.z = ImMin(1.0f, chipColor.z + 0.12f);
                        }
                        if (isSource)
                        {
                            chipColor.w = 0.55f;
                        }

                        drawList->AddRectFilled(min, max, ImGui::GetColorU32(chipColor), chipRounding);
                        drawList->AddRect(min,
                                          max,
                                          ImGui::GetColorU32(ImGuiCol_Border, hovered || active ? 1.0f : 0.55f),
                                          chipRounding);

                        // Category label
                        const ImVec2 labelSize = ImGui::CalcTextSize(category->label);
                        drawList->AddText(
                            ImVec2((min.x + max.x - labelSize.x) * 0.5f, (min.y + max.y - labelSize.y) * 0.5f),
                            chipTextColor,
                            category->label);

                        ui::tooltip(
                            std::format(
                                "Priority {} of {}\n{}\nDrag to reorder", i + 1, priorityCount, category->description)
                                .c_str());

                        if (hovered || active)
                        {
                            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
                        }

                        if (ImGui::BeginDragDropSource())
                        {
                            ImGui::SetDragDropPayload(priorityDragPayload, &i, sizeof(int));
                            ImGui::Text("Move %s", category->label);
                            ImGui::TextDisabled("Drop on a chip to swap, or between chips to reorder");
                            ImGui::EndDragDropSource();
                        }

                        // Expand the drop target into the gaps and outer margins so chips can be
                        // dropped between any two positions, including left of the first chip.
                        const float  targetPadLeft  = i == 0 ? 8.0f : chipGap * 0.5f;
                        const float  targetPadRight = i + 1 == order.size() ? 8.0f : chipGap * 0.5f;
                        const ImRect targetRect(ImVec2(min.x - targetPadLeft, min.y),
                                                ImVec2(max.x + targetPadRight, max.y));
                        const bool   dropHovered =
                            ImGui::BeginDragDropTargetCustom(targetRect, ImGui::GetID(category->label));
                        if (dropHovered)
                        {
                            const float mouseX   = ImGui::GetIO().MousePos.x;
                            const float chipW    = max.x - min.x;
                            const float edgeZone = ImMin(chipW * 0.25f, 10.0f);

                            // Center of a chip swaps; the chip edges and the gaps/margins insert
                            // before or after it.
                            enum class DropMode
                            {
                                InsertBefore,
                                Swap,
                                InsertAfter
                            };
                            DropMode dropMode = DropMode::Swap;
                            if (mouseX < min.x || mouseX < min.x + edgeZone)
                            {
                                dropMode = DropMode::InsertBefore;
                            }
                            else if (mouseX > max.x || mouseX > max.x - edgeZone)
                            {
                                dropMode = DropMode::InsertAfter;
                            }

                            if (dropMode == DropMode::Swap)
                            {
                                if (draggedFrom >= 0 && draggedFrom != static_cast<int>(i))
                                {
                                    drawList->AddRectFilled(ImVec2(min.x, min.y),
                                                            ImVec2(max.x, max.y),
                                                            ImGui::GetColorU32(ImVec4(0.30f, 1.00f, 0.80f, 0.22f)),
                                                            chipRounding);
                                    drawList->AddRect(ImVec2(min.x - 1.0f, min.y - 1.0f),
                                                      ImVec2(max.x + 1.0f, max.y + 1.0f),
                                                      highlight,
                                                      chipRounding,
                                                      0,
                                                      2.5f);
                                }
                            }
                            else
                            {
                                const bool insertAfter = dropMode == DropMode::InsertAfter;
                                const int  insertAt    = static_cast<int>(i) + (insertAfter ? 1 : 0);

                                // Draw an insertion bar between the chips where the dragged chip
                                // will land. Keep it inside the clipped content area at the ends.
                                int finalIndex = insertAt;
                                if (draggedFrom >= 0 && draggedFrom < finalIndex)
                                {
                                    --finalIndex;
                                }
                                if (draggedFrom != finalIndex || draggedFrom < 0)
                                {
                                    float lineX = insertAfter ? max.x + chipGap * 0.5f : min.x - chipGap * 0.5f;
                                    if (i == 0 && !insertAfter)
                                    {
                                        lineX = min.x + 1.5f;
                                    }
                                    if (i + 1 == order.size() && insertAfter)
                                    {
                                        lineX = max.x - 1.5f;
                                    }
                                    drawList->AddLine(
                                        ImVec2(lineX, min.y - 1.0f), ImVec2(lineX, max.y + 1.0f), highlight, 3.0f);
                                }
                            }

                            if (const auto* payload = ImGui::AcceptDragDropPayload(
                                    priorityDragPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect))
                            {
                                const auto from = *static_cast<const int*>(payload->Data);
                                if (from >= 0 && from < priorityCount && from != static_cast<int>(i))
                                {
                                    if (dropMode == DropMode::Swap)
                                    {
                                        // Swap the dragged category with the hovered one and
                                        // renumber ranks so they stay a permutation of 0..5.
                                        std::vector<const PriorityCategory*> reordered = order;
                                        std::swap(reordered[static_cast<size_t>(from)], reordered[i]);
                                        for (size_t j = 0; j < reordered.size(); ++j)
                                        {
                                            reordered[j]->rank->set(static_cast<int32_t>(j));
                                        }
                                    }
                                    else
                                    {
                                        // Insert at the chosen position and renumber ranks so they
                                        // stay a permutation of 0..5.
                                        const bool insertAfter = dropMode == DropMode::InsertAfter;
                                        const int  insertAt    = static_cast<int>(i) + (insertAfter ? 1 : 0);
                                        std::vector<const PriorityCategory*> reordered = order;
                                        auto* dragged = reordered[static_cast<size_t>(from)];
                                        reordered.erase(reordered.begin() + from);
                                        int target = insertAt;
                                        if (from < target)
                                        {
                                            --target;
                                        }
                                        target = std::clamp(target, 0, priorityCount - 1);
                                        reordered.insert(reordered.begin() + target, dragged);
                                        for (size_t j = 0; j < reordered.size(); ++j)
                                        {
                                            reordered[j]->rank->set(static_cast<int32_t>(j));
                                        }
                                    }
                                }
                            }
                            ImGui::EndDragDropTarget();
                        }

                        ImGui::PopID();
                    }
                    ImGui::Spacing();
                }

                int32_t maxPlayersVisible = profile.MaxPlayersVisible.get();
                if (sliderInt("Max Players",
                              "##MaxPlayersVisible",
                              maxPlayersVisible,
                              0,
                              250,
                              maxPlayersVisible == 0 ? "Unlimited" : "%d",
                              profile.MaxPlayersVisible.description().c_str()))
                {
                    profile.MaxPlayersVisible.set(maxPlayersVisible);
                }

                int32_t maxPlayerOwnedVisible = profile.MaxPlayerOwnedVisible.get();
                if (sliderInt("Max Player-Owned",
                              "##MaxPlayerOwnedVisible",
                              maxPlayerOwnedVisible,
                              0,
                              100,
                              maxPlayerOwnedVisible == 0 ? "Unlimited" : "%d",
                              profile.MaxPlayerOwnedVisible.description().c_str()))
                {
                    profile.MaxPlayerOwnedVisible.set(maxPlayerOwnedVisible);
                }

                int32_t maxNPCs = profile.MaxNpcs.get();
                if (sliderInt("Max NPCs",
                              "##maxNPCs",
                              maxNPCs,
                              0,
                              1000,
                              maxNPCs == 0 ? "Unlimited" : "%d",
                              profile.MaxNpcs.description().c_str()))
                {
                    profile.MaxNpcs.set(maxNPCs);
                }

                int instanceBehaviour = profile.InstanceBehaviour.get();
                if (combo("Instance Behaviour",
                          "##instances",
                          instanceBehaviour,
                          instanceModes,
                          IM_ARRAYSIZE(instanceModes),
                          profile.InstanceBehaviour.description().c_str()))
                {
                    profile.InstanceBehaviour.set(instanceBehaviour);
                }
                ImGui::Spacing();
                if (ImGui::Button("Force Visibility", {labelOffset + fieldWidth, 30}))
                {
                    ++re::forceVisibility;
                }
                tooltip("Forces all characters to be visible for the next frame\n"
                        "Useful for \"resetting\" things after modifying any settings.");

                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Nametags", nullptr, tabFlags(2)))
            {
                markTabActive(2);
                bool hideNameTagsHiddenOnlyChanged {}, hideNameTagsCombatOnlyChanged {},
                    hideNameTagsAltUnhideChanged {};
                bool hideNameTagsHiddenOnly = profile.HideNameTagsHiddenOnly.get();
                bool hideNameTagsCombatOnly = profile.HideNameTagsCombatOnly.get();
                bool hideNameTagsAltUnhide  = profile.HideNameTagsAltUnhide.get();
                if (checkboxGroup("Nametags",
                                  "Hide nametags for the selected characters",
                                  std::vector<CheckboxGroupEntry> {
                                      {"Hidden Only",
                                       profile.HideNameTagsHiddenOnly.description().c_str(),
                                       &hideNameTagsHiddenOnly,
                                       &hideNameTagsHiddenOnlyChanged},
                                      {"Combat Only",
                                       profile.HideNameTagsCombatOnly.description().c_str(),
                                       &hideNameTagsCombatOnly,
                                       &hideNameTagsCombatOnlyChanged},
                                      { "Alt Unhide",
                                       profile.HideNameTagsAltUnhide.description().c_str(),
                                       &hideNameTagsAltUnhide,
                                       &hideNameTagsAltUnhideChanged }
                }))
                {
                    if (hideNameTagsHiddenOnlyChanged)
                    {
                        profile.HideNameTagsHiddenOnly.set(hideNameTagsHiddenOnly);
                    }
                    if (hideNameTagsCombatOnlyChanged)
                    {
                        profile.HideNameTagsCombatOnly.set(hideNameTagsCombatOnly);
                    }
                    if (hideNameTagsAltUnhideChanged)
                    {
                        profile.HideNameTagsAltUnhide.set(hideNameTagsAltUnhide);
                    }
                }

                ImGui::Spacing();
                if (ImGui::BeginTable("##hideNameTagMatrix",
                                      4,
                                      ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg,
                                      ImVec2(ui::labelOffset + ui::fieldWidth, 0.0f)))
                {
                    ImGui::TableSetupColumn("Rule", ImGuiTableColumnFlags_WidthStretch, 1.8f);
                    ImGui::TableSetupColumn("Players", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                    ImGui::TableSetupColumn("Player-Owned", ImGuiTableColumnFlags_WidthStretch, 1.4f);
                    ImGui::TableSetupColumn("NPCs", ImGuiTableColumnFlags_WidthStretch, 0.8f);
                    ImGui::TableHeadersRow();

                    auto renderCell = [](const char* id, auto* setting)
                    {
                        if (!setting)
                        {
                            ImGui::TextDisabled("-");
                            return;
                        }

                        bool value = setting->get();
                        if (ImGui::Checkbox(id, &value))
                        {
                            setting->set(value);
                        }
                        ui::tooltip(setting->description().c_str());
                    };

                    auto renderRuleRow =
                        [&](const char* rule, auto* playersSetting, auto* ownedSetting, auto* npcSetting)
                    {
                        ImGui::TableNextRow();
                        ImGui::PushID(rule);
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted(rule);

                        ImGui::TableSetColumnIndex(1);
                        renderCell("##players", playersSetting);

                        ImGui::TableSetColumnIndex(2);
                        renderCell("##owned", ownedSetting);

                        ImGui::TableSetColumnIndex(3);
                        renderCell("##npcs", npcSetting);
                        ImGui::PopID();
                    };

                    renderRuleRow("All",
                                  &profile.HideNameTagsPlayers,
                                  &profile.HideNameTagsPlayerOwned,
                                  &profile.HideNameTagsNPCs);
                    renderRuleRow("Blocked",
                                  &profile.HideNameTagsBlockedPlayers,
                                  &profile.HideNameTagsBlockedPlayerOwned,
                                  static_cast<fw::Setting<bool>*>(nullptr));
                    renderRuleRow("Non-Group",
                                  &profile.HideNameTagsNonGroupPlayers,
                                  &profile.HideNameTagsNonGroupPlayerOwned,
                                  static_cast<fw::Setting<bool>*>(nullptr));
                    renderRuleRow("Strangers",
                                  &profile.HideNameTagsStrangers,
                                  &profile.HideNameTagsStrangersPlayerOwned,
                                  static_cast<fw::Setting<bool>*>(nullptr));
                    renderRuleRow("Non-Guild",
                                  &profile.HideNameTagsNonGuildPlayers,
                                  &profile.HideNameTagsNonGuildPlayerOwned,
                                  static_cast<fw::Setting<bool>*>(nullptr));
                    renderRuleRow("Non-Friends",
                                  &profile.HideNameTagsNonFriendsPlayers,
                                  &profile.HideNameTagsNonFriendsPlayerOwned,
                                  static_cast<fw::Setting<bool>*>(nullptr));

                    ImGui::EndTable();
                }

                int32_t maxPlayerNameTags = profile.MaxPlayerNameTags.get();
                if (sliderInt("Max Player Nametags",
                              "##MaxPlayerNameTags",
                              maxPlayerNameTags,
                              0,
                              500,
                              maxPlayerNameTags == 0 ? "Unlimited" : "%d",
                              profile.MaxPlayerNameTags.description().c_str()))
                {
                    profile.MaxPlayerNameTags.set(maxPlayerNameTags);
                }

                int32_t maxPlayerOwnedNameTags = profile.MaxPlayerOwnedNameTags.get();
                if (sliderInt("Max Owned Nametags",
                              "##MaxPlayerOwnedNameTags",
                              maxPlayerOwnedNameTags,
                              0,
                              500,
                              maxPlayerOwnedNameTags == 0 ? "Unlimited" : "%d",
                              profile.MaxPlayerOwnedNameTags.description().c_str()))
                {
                    profile.MaxPlayerOwnedNameTags.set(maxPlayerOwnedNameTags);
                }

                int32_t maxNpcNameTags = profile.MaxNpcNameTags.get();
                if (sliderInt("Max NPC Nametags",
                              "##MaxNpcNameTags",
                              maxNpcNameTags,
                              0,
                              500,
                              maxNpcNameTags == 0 ? "Unlimited" : "%d",
                              profile.MaxNpcNameTags.description().c_str()))
                {
                    profile.MaxNpcNameTags.set(maxNpcNameTags);
                }

                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Misc", nullptr, tabFlags(3)))
            {
                markTabActive(3);
                ImGui::Spacing();
                if (ImGui::BeginTable("DebugStats",
                                      3,
                                      ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg,
                                      ImVec2(ui::labelOffset + ui::fieldWidth, 0.0f)))
                {
                    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 2.0f);
                    ImGui::TableSetupColumn("Visible", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                    ImGui::TableSetupColumn("Hidden", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                    ImGui::TableHeadersRow();

                    auto Row = [](const char* name, const uint32_t visible, const uint32_t culled)
                    {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted(name);
                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("%d", visible);
                        ImGui::TableSetColumnIndex(2);
                        ImGui::Text("%d", culled);
                    };

                    Row("Players", unpc::numPlayersVisible, unpc::numPlayersCulled);
                    Row("Mounts", unpc::numMountsVisible, unpc::numMountsCulled);
                    Row("Owned", unpc::numPlayerOwnedVisible, unpc::numPlayerOwnedCulled);
                    Row("NPCs", unpc::numNPCVisible, unpc::numNPCCulled);
                    Row("Nametags", unpc::numNameTagsVisible, unpc::numNameTagsCulled);

                    ImGui::EndTable();
                }
                bool forceConsole    = settings.ForceConsole.get();
                bool loadScreenBoost = settings.LoadScreenBoost.get();
                bool closeOnEscape   = settings.CloseOnEscape.get();

                if (checkbox("Console", "##forceConsole", forceConsole, settings.ForceConsole.description().c_str()))
                {
                    settings.ForceConsole.set(forceConsole);
                    unpc::logger->setConsole(forceConsole);
                }

                if (checkbox("Load Boost",
                             "##loadScreenBoost",
                             loadScreenBoost,
                             settings.LoadScreenBoost.description().c_str()))
                {
                    settings.LoadScreenBoost.set(loadScreenBoost);
                }

                if (checkbox(
                        "Esc Close", "##closeOnEscape", closeOnEscape, settings.CloseOnEscape.description().c_str()))
                {
                    settings.CloseOnEscape.set(closeOnEscape);
                }

                if (unpc::mode == unpc::EMode::Nexus)
                {
                    bool disableQuickAccess = settings.DisableNexusQuickAccessMenu.get();
                    if (checkbox("Disable Quick Access",
                                 "##disableNexusQuickAccessMenu",
                                 disableQuickAccess,
                                 settings.DisableNexusQuickAccessMenu.description().c_str()))
                    {
                        settings.DisableNexusQuickAccessMenu.set(disableQuickAccess);
                    }
                }

                if (unpc::mode == unpc::EMode::Proxy || unpc::mode == unpc::EMode::Injected)
                {
                    float overlayFontSize = settings.OverlayFontSize.get();
                    if (sliderFloat("Font Size",
                                    "##OverlayFontSize",
                                    overlayFontSize,
                                    10,
                                    20,
                                    "%.0f",
                                    settings.OverlayFontSize.description().c_str()))
                    {
                        settings.OverlayFontSize.set(std::roundf(overlayFontSize));
                    }
                }

                ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Players", nullptr, tabFlags(4)))
            {
                markTabActive(4);
                renderPlayerListTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Hotkeys", nullptr, tabFlags(5)))
            {
                markTabActive(5);
                hotkeysTabActive = true;
                // Fill the available tab height with a scrollable list.
                unpc::hotkeyManager.renderHotkeys(ImGui::GetContentRegionAvail().y);
                ImGui::EndTabItem();
            }
#ifndef BUILDING_ON_GITHUB
            if (ImGui::BeginTabItem("Developer", nullptr, tabFlags(6)))
            {
                markTabActive(6);
                re::debugMenu();

                ImGui::EndTabItem();
            }
#endif // BUILDING_ON_GITHUB
            ImGui::EndTabBar();
            restoreLastTab = false;
        }
    }
    ImGui::EndChild();

    if (!hotkeysTabActive)
    {
        unpc::hotkeyManager.stopCapturing();
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Report issues on");
    ImGui::SameLine();
    if (textLink("GitHub"))
    {
        ShellExecuteA(nullptr, "open", "https://github.com/server-imp/UnhideNPCs/", nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::SameLine();

    const std::string version   = std::format("v{}", unpc::version::STRING);
    const float       textWidth = ImGui::CalcTextSize(version.c_str()).x;
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - textWidth - 2 * ImGui::GetStyle().ItemSpacing.x);
    ImGui::TextUnformatted(version.c_str());
}
