#include "APReload.h"
#include "virtualKey.h"
#include <algorithm>
#include <thread>

namespace APReload
{
    HWND hGameWindow;

    // Configurables
    std::string reloadVal = "F7";
    int reloadDelay = 10;
    bool skipMainMenu = true;
    bool autoReload = false;

    // Internal

    // On config(): set to the code of reloadVal, or fallback to F7
    int reloadKeyCode = VK_F7;

    void config(const toml::table& settings)
    {
        toml::table section;
        if (settings.contains("reload") && settings["reload"].is_table())
            section = *settings["reload"].as_table();

        reloadVal = section["key"].value_or(reloadVal);
        reloadVal = reloadVal.empty() ? "F7" : reloadVal;
        std::transform(reloadVal.begin(), reloadVal.end(), reloadVal.begin(), [](unsigned char c) { return std::toupper(c); });
        reloadKeyCode = GetReloadKeyCode(reloadVal);

        APLogger::print("reload key: %s (0x%X)\n", reloadVal.c_str(), reloadKeyCode);

        reloadDelay = std::clamp(section["delay"].value_or(10), 1, 10);
        APLogger::print("reload delay: %ims\n", reloadDelay * 100);

        skipMainMenu = section["skip_main_menu"].value_or(skipMainMenu);
        APLogger::print("reload skip_main_menu: %i\n", skipMainMenu);

        autoReload = section["auto_reload"].value_or(autoReload);
        APLogger::print("reload auto_reload: %i\n", autoReload);

        // DATA_TEST patch thanks to Debug mod: samyuu, nastys, vixen256, korenkonder, skyth
        WRITE_MEMORY(0x140441153, uint8_t, 0xE9, 0x1E, 0x00, 0x00, 0x00, 0x00);

        if (!hGameWindow)
            hGameWindow = GetActiveWindow();
    }

    void save(toml::table& settings)
    {
        toml::table config;
        config.insert("key", reloadVal);
        config.insert("delay", reloadDelay);
        config.insert("skip_main_menu", skipMainMenu);
        config.insert("auto_reload", autoReload);

        settings.insert("reload", config);
    }

    void scan()
    {
        if (!hGameWindow || GetForegroundWindow() != hGameWindow)
            return;

        static bool pressed = false;

        bool wasPressed = pressed;
        pressed = (GetAsyncKeyState(reloadKeyCode) & 0x8000) != 0;

        if (pressed && !wasPressed)
            run();
    }

    bool canChangeState()
    {
        const int* state = (int*)0x14CC61078;
        const int* substate = (int*)0x14CC61094;

        if (*state == 2 && *substate == 7 || *state == 0 /*|| *state == 3*/ || *state == 7) {
            // Init, test, and Cust. In game including FTUI, MV, practice, and results.
            // state 7: reproducible infinite load/crash when reloading on Cust screen with 4 or more charas.
            //          only covers main menu -> cust, not song list -> cust
            APLogger::print("Reloading blocked for state %i/%i\n", *state, *substate);
            return false;
        }

        APLogger::print("Reload < %i/%i\n", *state, *substate);
        return true;
    }

    void run()
    {
        if (!canChangeState())
            return;

        ChangeGameState(3);

        std::thread startup(sleepStartup);
        startup.detach();
    }

    void sleepStartup()
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(reloadDelay * 100));
        if (canChangeState())
            ChangeGameSubState(0, 1);
    }

    void ChangeGameState(int32_t state)
    {
        APLogger::print("Reload > %i\n", state);
        auto _ChangeGameState = reinterpret_cast<uint64_t(__fastcall*)(int32_t)>(0x1402C4BB0);
        _ChangeGameState(state);
    }

    void ChangeGameSubState(int32_t state, int32_t substate)
    {
        APLogger::print("Reload > %i/%i\n", state, substate);
        auto _ChangeGameSubState = reinterpret_cast<uint64_t(__fastcall*)(int32_t, int32_t)>(0x1527E49E0);
        _ChangeGameSubState(state, substate);
    }

    void ImGuiTab()
    {
        if (ImGui::CollapsingHeader("Reloading")) {
            int* state = (int*)0x14CC61078;

            if (*state == 0 || *state == 3) {
               if (ImGui::Button("Unstick")) ChangeGameState(1);
            }
            else {
                if (ImGui::Button("Reload game")) APReload::run();
            }

            ImGui::SameLine();
            ImGui::Text("Reload key: %s", reloadVal.c_str());
            HelpMarker("Can only be changed from settings file.");


            ImGui::SliderInt("Reload delay", &reloadDelay, 1, 10, NULL, ImGuiSliderFlags_AlwaysClamp);
            HelpMarker("How long to wait for the reload.\nLower is faster but may break.\nBest with DivaModLoader PR #36");

            ImGui::Checkbox("Skip main menu", &skipMainMenu);
            HelpMarker("Skip the main menu after title screen.\nUse with IntroPatch to skip to song select.");

            ImGui::Checkbox("Automatic reload", &autoReload);
            HelpMarker("When navigating to the song list, automatically reload if requested by another part of the mod.");
        }
    }
}
