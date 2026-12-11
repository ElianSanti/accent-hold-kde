// SPDX-License-Identifier: GPL-2.0-or-later
//
// Press-and-hold state machine, free of fcitx5 includes so it can be tested on
// its own. Faithful port of extension/holdMachine.js from Accent Hold
// (https://github.com/d101c/accent-hold): a tapped letter is forwarded to the
// application right away, holding an accentable letter for `HoldMs` opens the
// variants, and picking one replaces the letter that was already inserted.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace accenthold {

// Hardware (evdev) keycodes of the digit row: KEY_1 = 2 ... KEY_9 = 10. The
// digit row is selected by position so it works on AZERTY, QWERTZ, ...
constexpr int DIGIT_ROW_FIRST = 2;
constexpr int DIGIT_ROW_LAST = 10;
constexpr int MAX_LABELS = DIGIT_ROW_LAST - DIGIT_ROW_FIRST + 1;

enum class State { Idle, Armed, Open };

// Base character (one UTF-8 character) -> variants.
using Table = std::map<std::string, std::vector<std::string>>;

// Modifier bits (X11 values, the same in fcitx5 KeyState) that turn a letter
// into a shortcut rather than text: Control, Alt (Mod1), Mod3
// (ISO_Level5_Shift on layouts that have it), Super (Mod4), and the
// Super/Hyper/Meta virtual bits.
constexpr uint32_t SHORTCUT_MASK = (1u << 2) | (1u << 3) | (1u << 5) |
                                   (1u << 6) | (1u << 26) | (1u << 27) |
                                   (1u << 28);

// A key event. `keycode` is the evdev code, `state` the modifier mask of the
// press, `ch` the UTF-8 text the key produces ('' for non-printing keys),
// `name` is set for navigation keys only, `keypadDigit` is 0..8 for keypad
// 1..9, else -1.
struct KeyInfo {
    uint32_t keyval = 0;
    int keycode = 0;
    uint32_t state = 0;
    std::string ch;
    bool release = false;
    bool shortcut = false;
    bool modifier = false;
    std::string name;
    int keypadDigit = -1;
};

enum class ActionKind { Arm, Disarm, Release, Show, Move, Hide, Replace };

struct Action {
    Action(ActionKind k) : kind(k) {} // NOLINT: implicit on purpose
    ActionKind kind;
    KeyInfo key;                         // Arm, Release
    std::vector<std::string> candidates; // Show
    int index = 0;                       // Show, Move
    std::string base, text;              // Replace
};

struct Result {
    bool consumed = false;
    std::vector<Action> actions;
};

namespace detail {
inline const std::set<std::string> &navPrev() {
    static const std::set<std::string> s{"Left", "Up", "KP_Left", "KP_Up",
                                         "ISO_Left_Tab"};
    return s;
}
inline const std::set<std::string> &navNext() {
    static const std::set<std::string> s{"Right", "Down", "KP_Right",
                                         "KP_Down", "Tab"};
    return s;
}
// Enter picks the highlighted variant. Space never picks: a pause followed
// by a space is "e ", not "é"; it closes the variants and goes on.
inline bool isConfirm(const std::string &n) {
    return n == "Return" || n == "KP_Enter";
}
inline bool isDismiss(const std::string &n) { return n == "space"; }
inline bool isCancel(const std::string &n) { return n == "Escape"; }
} // namespace detail

// Keysym -> name for the navigation keys the machine understands, '' else.
inline std::string navKeyName(uint32_t keyval) {
    static const std::map<uint32_t, std::string> names{
        {0xff51, "Left"},     {0xff52, "Up"},         {0xff53, "Right"},
        {0xff54, "Down"},     {0xff09, "Tab"},        {0xfe20, "ISO_Left_Tab"},
        {0xff0d, "Return"},   {0xff8d, "KP_Enter"},   {0x0020, "space"},
        {0xff1b, "Escape"},   {0xff96, "KP_Left"},    {0xff97, "KP_Up"},
        {0xff98, "KP_Right"}, {0xff99, "KP_Down"},
    };
    auto it = names.find(keyval);
    return it == names.end() ? std::string() : it->second;
}

inline bool isModifierKeysym(uint32_t keyval) {
    static const std::set<uint32_t> mods{
        0xffe1, 0xffe2, // Shift_L/R
        0xffe3, 0xffe4, // Control_L/R
        0xffe9, 0xffea, // Alt_L/R
        0xffe7, 0xffe8, // Meta_L/R
        0xffeb, 0xffec, // Super_L/R
        0xffed, 0xffee, // Hyper_L/R
        0xffe5, 0xffe6, // Caps_Lock, Shift_Lock
        0xff7f, 0xff14, // Num_Lock, Scroll_Lock
        0xfe03, 0xfe11, // ISO_Level3_Shift, ISO_Level5_Shift
        0xff7e,         // Mode_switch
        0xfe08, 0xfe0a, // ISO_Next_Group, ISO_Prev_Group
        0xff20,         // Multi_key
    };
    return mods.count(keyval) != 0;
}

// Encode one code point as UTF-8; control and other non-printing code points
// give '' (the JS version drops \p{C}).
inline std::string printableUtf8(uint32_t cp) {
    if (cp == 0 || cp < 0x20 || (cp >= 0x7f && cp <= 0x9f) ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff ||
        (cp >= 0x200b && cp <= 0x200f) || (cp >= 0x202a && cp <= 0x202e) ||
        (cp >= 0x2060 && cp <= 0x2064) || cp == 0xfeff ||
        (cp >= 0xe000 && cp <= 0xf8ff)) {
        return {};
    }
    std::string out;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xc0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3f));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xe0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
        out += static_cast<char>(0x80 | (cp & 0x3f));
    } else {
        out += static_cast<char>(0xf0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3f));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
        out += static_cast<char>(0x80 | (cp & 0x3f));
    }
    return out;
}

// Split UTF-8 text into characters (code points). Invalid bytes count as one
// character each, which is enough to compare against a base letter.
inline std::vector<std::string> utf8Chars(const std::string &s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3
                                 : (c >> 3) == 30 ? 4 : 1;
        if (i + len > s.size())
            len = 1;
        out.push_back(s.substr(i, len));
        i += len;
    }
    return out;
}

// Build the key the machine works on from what the input method sees:
// keysym, evdev keycode, modifier state, release flag and the code point the
// keysym produces (0 for none).
inline KeyInfo describeKey(uint32_t keyval, int keycode, uint32_t state,
                           bool release, uint32_t unicode) {
    KeyInfo k;
    k.keyval = keyval;
    k.keycode = keycode;
    k.state = state;
    k.ch = printableUtf8(unicode);
    k.release = release;
    k.shortcut = (state & SHORTCUT_MASK) != 0;
    k.modifier = isModifierKeysym(keyval);
    k.name = navKeyName(keyval);
    if (keyval >= 0xffb1 && keyval <= 0xffb9) // KP_1 .. KP_9
        k.keypadDigit = static_cast<int>(keyval - 0xffb1);
    return k;
}

// Number of `base` characters right before the cursor in the surrounding
// text, or -1 when the surrounding text cannot be trusted. Only a collapsed
// cursor is usable: with a selection the next keystroke replaces it.
inline int surroundingRun(bool valid, const std::string &text, int cursor,
                          int anchor, const std::string &base) {
    if (!valid || cursor != anchor)
        return -1;
    auto chars = utf8Chars(text);
    if (cursor < 0 || cursor > static_cast<int>(chars.size()))
        return -1;
    int n = 0;
    while (n < cursor && chars[cursor - 1 - n] == base)
        n++;
    return n;
}

// How many characters to delete before the cursor when replacing the held
// letter: the letters the application inserted since the hold started.
// 0 means the surrounding text is unusable or stale: the caller falls back
// to a single BackSpace.
inline int deletableCount(int before, int now) {
    if (now < 1)
        return 0;
    if (before < 0)
        return 1;
    return now > before ? now - before : 0;
}

class HoldMachine {
public:
    explicit HoldMachine(
        std::function<const Table &()> getTable,
        std::function<bool()> pickOnRelease = [] { return false; })
        : getTable_(std::move(getTable)),
          pickOnRelease_(std::move(pickOnRelease)) {
        toIdle();
    }

    State state() const { return state_; }

    Result key(const KeyInfo &key) {
        // Keys whose press was swallowed and that are still down: their
        // repeats and release are swallowed too, whatever the state, so the
        // application never sees a release without its press.
        if (swallowed_.count(key.keyval)) {
            if (key.release)
                swallowed_.erase(key.keyval);
            return {true, {}};
        }
        const int held = held_;
        Result result;
        if (state_ == State::Open)
            result = keyOpen(key);
        else if (state_ == State::Armed)
            result = keyArmed(key);
        else
            result = keyIdle(key);
        // The held letter is the exception: its press reached the
        // application, so its release must too.
        if (result.consumed && !key.release && key.keycode != held)
            swallowed_.insert(key.keyval);
        return result;
    }

    std::vector<Action> holdElapsed() {
        if (state_ != State::Armed)
            return {};
        const Table &table = getTable_();
        auto it = table.find(base_);
        if (it == table.end() || it->second.empty()) {
            toIdle();
            return {};
        }
        state_ = State::Open;
        candidates_.assign(it->second.begin(),
                           it->second.begin() +
                               std::min<size_t>(it->second.size(), MAX_LABELS));
        // -1: nothing highlighted, nothing is picked until the arrows move.
        index_ = pickOnRelease_() ? -1 : 0;
        // The press reached the application and its release will not until
        // the user lets go: send a release now so the application stops its
        // own key repeat.
        Action release{ActionKind::Release};
        release.key = heldKey_;
        Action show{ActionKind::Show};
        show.candidates = candidates_;
        show.index = index_;
        return {release, show};
    }

    std::vector<Action> candidateClicked(int index) {
        if (state_ != State::Open || index < 0 ||
            index >= static_cast<int>(candidates_.size()))
            return {};
        return choose(index);
    }

    std::vector<Action> cancel() {
        std::vector<Action> actions;
        if (state_ == State::Open)
            actions.push_back({ActionKind::Hide});
        else if (state_ == State::Armed)
            actions.push_back({ActionKind::Disarm});
        toIdle();
        swallowed_.clear();
        return actions;
    }

private:
    Result keyIdle(const KeyInfo &key) {
        const Table &table = getTable_();
        auto it = key.ch.empty() ? table.end() : table.find(key.ch);
        if (!key.release && !key.shortcut && it != table.end() &&
            !it->second.empty()) {
            state_ = State::Armed;
            base_ = key.ch;
            // By keycode: releasing Shift changes the keyval, not the key.
            held_ = key.keycode;
            heldKey_ = key;
            Action arm{ActionKind::Arm};
            arm.key = key;
            return {false, {arm}};
        }
        return {false, {}};
    }

    Result keyArmed(const KeyInfo &key) {
        if (key.keycode == held_) {
            if (key.release) {
                // Quick tap: the letter is already in the application.
                toIdle();
                return {false, {{ActionKind::Disarm}}};
            }
            // A repeat of the held letter: never let it type a second one.
            return {true, {}};
        }
        if (key.release || key.modifier)
            return {false, {}};
        toIdle();
        Result result = keyIdle(key);
        result.actions.insert(result.actions.begin(), {ActionKind::Disarm});
        return result;
    }

    Result keyOpen(const KeyInfo &key) {
        if (key.keycode == held_) {
            if (key.release) {
                // The press reached the application, so must its release.
                if (pickOnRelease_()) {
                    Result result{false, {}};
                    if (index_ >= 0)
                        result.actions = choose(index_);
                    else
                        result.actions.emplace_back(ActionKind::Hide);
                    toIdle();
                    return result;
                }
                released_ = true;
                return {false, {}};
            }
            // Before the release: a key repeat, swallowed. After it: the
            // user typed the letter again, a new keystroke.
            if (!released_)
                return {true, {}};
            return newKey(key);
        }
        if (key.release || key.modifier)
            return {false, {}};

        const int index = digitIndex(key);
        if (index >= 0 && !key.shortcut) {
            if (index < static_cast<int>(candidates_.size()))
                return {true, choose(index)};
            return {true, {}};
        }
        const bool prev = detail::navPrev().count(key.name) != 0;
        const bool next = detail::navNext().count(key.name) != 0;
        if (prev || next) {
            const int n = static_cast<int>(candidates_.size());
            const int step = prev ? -1 : 1;
            index_ = (index_ < 0 && step < 0) ? n - 1
                                              : (index_ + step + n) % n;
            Action move{ActionKind::Move};
            move.index = index_;
            return {true, {move}};
        }
        if (detail::isConfirm(key.name) && index_ >= 0)
            return {true, choose(index_)};
        if (detail::isConfirm(key.name) || detail::isDismiss(key.name)) {
            toIdle();
            return {false, {{ActionKind::Hide}}};
        }
        if (detail::isCancel(key.name)) {
            toIdle();
            return {true, {{ActionKind::Hide}}};
        }
        return newKey(key);
    }

    // Anything else keeps the plain letter and is handled as a new key.
    Result newKey(const KeyInfo &key) {
        toIdle();
        Result result = keyIdle(key);
        result.actions.insert(result.actions.begin(), {ActionKind::Hide});
        return result;
    }

    std::vector<Action> choose(int index) {
        Action replace{ActionKind::Replace};
        replace.base = base_;
        replace.text = candidates_[index];
        toIdle();
        return {{ActionKind::Hide}, replace};
    }

    static int digitIndex(const KeyInfo &key) {
        if (key.keycode >= DIGIT_ROW_FIRST && key.keycode <= DIGIT_ROW_LAST)
            return key.keycode - DIGIT_ROW_FIRST;
        return key.keypadDigit;
    }

    void toIdle() {
        state_ = State::Idle;
        base_.clear();
        held_ = -1;
        heldKey_ = {};
        released_ = false;
        candidates_.clear();
        index_ = 0;
    }

    std::function<const Table &()> getTable_;
    std::function<bool()> pickOnRelease_;
    std::set<uint32_t> swallowed_;
    State state_ = State::Idle;
    std::string base_;
    int held_ = -1;
    KeyInfo heldKey_;
    bool released_ = false;
    std::vector<std::string> candidates_;
    int index_ = 0;
};

} // namespace accenthold
