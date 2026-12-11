// SPDX-License-Identifier: GPL-2.0-or-later
#include "accenthold.h"

#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/eventloopinterface.h>
#include <fcitx-utils/keysym.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputmethodentry.h>
#include <fcitx/inputpanel.h>
#include <fcitx/text.h>
#include <fcitx/userinterface.h>

#include <algorithm>
#include <ctime>

namespace fcitx {

namespace {

using accenthold::ActionKind;

// Time given to the application to process a forwarded BackSpace before the
// replacement is committed (a terminal round-trips it through the shell).
constexpr int COMMIT_DELAY_MS = 120;
constexpr int BACKSPACE_EVCODE = 14;
constexpr int XKB_OFFSET = 8;

// fcitx5 marks repeats it generates itself with this bit; it is not a
// modifier, so it is kept out of the state the machine sees.
constexpr uint32_t REPEAT_BIT = static_cast<uint32_t>(KeyState::Repeat);

accenthold::KeyInfo describe(const KeyEvent &event) {
    const Key &raw = event.rawKey();
    const uint32_t sym = static_cast<uint32_t>(raw.sym());
    const int code = raw.code() >= XKB_OFFSET ? raw.code() - XKB_OFFSET : 0;
    const uint32_t states = static_cast<uint32_t>(raw.states()) & ~REPEAT_BIT;
    return accenthold::describeKey(sym, code, states, event.isRelease(),
                                   Key::keySymToUnicode(raw.sym()));
}

class AccentCandidateWord : public CandidateWord {
public:
    AccentCandidateWord(AccentHold *parent, int index, const std::string &text)
        : CandidateWord(Text(text)), parent_(parent), index_(index) {}

    // A click on the variant.
    void select(InputContext *ic) const override {
        parent_->candidateClicked(ic, index_);
    }

private:
    AccentHold *parent_;
    int index_;
};

std::unique_ptr<CommonCandidateList>
makeList(AccentHold *parent, const std::vector<std::string> &candidates,
         int index) {
    auto list = std::make_unique<CommonCandidateList>();
    std::vector<std::string> labels;
    for (int i = 0; i < accenthold::MAX_LABELS; i++)
        labels.push_back(std::to_string(i + 1) + " ");
    list->setLabels(labels);
    list->setPageSize(accenthold::MAX_LABELS);
    list->setLayoutHint(CandidateLayoutHint::Horizontal);
    for (int i = 0; i < static_cast<int>(candidates.size()); i++)
        list->append<AccentCandidateWord>(parent, i, candidates[i]);
    list->setGlobalCursorIndex(index);
    return list;
}

} // namespace

// -- OneShotTimer -----------------------------------------------------------

void OneShotTimer::start(EventLoop &loop, int ms, std::function<void()> fn) {
    fn_ = std::move(fn);
    const uint64_t when =
        now(CLOCK_MONOTONIC) + static_cast<uint64_t>(std::max(0, ms)) * 1000;
    if (!source_) {
        // Accuracy 1 ms: sd-event reads 0 as its 250 ms default, which would
        // make a 400 ms hold take up to 650 ms.
        source_ = loop.addTimeEvent(CLOCK_MONOTONIC, when, 1000,
                                    [this](EventSourceTime *, uint64_t) {
                                        auto fn = fn_;
                                        if (fn)
                                            fn();
                                        return true;
                                    });
        source_->setOneShot();
        return;
    }
    source_->setTime(when);
    source_->setOneShot();
}

void OneShotTimer::stop() {
    if (source_)
        source_->setEnabled(false);
}

// -- state ------------------------------------------------------------------

AccentHoldState::AccentHoldState(AccentHold *parent, InputContext *ic)
    : parent_(parent), ic_(ic),
      machine_([parent]() -> const accenthold::Table & { return parent->table(); },
               [parent] { return *parent->config().pickOnRelease; }) {}

// -- addon ------------------------------------------------------------------

AccentHold::AccentHold(Instance *instance)
    : instance_(instance), factory_([this](InputContext &ic) {
          return new AccentHoldState(this, &ic);
      }) {
    instance_->inputContextManager().registerProperty("accentHoldState",
                                                      &factory_);
    reloadConfig();

    handlers_.emplace_back(instance_->watchEvent(
        EventType::InputContextKeyEvent, EventWatcherPhase::PreInputMethod,
        [this](Event &event) { keyEvent(static_cast<KeyEvent &>(event)); }));

    // Focus change or another input method: drop everything, including a
    // replacement still waiting for its BackSpace to be processed. A reset
    // does not cancel: clients reset the context when the forwarded letter
    // gets inserted.
    auto drop = [this](Event &event) {
        auto *ic = static_cast<InputContextEvent &>(event).inputContext();
        auto *st = ic->propertyFor(&factory_);
        cancel(st);
        closePicker(st);
    };
    handlers_.emplace_back(instance_->watchEvent(
        EventType::InputContextFocusOut, EventWatcherPhase::Default, drop));
    handlers_.emplace_back(
        instance_->watchEvent(EventType::InputContextSwitchInputMethod,
                              EventWatcherPhase::Default, drop));
}

AccentHold::~AccentHold() = default;

void AccentHold::reloadConfig() {
    readAsIni(config_, configFile);
    table_ = accenthold::parseAccentLines(*config_.accents);
}

void AccentHold::setConfig(const RawConfig &config) {
    config_.load(config, true);
    safeSaveAsIni(config_, configFile);
    table_ = accenthold::parseAccentLines(*config_.accents);
}

// Only on plain keyboard layouts: an input method engine (Pinyin, Anthy...)
// handles the keys itself, as the extension leaves IBus engines alone. Never
// in password fields.
bool AccentHold::active(InputContext *ic) const {
    if (ic->capabilityFlags().test(CapabilityFlag::Password))
        return false;
    const InputMethodEntry *entry = instance_->inputMethodEntry(ic);
    if (!entry || entry->addon() != "keyboard")
        return false;
    const auto &wanted = *config_.layouts;
    if (wanted.empty())
        return true;
    const std::string &name = entry->uniqueName(); // keyboard-es
    const std::string layout =
        name.rfind("keyboard-", 0) == 0 ? name.substr(9) : name; // es
    return std::find(wanted.begin(), wanted.end(), name) != wanted.end() ||
           std::find(wanted.begin(), wanted.end(), layout) != wanted.end();
}

void AccentHold::keyEvent(KeyEvent &event) {
    auto *ic = event.inputContext();
    auto *st = ic->propertyFor(&factory_);

    if (st->picker_ != AccentHoldState::Picker::Off ||
        st->pickerSwallowed_.count(static_cast<uint32_t>(event.rawKey().sym()))) {
        pickerKey(st, event);
        return;
    }

    if (!event.isRelease() && *config_.shortcutEnabled && active(ic) &&
        event.key().checkKeyList(*config_.triggerKey)) {
        cancel(st);
        st->pickerSwallowed_.insert(
            static_cast<uint32_t>(event.rawKey().sym()));
        event.filterAndAccept();
        startPicker(st);
        return;
    }

    if (!*config_.pressAndHold || !active(ic)) {
        if (st->machine_.state() != accenthold::State::Idle)
            cancel(st);
        return;
    }

    auto result = st->machine_.key(describe(event));
    run(st, result.actions);
    if (result.consumed)
        event.filterAndAccept();
}

void AccentHold::run(AccentHoldState *st,
                     const std::vector<accenthold::Action> &actions) {
    for (const auto &action : actions) {
        switch (action.kind) {
        case ActionKind::Arm: {
            // The letter is not in the application yet: remember how many
            // identical letters already precede the cursor, to delete only
            // what gets inserted from now on.
            st->armRun_ = surroundingRunFor(st->ic_, action.key.ch);
            st->hold_.start(instance_->eventLoop(), *config_.holdMs, [this, st] {
                run(st, st->machine_.holdElapsed());
            });
            break;
        }
        case ActionKind::Disarm:
            st->hold_.stop();
            break;
        case ActionKind::Release:
            // Tell the application the held key is up so it stops any
            // repeat of its own. The real release, forwarded later, is a
            // second release of an already released key, which is ignored.
            st->ic_->forwardKey(Key(static_cast<KeySym>(action.key.keyval),
                                    KeyStates(action.key.state),
                                    action.key.keycode + XKB_OFFSET),
                                true);
            break;
        case ActionKind::Show:
            show(st, action.candidates, action.index);
            break;
        case ActionKind::Move:
            highlight(st->ic_, action.index);
            break;
        case ActionKind::Hide:
            hide(st);
            break;
        case ActionKind::Replace:
            replace(st, action.base, action.text);
            break;
        }
    }
}

void AccentHold::cancel(AccentHoldState *st) {
    run(st, st->machine_.cancel());
    st->hold_.stop();
    st->commit_.stop();
}

// -- variants popup -----------------------------------------------------------

// fcitx5 draws the list next to the text cursor (KWin places the input
// panel surface there), so the placement logic of the extension is not
// needed.
void AccentHold::show(AccentHoldState *st,
                      const std::vector<std::string> &candidates, int index) {
    auto *ic = st->ic_;
    ic->inputPanel().setCandidateList(makeList(this, candidates, index));
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
    // Failsafe: never leave the popup up.
    st->timeout_.start(instance_->eventLoop(),
                       std::max(1000, *config_.popupTimeoutMs), [this, st] {
                           cancel(st);
                           closePicker(st);
                       });
}

void AccentHold::highlight(InputContext *ic, int index) {
    auto list = ic->inputPanel().candidateList();
    if (auto *common = dynamic_cast<CommonCandidateList *>(list.get())) {
        common->setGlobalCursorIndex(index);
        ic->updateUserInterface(UserInterfaceComponent::InputPanel);
    }
}

void AccentHold::hide(AccentHoldState *st) {
    st->timeout_.stop();
    auto *ic = st->ic_;
    ic->inputPanel().setCandidateList(nullptr);
    ic->inputPanel().setAuxUp(Text());
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
}

void AccentHold::candidateClicked(InputContext *ic, int index) {
    auto *st = ic->propertyFor(&factory_);
    if (st->picker_ == AccentHoldState::Picker::Variants) {
        pickerChoose(st, index);
        return;
    }
    run(st, st->machine_.candidateClicked(index));
}

// -- text replacement -------------------------------------------------------

int AccentHold::surroundingRunFor(InputContext *ic,
                                  const std::string &base) const {
    if (!ic->capabilityFlags().test(CapabilityFlag::SurroundingText))
        return -1;
    const auto &s = ic->surroundingText();
    return accenthold::surroundingRun(s.isValid(), s.text(),
                                      static_cast<int>(s.cursor()),
                                      static_cast<int>(s.anchor()), base);
}

// The letter was inserted by the application itself (possibly several times
// if it repeated the key): delete what was inserted, then commit the variant.
void AccentHold::replace(AccentHoldState *st, const std::string &base,
                         const std::string &text) {
    auto *ic = st->ic_;
    const int count =
        accenthold::deletableCount(st->armRun_, surroundingRunFor(ic, base));
    if (count > 0) {
        ic->deleteSurroundingText(-count, count);
        ic->commitString(text);
        return;
    }
    // No usable surrounding text (terminals, XWayland applications): one
    // BackSpace for the letter, then the variant once it was processed.
    const Key backspace(FcitxKey_BackSpace, KeyStates(),
                        BACKSPACE_EVCODE + XKB_OFFSET);
    ic->forwardKey(backspace, false);
    ic->forwardKey(backspace, true);
    st->commit_.start(instance_->eventLoop(), COMMIT_DELAY_MS, [st, text] {
        if (st->ic_->hasFocus())
            st->ic_->commitString(text);
    });
}

// -- shortcut picker --------------------------------------------------------
//
// Two phases, as in the extension's accentPicker.js: wait for a base letter,
// then show its variants. While it is open every key press is swallowed (the
// extension takes a modal grab); releases are swallowed only for presses that
// were.

void AccentHold::startPicker(AccentHoldState *st) {
    const int delay = std::max(0, *config_.delayMs);
    if (delay == 0) {
        openPicker(st);
        return;
    }
    st->pickerDelay_.start(instance_->eventLoop(), delay,
                           [this, st] { openPicker(st); });
}

void AccentHold::openPicker(AccentHoldState *st) {
    auto *ic = st->ic_;
    st->picker_ = AccentHoldState::Picker::AwaitLetter;
    st->pickerVariants_.clear();
    st->pickerIndex_ = 0;
    ic->inputPanel().setCandidateList(nullptr);
    ic->inputPanel().setAuxUp(Text("Escribe una letra…"));
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
    st->pickerTimeout_.start(instance_->eventLoop(),
                             std::max(1000, *config_.popupTimeoutMs),
                             [this, st] { closePicker(st); });
}

void AccentHold::pickerKey(AccentHoldState *st, KeyEvent &event) {
    const auto sym = static_cast<uint32_t>(event.rawKey().sym());
    if (event.isRelease()) {
        if (st->pickerSwallowed_.erase(sym))
            event.filterAndAccept();
        return;
    }
    event.filterAndAccept();
    st->pickerSwallowed_.insert(sym);
    if (st->picker_ == AccentHoldState::Picker::Off)
        return; // a repeat of a key swallowed before the picker closed

    const auto key = describe(event);
    if (key.name == "Escape") {
        closePicker(st);
        return;
    }
    if (st->picker_ == AccentHoldState::Picker::AwaitLetter) {
        if (key.modifier)
            return;
        auto it = key.ch.empty() ? table_.end() : table_.find(key.ch);
        if (it == table_.end() || it->second.empty()) {
            closePicker(st);
            return;
        }
        st->picker_ = AccentHoldState::Picker::Variants;
        const size_t n =
            std::min<size_t>(it->second.size(), accenthold::MAX_LABELS);
        st->pickerVariants_.assign(it->second.begin(), it->second.begin() + n);
        st->pickerIndex_ = 0;
        auto *ic = st->ic_;
        ic->inputPanel().setAuxUp(Text());
        ic->inputPanel().setCandidateList(
            makeList(this, st->pickerVariants_, 0));
        ic->updateUserInterface(UserInterfaceComponent::InputPanel);
        return;
    }

    // Variants.
    if (key.modifier)
        return;
    if (key.name == "Left") {
        pickerMove(st, -1);
        return;
    }
    if (key.name == "Right") {
        pickerMove(st, 1);
        return;
    }
    if (key.name == "Return" || key.name == "KP_Enter" || key.name == "space") {
        pickerChoose(st, st->pickerIndex_);
        return;
    }
    int index = -1;
    if (key.keycode >= accenthold::DIGIT_ROW_FIRST &&
        key.keycode <= accenthold::DIGIT_ROW_LAST)
        index = key.keycode - accenthold::DIGIT_ROW_FIRST;
    else if (key.keyval >= FcitxKey_1 && key.keyval <= FcitxKey_9)
        index = static_cast<int>(key.keyval - FcitxKey_1);
    else if (key.keypadDigit >= 0)
        index = key.keypadDigit;
    if (index >= 0) {
        if (index < static_cast<int>(st->pickerVariants_.size()))
            pickerChoose(st, index);
        return;
    }
    closePicker(st);
}

// The shortcut picker stops at the ends, as in the extension.
void AccentHold::pickerMove(AccentHoldState *st, int step) {
    const int n = static_cast<int>(st->pickerVariants_.size());
    if (n == 0)
        return;
    st->pickerIndex_ = std::clamp(st->pickerIndex_ + step, 0, n - 1);
    highlight(st->ic_, st->pickerIndex_);
}

void AccentHold::pickerChoose(AccentHoldState *st, int index) {
    if (index < 0 || index >= static_cast<int>(st->pickerVariants_.size()))
        return;
    const std::string text = st->pickerVariants_[index];
    closePicker(st);
    st->ic_->commitString(text);
}

void AccentHold::closePicker(AccentHoldState *st) {
    st->pickerDelay_.stop();
    st->pickerTimeout_.stop();
    if (st->picker_ == AccentHoldState::Picker::Off)
        return;
    st->picker_ = AccentHoldState::Picker::Off;
    st->pickerVariants_.clear();
    hide(st);
}

AddonInstance *AccentHoldFactory::create(AddonManager *manager) {
    return new AccentHold(manager->instance());
}

} // namespace fcitx

FCITX_ADDON_FACTORY_V2(accenthold, fcitx::AccentHoldFactory);
