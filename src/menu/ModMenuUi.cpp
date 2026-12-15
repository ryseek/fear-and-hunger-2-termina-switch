#include "ModMenuUi.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>

namespace {

std::string lowerStr(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

const ImVec4 kWarn(1.0f, 0.78f, 0.25f, 1.0f);
const ImVec4 kDim(0.62f, 0.66f, 0.72f, 1.0f);

std::string buttonName(const std::string& button) {
    if (button == "STICK_L") return "Left stick click";
    if (button == "STICK_R") return "Right stick click";
    return button;
}

std::string languageName(const std::string& code) {
    if (code == "en") return "English";
    if (code == "fr") return "Fran\xc3\xa7" "ais";
    if (code == "de") return "Deutsch";
    if (code == "es") return "Espa\xc3\xb1" "ol";
    if (code == "it") return "Italiano";
    if (code == "pt") return "Portugu\xc3\xaa" "s";
    if (code == "ja") return "Japanese";
    if (code == "zh") return "Chinese";
    if (code == "ko") return "Korean";
    std::string u = code;
    for (char& c : u) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    return u;
}

} // namespace

bool ModMenuUi::draw(const Header& header, ImVec2 display) {
    const float marginX = 40.f, marginY = 36.f, gap = 20.f;
    const float leftW = std::max(360.f, display.x * 0.43f);
    const float h = display.y - marginY * 2;

    bool applied = false;
    const bool focusNow = focusFirst_;
    if (focusNow) ImGui::SetNextWindowFocus();             // the pad starts in the mod list, not in the details pane
    ImGui::SetNextWindowPos(ImVec2(marginX, marginY));
    ImGui::SetNextWindowSize(ImVec2(leftW, h));
    ImGui::Begin(header.title.c_str(), nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings);

    bool active = model_.masterActive();
    if (ImGui::Checkbox("Mods active", &active)) model_.setMasterActive(active);
    rects_.master = ImGui::GetItemRectMin();
    if (!header.status.empty()) {
        float w = ImGui::CalcTextSize(header.status.c_str()).x;
        ImGui::SameLine(ImGui::GetWindowWidth() - w - ImGui::GetStyle().WindowPadding.x);
        ImGui::TextUnformatted(header.status.c_str());
    }

    if (ImGui::BeginTabBar("tabs")) {
        enum { kMods, kControls, kPlugins, kHelp, kSystem, kDebug };
        std::vector<int> ids = {kMods};
        if (controls_) ids.push_back(kControls);
        if (settings_) ids.push_back(kSystem);
        if (debug_ && debug_->available()) ids.push_back(kDebug);
        ids.push_back(kPlugins);
        ids.push_back(kHelp);
        const char* names[] = {"Mods", "Controls", "Plugins", "Help", "System", "Debug"};
        const int n = (int)ids.size();
        if (tabStep_ != 0) { tab_ = (tab_ + tabStep_ + n) % n; focusTab_ = true; }
        for (int i = 0; i < n; i++) {
            ImGuiTabItemFlags f = (tabStep_ != 0 && tab_ == i) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(names[ids[i]], nullptr, f)) {
                if (tabStep_ == 0) tab_ = i;
                tabId_ = ids[i];
                if (ids[i] == kMods) tabMods();
                else if (ids[i] == kControls) tabControls();
                else if (ids[i] == kSystem) tabSystem();
                else if (ids[i] == kDebug) tabDebug();
                else if (ids[i] == kPlugins) tabPlugins();
                else tabHelp();
                ImGui::EndTabItem();
            }
        }
        tabStep_ = 0;
        focusTab_ = false;
        ImGui::EndTabBar();
    }

    // Apply / Reset live at the bottom of the left window, whatever the tab.
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetFrameHeight() * 2 -
                         ImGui::GetStyle().WindowPadding.y - ImGui::GetStyle().ItemSpacing.y);
    ImGui::Separator();
    planLine(model_.plan());
    bool dirty = model_.dirty();
    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button("Apply")) confirm_ = true;             // every Apply restarts the game: ask first (confirmRestart)
    rects_.apply = ImGui::GetItemRectMin();
    ImGui::SameLine();
    if (ImGui::Button("Reset")) model_.reset();
    rects_.reset = ImGui::GetItemRectMin();
    ImGui::EndDisabled();
    ImGui::End();

    infoPane(ImVec2(marginX + leftW + gap, marginY), ImVec2(display.x - marginX * 2 - leftW - gap, 240.f));
    if (confirmRestart(display)) applied = true;
    if (focusNow) focusFirst_ = false;
    return applied;
}

// Moves the pad cursor onto the widget that follows (once, after L/R switched tabs), so Up/Down then works inside the new tab
// instead of walking the tab bar.
void ModMenuUi::takeFocus() {
    if (!focusTab_) return;
    focusTab_ = false;
    ImGui::SetKeyboardFocusHere();
    ImGui::SetNavCursorVisible(true);
}

void ModMenuUi::planLine(const ModMenuModel::Plan&) {
    if (!model_.dirty()) {
        ImGui::TextColored(kDim, "No pending changes");
        return;
    }
    ImGui::TextColored(kWarn, "Applying mods restarts the game. Save first.");
}

// Apply restarts the game in a fresh runtime (back to the title), whatever changed, so it asks first. The pad cursor
// starts on Cancel: a second A press does not restart by accident. B cancels too (cancelConfirm, from the menu's B).
// Returns true when the player confirmed and the staged changes were applied.
bool ModMenuUi::confirmRestart(ImVec2 display) {
    const char* id = "Restart the game?###restart";
    if (!confirm_) return false;
    if (!ImGui::IsPopupOpen(id)) ImGui::OpenPopup(id);
    ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    bool done = false;
    if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                                ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextColored(kWarn, "Applying these changes restarts the game.");
        ImGui::TextUnformatted("You will lose progress since your last save.");
        ImGui::Spacing();
        if (ImGui::Button("Restart now")) {
            applied_ = model_.plan();
            applyFailed_ = !model_.apply();
            done = true;
        }
        rects_.confirm = ImGui::GetItemRectMin();
        ImGui::SameLine();
        bool cancel = ImGui::Button("Cancel") || cancelReq_;
        rects_.cancel = ImGui::GetItemRectMin();
        if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(-1); ImGui::SetNavCursorVisible(true); }
        if (done || cancel) { confirm_ = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    cancelReq_ = false;
    return done;
}

void ModMenuUi::tabMods() {
    const auto& rows = model_.rows();
    if (rows.empty()) {
        ImGui::TextUnformatted("No mods installed.");
        ImGui::TextColored(kDim, "sdmc:/switch/F2H2-nx/mods/");
        ImGui::Spacing();
        ImGui::TextWrapped("Use L and R to switch tabs. Open Controls to change bindings or System to show frame times.");
        return;
    }
    if (selected_ >= rows.size()) selected_ = rows.size() - 1;

    static const char* sortNames[] = {"Load order", "Name", "Enabled first"};
    if (ImGui::Button((std::string("Sort: ") + sortNames[sort_] + "###sort").c_str())) sort_ = (sort_ + 1) % 3;
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextUnformatted(sort_ == 0 ? "top loads first, bottom wins" : "display only");
    ImGui::PopStyleColor();

    std::vector<size_t> order(rows.size());
    for (size_t i = 0; i < order.size(); i++) order[i] = i;
    auto nameOf = [&](size_t i) { const Mod* m = model_.mod(i); return lowerStr(m ? m->name : rows[i].id); };
    switch (sort_) {
    case 1: std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return nameOf(a) < nameOf(b); }); break;
    case 2: std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return rows[a].enabled > rows[b].enabled; }); break;
    default: break;
    }

    for (size_t k = 0; k < order.size(); k++) {
        size_t i = order[k];
        const Mod* m = model_.mod(i);
        ImGui::PushID((int)i);
        if (k == 0) takeFocus();
        bool on = rows[i].enabled, byLanguage = m && !m->language.empty();
        ImGui::BeginDisabled(byLanguage);   // a translation follows Language (System tab)
        if (ImGui::Checkbox("##on", &on)) model_.toggle(i);
        ImGui::EndDisabled();
        if (focusFirst_ && k == 0) ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        std::string label = m ? m->name : rows[i].id;
        if (ImGui::Selectable(label.c_str(), selected_ == i)) selected_ = i;
        if (m && m->affectsSaves) {
            ImGui::SameLine();
            ImGui::TextColored(kWarn, "(saves)");
        }
        ImGui::PopID();
    }

    ImGui::Spacing();
    ImGui::BeginDisabled(sort_ != 0);                      // moving only makes sense in load order
    if (ImGui::Button("Move up")) {
        if (model_.moveUp(selected_)) selected_--;
    }
    ImGui::SameLine();
    if (ImGui::Button("Move down")) {
        if (model_.moveDown(selected_)) selected_++;
    }
    ImGui::EndDisabled();
}

void ModMenuUi::tabControls() {
    if (controlsSaveFailed_) ImGui::TextColored(kWarn, "Could not save controls.ini to the SD card.");
    else ImGui::TextColored(kDim, "A swaps buttons and saves immediately.");
    ImGui::Spacing();
    const auto& acts = ControlsModel::actions();
    for (size_t i = 0; i < acts.size(); i++) {
        ImGui::PushID((int)i);
        std::string text = std::string(acts[i].label) + "   " + buttonName(controls_->button(i));
        if (i == 0) takeFocus();
        if (ImGui::Button((text + "###bind").c_str(), ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
            controls_->cycle(i, +1);
            controlsSaveFailed_ = !controls_->save();
        }
        if (i + 1 == acts.size()) rects_.lastBinding = ImGui::GetItemRectMin();
        if (ImGui::IsItemFocused() || ImGui::IsItemHovered()) control_ = i;
        if (focusFirst_ && i == 0) ImGui::SetItemDefaultFocus();
        ImGui::PopID();
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(controls_->isDefault());
    if (ImGui::Button("Reset to defaults")) {
        controls_->resetDefaults();
        controlsSaveFailed_ = !controls_->save();
    }
    rects_.resetBindings = ImGui::GetItemRectMin();
    ImGui::EndDisabled();
}

void ModMenuUi::tabSystem() {
    int mhz = settings_->cpuMhz();
    std::string label = "Console default";
    for (const auto& o : SettingsModel::cpuOptions())
        if (o.mhz == mhz) label = o.label;
    takeFocus();
    if (ImGui::Button(("CPU clock:  " + label + "###cpu").c_str(), ImVec2(ImGui::GetContentRegionAvail().x, 0))) settings_->cycleCpu(+1);
    if (focusFirst_) ImGui::SetItemDefaultFocus();
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextWrapped("Press A to cycle through settings. Clock changes take effect immediately and persist across launches.");
    ImGui::PopStyleColor();
    ImGui::Spacing();
    // Language: the game as shipped (English) or a translation installed as a mod. Auto follows the console's language.
    {
        std::vector<std::string> langs = model_.languages();
        std::string cur = model_.language(), eff = model_.effectiveLanguage();
        std::string label = "Language:  " + (cur == "auto" ? "Auto (console: " + languageName(eff) + ")" : languageName(cur)) + "###lang";
        bool any = langs.size() > 2;
        ImGui::BeginDisabled(!any);
        if (ImGui::Button(label.c_str(), ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
            size_t k = 0;
            for (size_t i = 0; i < langs.size(); i++) if (langs[i] == cur) k = i;
            model_.setLanguage(langs[(k + 1) % langs.size()]);
        }
        ImGui::EndDisabled();
        bool running = false, staged = false;   // is a translation loaded now / after Apply
        for (size_t i = 0; i < model_.rows().size(); i++)
            if (const Mod* m = model_.mod(i))
                if (!m->language.empty()) { running |= m->enabled && model_.masterActive(); staged |= model_.rows()[i].enabled; }
        if (model_.language() != model_.committedLanguage() || running != staged)
            ImGui::TextColored(kWarn, "Press Apply to restart with the new language.");
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::TextWrapped(any ? "Auto uses the console language if you have the translation installed. Otherwise the game runs in English."
                               : "No translations installed. The game runs in English.");
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    bool ov = settings_->overlay();
    if (ImGui::Checkbox("Performance overlay", &ov)) settings_->toggleOverlay();
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextWrapped("Frames per second, time per frame (game code, waiting for the screen), memory, CPU clock and where you "
                       "are, in the top-left corner.");
    ImGui::PopStyleColor();
}

void ModMenuUi::tabPlugins() {
    bool any = false;
    ImGui::TextColored(kDim, "Plugins added or changed by enabled mods");
    for (size_t i = 0; i < model_.rows().size(); i++) {
        const Mod* m = model_.mod(i);
        if (!m || !model_.rows()[i].enabled) continue;
        for (const PluginEntry& p : m->plugins) {
            ImGui::BulletText("%s  (adds, from %s)", p.name.c_str(), m->name.c_str());
            any = true;
        }
        for (const ParamOverride& o : m->paramOverrides) {
            ImGui::BulletText("%s  (%zu parameter%s, from %s)", o.plugin.c_str(), o.params.size(),
                              o.params.size() == 1 ? "" : "s", m->name.c_str());
            any = true;
        }
    }
    if (!any) ImGui::TextColored(kDim, "None. Only the base game's plugins run.");
    if (!model_.masterActive()) ImGui::TextColored(kWarn, "Mods are switched off, so none of this applies.");
}

void ModMenuUi::tabHelp() {
    ImGui::TextWrapped("Hold - for 2 seconds to pause Termina and open this menu. Change tabs with L and R. Press B to resume.");
    ImGui::Spacing();
    ImGui::TextWrapped("Controls, clock and overlay settings save immediately. Apply restarts the game to load mods and translations. "
                       "Reset cancels pending mod changes.");
    ImGui::Spacing();
    ImGui::TextWrapped("Save before restarting. You lose progress since the last save. Your save files stay in "
                       "sdmc:/switch/F2H2-nx/save/.");
    ImGui::Spacing();
    ImGui::TextWrapped("Put each mod in its own folder under sdmc:/switch/F2H2-nx/mods/ using the game's www layout. "
                       "Place translations in sdmc:/switch/F2H2-nx/languages/<code>/.");
    ImGui::Spacing();
    ImGui::TextColored(kWarn, "(saves)");
    ImGui::SameLine();
    ImGui::TextWrapped("marks a mod that changes data your saves depend on. Back up your saves before toggling it.");
}

void ModMenuUi::infoPane(ImVec2 pos, ImVec2 size) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("Details", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);   // read-only: the pad stays on the list

    if (tabId_ == 5 && debug_) {
        ImGui::TextUnformatted("Debug (testing)");
        ImGui::TextColored(kDim, "Now: map %d %s, x %d y %d", debug_->whereMap, debug_->whereName.c_str(), debug_->whereX,
                           debug_->whereY);
        std::string pending = debug_->commands();
        if (pending.empty()) ImGui::TextColored(kDim, "No changes. Close the menu (B) to go back to the game.");
        else {
            ImGui::TextUnformatted("Applied when the menu closes (B):");
            if (debug_->teleport) ImGui::BulletText("teleport to map %d %s", debug_->teleport, debug_->mapName(debug_->teleport).c_str());
            int n = 0;
            for (int g : debug_->give) n += g;
            if (n) ImGui::BulletText("%d item%s added", n, n == 1 ? "" : "s");
            if (debug_->heal) ImGui::BulletText("party healed");
            std::string set;
            for (const char* k : {"noclip", "god", "speed", "light", "lightlock", "fullbright"})
                if (pending.find(std::string(k) + " ") != std::string::npos) set += std::string(set.empty() ? "" : ", ") + k;
            if (!set.empty()) ImGui::BulletText("cheat settings: %s", set.c_str());
        }
        ImGui::TextColored(kWarn, "Cheats are saved with the game while they are on.");
        ImGui::End();
        return;
    }
    if (tabId_ == 4 && settings_) {
        ImGui::TextUnformatted("CPU clock");
        ImGui::TextColored(kDim, "Off by default");
        ImGui::TextWrapped("Off leaves the CPU clock to your console or clock manager. Auto requests higher speeds on busy maps. "
                           "A fixed setting requests the same speed throughout play. Higher speeds use more battery.");
        ImGui::End();
        return;
    }
    if (tabId_ == 1 && controls_) {
        const auto& a = ControlsModel::actions()[control_];
        ImGui::TextUnformatted(a.label);
        ImGui::TextColored(kDim, "Default button   %s", buttonName(a.defaultButton).c_str());
        ImGui::TextWrapped("%s", a.help);
        ImGui::Separator();
        ImGui::TextWrapped("Move with the left stick or D-pad. Use L and R to change tabs and B to close this menu.");
        ImGui::End();
        return;
    }
    const Mod* m = model_.mod(selected_);
    if (!m) {
        ImGui::TextColored(kDim, "Select a mod");
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted(m->name.c_str());
    if (!m->language.empty())
        ImGui::TextColored(kDim, "Translation (%s): switched by Language in the System tab%s.", languageName(m->language).c_str(),
                           m->widescreenOnly ? ", only with Widescreen" : "");
    if (m->affectsSaves) ImGui::TextColored(kWarn, "Changes data that existing saves rely on.");

    ImGui::Separator();
    ImGui::Text("Overrides %zu file%s", m->files.size(), m->files.size() == 1 ? "" : "s");
    auto ov = model_.overlaps(selected_);
    if (!ov.empty()) {
        int lost = 0;
        for (auto& o : ov) if (o.winner != m->id) lost++;
        ImGui::TextColored(kWarn, "%zu shared with other enabled mods, %d won by them", ov.size(), lost);
    }
    ImGui::End();
}

void ModMenuUi::tabDebug() {
    DebugModel& d = *debug_;
    static const char* pages[] = {"Cheats", "Teleport", "Items"};
    for (int i = 0; i < 3; i++) {
        if (i) ImGui::SameLine();
        const bool cur = debugPage_ == i;                  // the press below may change the page: pop what was pushed
        if (cur) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (cur) takeFocus();
        if (ImGui::Button(pages[i])) debugPage_ = i;
        if (cur) ImGui::PopStyleColor();
        if (i == 0 && focusFirst_) ImGui::SetItemDefaultFocus();
    }
    ImGui::Separator();
    // lists scroll inside their own panel, above the Apply row at the bottom of the window
    const float listH = ImGui::GetWindowHeight() - ImGui::GetCursorPosY() - ImGui::GetFrameHeight() * 3 - 24.f;
    const float w = ImGui::GetContentRegionAvail().x;
    // a slider the pad moves directly: Left/Right while it has the cursor (A then Left/Right also works, ImGui's own way)
    auto slider = [&](const char* label, int& v, int lo, int hi, int step, const char* fmt) {
        ImGui::SetNextItemWidth(w * 0.5f);
        ImGui::SliderInt(label, &v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemFocused() && !ImGui::IsItemActive()) {
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, true) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft, true))
                v = std::max(lo, (v - 1) / step * step);
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, true) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight, true))
                v = std::min(hi, (v / step + 1) * step);
        }
    };

    if (debugPage_ == 0) {
        ImGui::Checkbox("Walk through walls", &d.noclip);
        ImGui::Checkbox("God mode (party takes no damage)", &d.god);
        slider("Walk speed", d.speed, 1, 6, 1, d.speed == 4 ? "%d (normal)" : "%d");
        slider("Light radius", d.light, 0, 1500, 25, "%d");
        ImGui::Checkbox("Keep this light radius", &d.lightLock);
        ImGui::Checkbox("No darkness", &d.fullBright);
        ImGui::Checkbox("Heal party", &d.heal);
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::TextWrapped("A ticks a box, Left/Right moves a slider. Everything applies when you close the menu with B. The game normally changes the "
                           "light radius itself (torches, events): \"Keep\" holds yours.");
        ImGui::PopStyleColor();
    } else if (debugPage_ == 1) {
        if (d.teleport) {
            ImGui::TextColored(kWarn, "Teleport on close: %d %s", d.teleport, d.mapName(d.teleport).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("cancel")) d.teleport = 0;
        } else ImGui::TextColored(kDim, "A picks a map, B closes the menu and goes there");
        ImGui::BeginChild("maps", ImVec2(0, listH - ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
        for (const auto& m : d.maps()) {
            char b[160];
            snprintf(b, sizeof b, "%3d  %s", m.id, m.name.c_str());
            ImGui::PushID(m.id);
            if (ImGui::Selectable(b, d.teleport == m.id || (!d.teleport && m.id == d.whereMap))) d.teleport = m.id;
            ImGui::PopID();
        }
        ImGui::EndChild();
    } else {
        static const char* kinds[] = {"Items", "Weapons", "Armors"};
        static const char kindChar[] = {'i', 'w', 'a'};
        if (ImGui::Button((std::string("Category: ") + kinds[itemKind_] + "###cat").c_str())) itemKind_ = (itemKind_ + 1) % 3;
        ImGui::SameLine();
        ImGui::TextColored(kDim, "A adds one, X removes one");
        ImGui::BeginChild("items", ImVec2(0, listH - ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
        const auto& items = d.items();
        for (size_t i = 0; i < items.size(); i++) {
            if (items[i].kind != kindChar[itemKind_]) continue;
            char b[200];
            if (d.give[i]) snprintf(b, sizeof b, "%s  (have %d, +%d)", items[i].name.c_str(), items[i].owned, d.give[i]);
            else snprintf(b, sizeof b, "%s  (have %d)", items[i].name.c_str(), items[i].owned);
            ImGui::PushID((int)i);
            if (ImGui::Selectable(b, debugItem_ == i)) { debugItem_ = i; d.give[i]++; }
            if (ImGui::IsItemFocused()) {
                debugItem_ = i;
                if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false) && d.give[i] > 0) d.give[i]--;
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
}
