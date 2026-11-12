#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace nerveui {
struct Theme {
    const char* name;
    juce::uint32 background,panel,raised,line,text,dim,accent,accent2,blood;
};
int themeCount();
const Theme& palette(int index);
int savedTheme();
void saveTheme(int index);
}
