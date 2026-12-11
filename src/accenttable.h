// SPDX-License-Identifier: GPL-2.0-or-later
//
// Accent table: the default one from Accent Hold (extension/defaultAccents.js)
// and the parser of the table the user edits in the fcitx5 settings, one line
// per base character: "e é è ê ë" (spaces or commas, an optional ':' after
// the base letter).
#pragma once

#include "holdmachine.h"

#include <string>
#include <vector>

namespace accenthold {

inline const std::vector<std::string> &defaultAccentLines() {
    static const std::vector<std::string> lines{
        "a à á â ä æ ã å ā", "A À Á Â Ä Æ Ã Å Ā", "c ç ć č", "C Ç Ć Č",
        "e é è ê ë ē ė ę",   "E É È Ê Ë Ē Ė Ę",   "i î ï í ī į ì", "I Î Ï Í Ī Į Ì",
        "n ñ ń",             "N Ñ Ń",             "o ô ö ò ó œ ø õ ō",
        "O Ô Ö Ò Ó Œ Ø Õ Ō", "u û ü ù ú ū",       "U Û Ü Ù Ú Ū",   "y ÿ ý",
        "Y Ÿ Ý",             "s ß ś š",           "S Ś Š",         "z ž ź ż",
        "Z Ž Ź Ż",
    };
    return lines;
}

// Parse the lines. A line is kept when its base is exactly one character and
// it has at least one variant; anything else is skipped. When no line is
// usable the built-in table is used, as the original falls back on a
// malformed table instead of failing later on a key press.
inline Table parseAccentLines(const std::vector<std::string> &lines) {
    Table table;
    for (const auto &line : lines) {
        std::vector<std::string> tokens;
        std::string cur;
        for (char c : line + " ") {
            if (c == ' ' || c == '\t' || c == ',') {
                if (!cur.empty())
                    tokens.push_back(cur);
                cur.clear();
            } else {
                cur += c;
            }
        }
        if (tokens.size() >= 2 && tokens[0].size() > 1 &&
            tokens[0].back() == ':')
            tokens[0].pop_back();
        else if (tokens.size() >= 2 && tokens[1] == ":")
            tokens.erase(tokens.begin() + 1);
        if (tokens.size() < 2 || utf8Chars(tokens[0]).size() != 1)
            continue;
        table[tokens[0]] =
            std::vector<std::string>(tokens.begin() + 1, tokens.end());
    }
    if (table.empty() && &lines != &defaultAccentLines())
        return parseAccentLines(defaultAccentLines());
    return table;
}

} // namespace accenthold
