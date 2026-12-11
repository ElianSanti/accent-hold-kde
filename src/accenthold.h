// SPDX-License-Identifier: GPL-2.0-or-later
//
// Accent Hold for KDE Plasma: a fcitx5 module that brings the press-and-hold
// accent picker of Accent Hold (https://github.com/d101c/accent-hold) to the
// input method KDE uses on Wayland.
//
// The GNOME extension wraps GNOME Shell's input method so it sees every key
// typed into a text field before IBus does. On Plasma, KWin hands keys to
// fcitx5 through the Wayland input-method protocol; this module watches them
// at the same point (EventWatcherPhase::PreInputMethod, before the keyboard
// layout engine) and drives the same state machine (holdmachine.h).
#pragma once

#include "accenttable.h"
#include "holdmachine.h"

#include <fcitx-config/configuration.h>
#include <fcitx-config/iniparser.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/key.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/event.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/instance.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fcitx {

FCITX_CONFIGURATION(
    AccentHoldConfig,
    Option<bool> pressAndHold{
        this, "PressAndHold", "Mantener pulsada una letra muestra sus variantes",
        true};
    Option<int, IntConstrain> holdMs{this, "HoldMs",
                                     "Tiempo que hay que mantener la letra (ms)",
                                     400, IntConstrain(150, 2000)};
    Option<bool> pickOnRelease{
        this, "PickOnRelease",
        "Elegir al soltar la letra (mover con flechas mientras se mantiene)",
        false};
    Option<bool> shortcutEnabled{this, "ShortcutEnabled",
                                 "Activar el atajo del selector", true};
    KeyListOption triggerKey{this,
                             "TriggerKey",
                             "Atajo del selector",
                             {Key("Control+Super+E")},
                             KeyListConstrain()};
    Option<int, IntConstrain> delayMs{
        this, "DelayMs", "Retardo antes de abrir el selector del atajo (ms)", 0,
        IntConstrain(0, 1000)};
    Option<int, IntConstrain> popupTimeoutMs{
        this, "PopupTimeoutMs", "Cierre automático de la ventana (ms)", 6000,
        IntConstrain(1000, 60000)};
    Option<std::vector<std::string>> layouts{
        this, "Layouts",
        "Distribuciones donde está activo (vacío = todas), p. ej. keyboard-es",
        {}};
    Option<std::vector<std::string>> accents{
        this, "Accents", "Caracteres: una línea por letra, p. ej. «e é è ê»",
        accenthold::defaultAccentLines()};);

// A one-shot timer that is never destroyed from inside its own callback: the
// event source is created once and only re-armed or disabled afterwards.
class OneShotTimer {
public:
    void start(EventLoop &loop, int ms, std::function<void()> fn);
    void stop();

private:
    std::unique_ptr<EventSourceTime> source_;
    std::function<void()> fn_;
};

class AccentHold;

// Per input context state: the press-and-hold machine and the shortcut
// picker. Keeping it per context means a replacement can only land in the
// text field that received the letter (the extension checks the window).
class AccentHoldState : public InputContextProperty {
public:
    AccentHoldState(AccentHold *parent, InputContext *ic);

    enum class Picker { Off, AwaitLetter, Variants };

    AccentHold *parent_;
    InputContext *ic_;
    accenthold::HoldMachine machine_;
    OneShotTimer hold_, commit_, timeout_, pickerDelay_, pickerTimeout_;
    int armRun_ = -1;

    Picker picker_ = Picker::Off;
    std::vector<std::string> pickerVariants_;
    int pickerIndex_ = 0;
    std::set<uint32_t> pickerSwallowed_;
};

class AccentHold : public AddonInstance {
public:
    explicit AccentHold(Instance *instance);
    ~AccentHold() override;

    void reloadConfig() override;
    const Configuration *getConfig() const override { return &config_; }
    void setConfig(const RawConfig &config) override;

    const AccentHoldConfig &config() const { return config_; }
    const accenthold::Table &table() const { return table_; }

    void candidateClicked(InputContext *ic, int index);

private:
    static constexpr char configFile[] = "conf/accenthold.conf";

    void keyEvent(KeyEvent &event);
    bool active(InputContext *ic) const;
    void run(AccentHoldState *st,
             const std::vector<accenthold::Action> &actions);
    void cancel(AccentHoldState *st);
    void show(AccentHoldState *st, const std::vector<std::string> &candidates,
              int index);
    void highlight(InputContext *ic, int index);
    void hide(AccentHoldState *st);
    void replace(AccentHoldState *st, const std::string &base,
                 const std::string &text);
    int surroundingRunFor(InputContext *ic, const std::string &base) const;

    // Shortcut picker.
    void startPicker(AccentHoldState *st);
    void openPicker(AccentHoldState *st);
    void pickerKey(AccentHoldState *st, KeyEvent &event);
    void pickerMove(AccentHoldState *st, int step);
    void pickerChoose(AccentHoldState *st, int index);
    void closePicker(AccentHoldState *st);

    Instance *instance_;
    AccentHoldConfig config_;
    accenthold::Table table_;
    FactoryFor<AccentHoldState> factory_;
    std::vector<std::unique_ptr<HandlerTableEntry<EventHandler>>> handlers_;
};

class AccentHoldFactory : public AddonFactory {
    AddonInstance *create(AddonManager *manager) override;
};

} // namespace fcitx
