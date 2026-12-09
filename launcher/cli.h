#pragma once

#include <string_view>

namespace vcl {

// The raw command line after its first `count` arguments, with the original quoting kept
// (so "VImenuLauncher.exe game.exe -windowed "+map x"" passes `-windowed "+map x"` on
// verbatim). Arguments split on unquoted spaces/tabs; quotes toggle quoting.
inline std::wstring_view SkipArgs(std::wstring_view cmd, int count) {
    size_t i = 0;
    auto skipSpace = [&] {
        while (i < cmd.size() && (cmd[i] == L' ' || cmd[i] == L'\t')) {
            ++i;
        }
    };
    for (int n = 0; n < count; ++n) {
        skipSpace();
        bool quoted = false;
        while (i < cmd.size() && (quoted || (cmd[i] != L' ' && cmd[i] != L'\t'))) {
            if (cmd[i] == L'"') {
                quoted = !quoted;
            }
            ++i;
        }
    }
    skipSpace();
    return cmd.substr(i);
}

} // namespace vcl
