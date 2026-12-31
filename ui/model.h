#pragma once

#include "engine/settings.h"
#include "renderer/renderer_types.h"

#include <string>
#include <vector>

namespace obsidian {
class Player;
class Inventory;
struct StreamStats;
}

namespace obsidian::ui {

enum class Screen {
    MainMenu, Play, Servers, AddServer, CreateWorld, Settings, Loading, Game,
    Pause, Inventory, CreativeInventory, Chat, PlayerList, Disconnect
};

enum class SettingsPage { General, Video, Audio, Controls, Touch };

enum class UiAction {
    None, Play, Servers, Settings, SettingsGeneral, SettingsVideo, SettingsAudio,
    SettingsControls, SettingsTouch, Back, CreateWorld, ImportWorld, JoinWorld,
    AddServer, JoinServer, SaveServer, Resume, Pause, Inventory, CreativeInventory,
    Chat, PlayerList, Close, Quit, ConfirmQuit, Reconnect, SendChat, Craft,
    SelectHotbar, InventorySlot, GiveItem, ToggleFlight, DropItem, SaveAndQuit,
    ToggleFancy, ToggleLighting, ToggleClouds, ToggleVsync, ToggleTouch,
    ToggleAutoJump, ToggleFps, ResetSettings, RealmStatus, LANStatus,
    TouchForward, TouchBack, TouchLeft, TouchRight, TouchJump, TouchSneak,
    TouchSprint, TouchAttack, TouchUse, TouchFlyUp, TouchFlyDown
};

struct WorldSummary {
    std::string name;
    std::string seed;
    std::string last_played;
};

struct UiModel {
    Screen screen = Screen::MainMenu;
    Screen previous_screen = Screen::MainMenu;
    SettingsPage settings_page = SettingsPage::General;
    std::string server_name = "Local Server";
    std::string server_address = "127.0.0.1";
    int server_port = 19132;
    std::string server_port_input = "19132";
    std::string world_name = "Obsidian World";
    std::string world_seed = "867530900";
    float settings_scroll = 0.0f;
    std::vector<WorldSummary> worlds{{"Obsidian World", "867530900", "Just now"}};
    int selected_world = 0;
    std::string status = "Ready";
    std::string disconnect_reason;
    std::vector<std::string> chat_lines;
    std::string chat_draft;
    std::vector<std::string> player_list{"ObsidianPlayer"};
    float join_progress = 0.0f;
    std::string focused_field;
};

struct UiView {
    const class Player* player = nullptr;
    const class Inventory* inventory = nullptr;
    const FrameStats* stats = nullptr;
    const struct StreamStats* stream = nullptr;
    bool connected = false;
    float fps = 0.0f;
    std::string location;
};

} // namespace obsidian::ui
