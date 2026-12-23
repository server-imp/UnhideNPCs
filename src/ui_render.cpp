#include "ui.hpp"

#include "MumbleLink.hpp"
#include "hook.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "unpc.hpp"

#include <shellapi.h>
#include <version.hpp>

namespace
{
    constexpr size_t CheckboxGroupColumns = 3;

    float checkboxGroupMaxLabelWidth             = 0.0f;
    float checkboxGroupCurrentFrameMaxLabelWidth = 0.0f;
    int   checkboxGroupLastFrame                 = -1;

    void beginCheckboxGroupFrame()
    {
        const int frame = ImGui::GetFrameCount();
        if (frame == checkboxGroupLastFrame)
        {
            return;
        }

        if (checkboxGroupCurrentFrameMaxLabelWidth > 0.0f)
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
} // namespace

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
    const float  columnSpacing    = checkboxGroupColumnSpacing(maxLabelWidth);

    if (label)
    {
        ImGui::TextUnformatted(label);
        if (tooltip)
        {
            ui::tooltip(tooltip);
        }
    }

    auto result = false;

    for (size_t i = 0; i < count; ++i)
    {
        const size_t column = i % CheckboxGroupColumns;
        const size_t row    = i / CheckboxGroupColumns;

        const auto& item = items[i];

        const float y = initialCursorPos.y + static_cast<float>(row) * rowHeight;
        const float x = initialCursorPos.x + ui::labelOffset + static_cast<float>(column) * columnSpacing;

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

    const ImVec2 groupMin(initialScreenPos.x - spacing.x, initialScreenPos.y - spacing.y);
    const ImVec2 groupMax(initialScreenPos.x + ui::labelOffset
                              + static_cast<float>(CheckboxGroupColumns - 1) * columnSpacing + checkBoxSize + spacing.x,
                          initialScreenPos.y + static_cast<float>(totalRows) * rowHeight);

    ImVec4 borderColor = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
    borderColor.x += 0.12f;
    borderColor.y += 0.12f;
    borderColor.z += 0.12f;
    borderColor.w = 1.0f;

    const bool  hovered        = ImGui::IsMouseHoveringRect(groupMin, groupMax);
    const ImU32 borderColorU32 = hovered ? ImGui::GetColorU32(ImGuiCol_ButtonHovered) : ImGui::GetColorU32(borderColor);

    ImGui::GetWindowDrawList()->AddRect(groupMin, groupMax, borderColorU32, ImGui::GetStyle().ChildRounding);

    // Move cursor below entire group
    ImGui::SetCursorPos(ImVec2(initialCursorPos.x, initialCursorPos.y + static_cast<float>(totalRows) * rowHeight));

    return result;
}

bool
ui::combo(const char* label, const char* id, int& value, const char* const* items, const size_t count, const char* tip)
{
    const float initialCursorX = ImGui::GetCursorPosX();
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

    const float fullWidth = ImGui::GetContentRegionAvail().x;
    const float textWidth = ImGui::CalcTextSize(text).x;

    float lineWidth = (fullWidth - textWidth - style.ItemSpacing.x * 2.0f) * 0.5f;
    if (lineWidth < 1.0f)
    {
        lineWidth = 1.0f;
    }

    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    ImDrawList*  draw   = ImGui::GetWindowDrawList();

    const float y = cursor.y + ImGui::GetTextLineHeight() * 0.5f;

    const ImU32 color = ImGui::GetColorU32(ImGuiCol_Separator);

    // Left line
    draw->AddLine(ImVec2(cursor.x, y), ImVec2(cursor.x + lineWidth, y), color);

    // Text
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lineWidth + style.ItemSpacing.x);
    ImGui::TextUnformatted(text);

    // Right line
    const ImVec2 textEnd = ImGui::GetItemRectMax();

    draw->AddLine(ImVec2(textEnd.x + style.ItemSpacing.x, y), ImVec2(cursor.x + fullWidth, y), color);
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

    const ImU32 color = ImGui::GetColorU32(hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button);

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
    ImGui::TextColored({1.0f, 0.f, 0.f, 255}, "%s", text);
}

static const char* ranks[] = {"Normal", "Veteran", "Elite", "Champion", "Legendary"};
static const char* modes[] = {"Both", "Attackable", "Non-Attackable"};

static const char* instanceModes[] = {"Always On", "Disabled in instances", "Instances only"};

static std::vector<const char*> profileOptions {};

static void renderProfileOptions()
{
    static char profileNameBuffer[64] {};
    int         selected = unpc::settings->ActiveProfile.get();

    if (profileOptions.empty())
    {
        for (const auto& child : unpc::settings->children())
        {
            profileOptions.push_back(child->name().c_str());
        }

        strcpy_s(profileNameBuffer, sizeof(profileNameBuffer), unpc::settings->children()[selected]->name().c_str());
    }

    if (ui::combo("Profile", "##profile", selected, profileOptions.data(), profileOptions.size(), "The profile to use"))
    {
        unpc::settings->ActiveProfile.set(selected);
        profileOptions.clear();
        ++re::forceVisibility;
    }

    if (ui::textboxButton(
            "##profileName", "New Profile Name", profileNameBuffer, std::size(profileNameBuffer), "Rename Profile"))
    {
        if (unpc::settings->ActiveProfile.get() > 0 && profileNameBuffer[0])
        {
            unpc::settings->renameProfile(unpc::settings->children()[unpc::settings->ActiveProfile.get()]->name(),
                                          profileNameBuffer);
            profileOptions.clear();
            ++re::forceVisibility;
        }
    }

    if (ui::button("New Profile"))
    {
        const char* newName = profileNameBuffer[0] ? profileNameBuffer : "Profile";
        auto        i       = 0;
        auto        name    = std::format("{}", newName);
        while (unpc::settings->profileExists(name))
        {
            ++i;
            name = std::format("{} {}", newName, i);
        }
        unpc::settings->addProfile(name);
        unpc::settings->ActiveProfile.set(static_cast<int32_t>(unpc::settings->children().size()) - 1);
        profileOptions.clear();
        ++re::forceVisibility;
    }

    if (ui::button("Remove Profile"))
    {
        const int i = unpc::settings->ActiveProfile.get();
        if (i > 0)
        {
            unpc::settings->ActiveProfile.set(i - 1);
            unpc::settings->removeProfile(unpc::settings->children()[i]->name());
            profileOptions.clear();
            ++re::forceVisibility;
        }
    }
    ui::tooltip("Remove current profile");
}

void ui::renderOptions()
{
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

    renderProfileOptions();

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
                {        "NPCs",profile.UnhideNPCs.description().c_str(),&unhideNPCs,&unhideNPCsChanged                                                                                             },
                {     "Players", profile.UnhidePlayers.description().c_str(), &unhidePlayers,    &unhidePlayersChanged},
                {"Player-Owned",   profile.PlayerOwned.description().c_str(),   &playerOwned,      &playerOwnedChanged},
                {      "Target",
                 profile.AlwaysShowTarget.description().c_str(),
                 &alwaysShowTarget,
                 &alwaysShowTargetChanged                                                                             }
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
    ui::errorText("NPCs is required by \"Hide Off-Screen\"\nTry using \"Max NPCs\" before disabling this", error1);
    ui::errorText("Players is required by \"Hide Off-Screen\"\nTry using \"Max Players\" before disabling this",
                  error2);
    ui::errorText(
        "Player-Owned is required by \"Hide Off-Screen\"\nTry using \"Max Player-Owned\" before disabling\nthis",
        error3);
    ImGui::NewLine();

    bool unhideLowQuality      = profile.UnhideLowQuality.get();
    bool unhideMountLowQuality = profile.UnhideMountLowQuality.get();
    bool unhideLowQualityChanged {}, unhideMountLowQualityChanged {};

    if (checkboxGroup(
            "Basic Models",
            "Use basic models when unhiding",
            std::vector<CheckboxGroupEntry> {
                {   "All",profile.UnhideLowQuality.description().c_str(),&unhideLowQuality,&unhideLowQualityChanged                   },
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
    ImGui::NewLine();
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

    separatorText("Hide");

    if (checkbox("Hide Off-Screen", "##hideOffScreen", hideOffScreen, profile.HideOffScreen.description().c_str()))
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

    bool hideAllPlayersChanged {}, hideBlockedPlayersChanged {}, hideNonGroupPlayersChanged {}, hideStrangersChanged {},
        hideNonGuildPlayersChanged {}, hideNonFriendPlayersChanged {};
    bool hidePlayers         = profile.HidePlayers.get();
    bool hideBlockedPlayers  = profile.HideBlockedPlayers.get();
    bool hideNonGroupMembers = profile.HideNonGroupMembers.get();
    bool hideStrangers       = profile.HideStrangers.get();
    bool hideNonGuildMembers = profile.HideNonGuildMembers.get();
    bool hideNonFriends      = profile.HideNonFriends.get();

    if (checkboxGroup(
            "Players",
            "Players that match the selected criteria will be hidden",
            std::vector<CheckboxGroupEntry> {
                {        "All",profile.HidePlayers.description().c_str(),&hidePlayers,&hideAllPlayersChanged                                                                                            },
                {    "Blocked",
                 profile.HideBlockedPlayers.description().c_str(),
                 &hideBlockedPlayers,
                 &hideBlockedPlayersChanged                                                                              },
                {  "Non-Group",
                 profile.HideNonGroupMembers.description().c_str(),
                 &hideNonGroupMembers,
                 &hideNonGroupPlayersChanged                                                                             },
                {  "Strangers", profile.HideStrangers.description().c_str(), &hideStrangers,        &hideStrangersChanged},
                {  "Non-Guild",
                 profile.HideNonGuildMembers.description().c_str(),
                 &hideNonGuildMembers,
                 &hideNonGuildPlayersChanged                                                                             },
                {"Non-Friends",
                 profile.HideNonFriends.description().c_str(),
                 &hideNonFriends,
                 &hideNonFriendPlayersChanged                                                                            }
    }))
    {
        if (hideAllPlayersChanged)
        {
            profile.HidePlayers.set(hidePlayers);
        }
        if (hideBlockedPlayersChanged)
        {
            profile.HideBlockedPlayers.set(hideBlockedPlayers);
        }
        if (hideNonGroupPlayersChanged)
        {
            profile.HideNonGroupMembers.set(hideNonGroupMembers);
        }
        if (hideStrangersChanged)
        {
            profile.HideStrangers.set(hideStrangers);
        }
        if (hideNonGuildPlayersChanged)
        {
            profile.HideNonGuildMembers.set(hideNonGuildMembers);
        }
        if (hideNonFriendPlayersChanged)
        {
            profile.HideNonFriends.set(hideNonFriends);
        }
    }
    ImGui::NewLine();

    bool hideAllPlayerOwnedChanged {}, hideBlockedPlayerOwnedChanged {}, hideNonGroupPlayerOwnedChanged {},
        hideStrangersOwnedChanged {}, hideNonGuildPlayerOwnedChanged {}, hideNonFriendPlayerOwnedChanged {},
        hideMyOwnedChanged {}, hideOwnedInstancesChanged {};
    bool hidePlayerOwned          = profile.HidePlayerOwned.get();
    bool hideBlockedPlayersOwned  = profile.HideBlockedPlayersOwned.get();
    bool hideNonGroupMembersOwned = profile.HideNonGroupMembersOwned.get();
    bool hideStrangersOwned       = profile.HideStrangersOwned.get();
    bool hideNonGuildMembersOwned = profile.HideNonGuildMembersOwned.get();
    bool hideNonFriendsOwned      = profile.HideNonFriendsOwned.get();
    bool hidePlayerOwnedSelf      = profile.HidePlayerOwnedSelf.get();
    bool hideOwnedInstance        = profile.HideOwnedInstances.get();

    if (checkboxGroup(
            "Player-Owned",
            "Characters that are owned by the selected type of players will be hidden",
            std::vector<CheckboxGroupEntry> {
                {        "All",profile.HidePlayerOwned.description().c_str(),&hidePlayerOwned,&hideAllPlayerOwnedChanged                                                                                                        },
                {    "Blocked",
                 profile.HideBlockedPlayersOwned.description().c_str(),
                 &hideBlockedPlayersOwned,
                 &hideBlockedPlayerOwnedChanged                                                                                    },
                {  "Non-Group",
                 profile.HideNonGroupMembersOwned.description().c_str(),
                 &hideNonGroupMembersOwned,
                 &hideNonGroupPlayerOwnedChanged                                                                                   },
                {  "Strangers",
                 profile.HideStrangersOwned.description().c_str(),
                 &hideStrangersOwned,
                 &hideStrangersOwnedChanged                                                                                        },
                {  "Non-Guild",
                 profile.HideNonGuildMembersOwned.description().c_str(),
                 &hideNonGuildMembersOwned,
                 &hideNonGuildPlayerOwnedChanged                                                                                   },
                {"Non-Friends",
                 profile.HideNonFriendsOwned.description().c_str(),
                 &hideNonFriendsOwned,
                 &hideNonFriendPlayerOwnedChanged                                                                                  },
                {       "Mine", profile.HidePlayerOwnedSelf.description().c_str(), &hidePlayerOwnedSelf,        &hideMyOwnedChanged},
                {  "Instances",
                 profile.HideOwnedInstances.description().c_str(),
                 &hideOwnedInstance,
                 &hideOwnedInstancesChanged                                                                                        }
    }))
    {
        if (hideAllPlayerOwnedChanged)
        {
            profile.HidePlayerOwned.set(hidePlayerOwned);
        }
        if (hideBlockedPlayerOwnedChanged)
        {
            profile.HideBlockedPlayersOwned.set(hideBlockedPlayersOwned);
        }
        if (hideNonGroupPlayerOwnedChanged)
        {
            profile.HideNonGroupMembersOwned.set(hideNonGroupMembersOwned);
        }
        if (hideStrangersOwnedChanged)
        {
            profile.HideStrangersOwned.set(hideStrangersOwned);
        }
        if (hideNonGuildPlayerOwnedChanged)
        {
            profile.HideNonGuildMembersOwned.set(hideNonGuildMembersOwned);
        }
        if (hideNonFriendPlayerOwnedChanged)
        {
            profile.HideNonFriendsOwned.set(hideNonFriendsOwned);
        }
        if (hideMyOwnedChanged)
        {
            profile.HidePlayerOwnedSelf.set(hidePlayerOwnedSelf);
        }
        if (hideOwnedInstancesChanged)
        {
            profile.HideOwnedInstances.set(hideOwnedInstance);
        }
    }
    ImGui::NewLine();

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
    ImGui::NewLine();

    bool hideNameTagsHiddenOnlyChanged {}, hideNameTagsCombatOnlyChanged {}, hideNameTagsPlayersChanged {},
        hideNameTagsPlayerOwnedChanged {}, hideNameTagsStrangersChanged {}, hideNameTagsNPCsChanged {},
        hideNameTagsAltUnhideChanged {};
    bool hideNameTagsHiddenOnly  = profile.HideNameTagsHiddenOnly.get();
    bool hideNameTagsCombatOnly  = profile.HideNameTagsCombatOnly.get();
    bool hideNameTagsPlayers     = profile.HideNameTagsPlayers.get();
    bool hideNameTagsPlayerOwned = profile.HideNameTagsPlayerOwned.get();
    bool hideNameTagsStrangers   = profile.HideNameTagsStrangers.get();
    bool hideNameTagsNPCs        = profile.HideNameTagsNPCs.get();
    bool hideNameTagsAltUnhide   = profile.HideNameTagsAltUnhide.get();
    if (checkboxGroup(
            "Nametags",
            "Hide nametags for the selected characters",
            std::vector<CheckboxGroupEntry> {
                {"Hidden Only",
                 profile.HideNameTagsHiddenOnly.description().c_str(),
                 &hideNameTagsHiddenOnly,
                 &hideNameTagsHiddenOnlyChanged                                                                            },
                {"Combat Only",
                 profile.HideNameTagsCombatOnly.description().c_str(),
                 &hideNameTagsCombatOnly,
                 &hideNameTagsCombatOnlyChanged                                                                            },
                {    "Players",
                 profile.HideNameTagsPlayers.description().c_str(),
                 &hideNameTagsPlayers,
                 &hideNameTagsPlayersChanged                                                                               },
                {      "Owned",
                 profile.HideNameTagsPlayerOwned.description().c_str(),
                 &hideNameTagsPlayerOwned,
                 &hideNameTagsPlayerOwnedChanged                                                                           },
                {  "Strangers",
                 profile.HideNameTagsStrangers.description().c_str(),
                 &hideNameTagsStrangers,
                 &hideNameTagsStrangersChanged                                                                             },
                {       "NPCs", profile.HideNameTagsNPCs.description().c_str(), &hideNameTagsNPCs, &hideNameTagsNPCsChanged},
                { "Alt Unhide",
                 profile.HideNameTagsAltUnhide.description().c_str(),
                 &hideNameTagsAltUnhide,
                 &hideNameTagsAltUnhideChanged                                                                             }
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
        if (hideNameTagsPlayersChanged)
        {
            profile.HideNameTagsPlayers.set(hideNameTagsPlayers);
        }
        if (hideNameTagsPlayerOwnedChanged)
        {
            profile.HideNameTagsPlayerOwned.set(hideNameTagsPlayerOwned);
        }
        if (hideNameTagsStrangersChanged)
        {
            profile.HideNameTagsStrangers.set(hideNameTagsStrangers);
        }
        if (hideNameTagsNPCsChanged)
        {
            profile.HideNameTagsNPCs.set(hideNameTagsNPCs);
        }
        if (hideNameTagsAltUnhideChanged)
        {
            profile.HideNameTagsAltUnhide.set(hideNameTagsAltUnhide);
        }
    }

    ImGui::NewLine();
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
    ImGui::NewLine();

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
    separatorText("Misc");
    std::vector<CheckboxGroupEntry> entries {};
    bool                            forceConsoleChanged {}, loadScreenBoostChanged {}, closeOnEscapeChanged {};
    bool                            forceConsole    = settings.ForceConsole.get();
    bool                            loadScreenBoost = settings.LoadScreenBoost.get();
    bool                            closeOnEscape   = settings.CloseOnEscape.get();

    entries.emplace_back("Console", settings.ForceConsole.description().c_str(), &forceConsole, &forceConsoleChanged);
    entries.emplace_back(
        "Loading Boost", settings.LoadScreenBoost.description().c_str(), &loadScreenBoost, &loadScreenBoostChanged);
    entries.emplace_back(
        "Esc To Close", settings.CloseOnEscape.description().c_str(), &closeOnEscape, &closeOnEscapeChanged);

    if (unpc::mode == unpc::EMode::Nexus)
    {
        goto footer;
    }

footer:
    if (checkboxGroup(nullptr, nullptr, entries))
    {
        if (forceConsoleChanged)
        {
            settings.ForceConsole.set(forceConsole);
            unpc::logger->setConsole(forceConsole);
        }
        if (loadScreenBoostChanged)
        {
            settings.LoadScreenBoost.set(loadScreenBoost);
        }
        if (closeOnEscapeChanged)
        {
            settings.CloseOnEscape.set(closeOnEscape);
        }
    }
    ImGui::NewLine();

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

    if (ImGui::Button("Force Visibility", {labelOffset + fieldWidth, 30}))
    {
        ++re::forceVisibility;
    }
    tooltip("Forces all characters to be visible for the next frame\n"
            "Useful for \"resetting\" things after modifying any settings.");

    if (ImGui::TreeNodeEx("Hotkeys", ImGuiTreeNodeFlags_NoTreePushOnOpen))
    {
        unpc::hotkeyManager.renderHotkeys();
    }
    else
    {
        unpc::hotkeyManager.stopCapturing();
    }

    if (ImGui::TreeNodeEx("Debug Stats", ImGuiTreeNodeFlags_NoTreePushOnOpen))
    {
        if (ImGui::BeginTable("DebugStats", 3, ImGuiTableFlags_SizingFixedFit))
        {
            ImGui::TableSetupColumn("Type");
            ImGui::TableSetupColumn("Visible");
            ImGui::TableSetupColumn("Hidden");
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

            ImGui::EndTable();
        }
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    }

    re::debugMenu();

    ImGui::NewLine();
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
