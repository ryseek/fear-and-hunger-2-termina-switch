#pragma once
#include <string>
#include <vector>

// Termina's gamepad and keyboard actions, saved in controls.ini. The host supplies
// movement, the extra + menu shortcut and the - overlay shortcut separately.
class ControlsModel {
public:
    struct Action {
        const char* symbol;      // the name MV's Input knows the action by ("ok", "shift", "c", ...)
        const char* label;
        const char* help;
        const char* defaultButton;
    };

    static const std::vector<Action>& actions();
    static const std::vector<std::string>& buttons();     // the buttons an action may use

    explicit ControlsModel(std::string iniPath);

    void load();
    bool save() const;
    void resetDefaults();

    const std::string& button(size_t action) const { return bound_[action]; }
    // Moves `action` to the next/previous button; if another action already has it, the two swap.
    void cycle(size_t action, int dir);
    bool isDefault() const;

    std::string toJson() const;    // {"ok":"A","cancel":"B",...}

private:
    std::string ini_;
    std::vector<std::string> bound_;
};
