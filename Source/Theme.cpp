#include "Theme.h"
namespace nerveui {
namespace {
constexpr Theme themes[]{
    {"DEFAULT",0xff0c0d11,0xff15171d,0xff1d2028,0xff2a2e38,0xffd8dce6,0xff7d8494,0xff00ffc8,0xff3fa7ff,0xffff2e55},
    {"BLUE",0xff0b0d14,0xff131826,0xff1b2133,0xff283048,0xffd8dcef,0xff7d84a0,0xff3d8bff,0xff7fd4ff,0xffff2e55},
    {"PURPLE",0xff0e0b14,0xff181326,0xff221b33,0xff332848,0xffe0d8ef,0xff887da0,0xffb36bff,0xff6f8bff,0xffff2e55},
    {"PINK",0xff140b11,0xff22131d,0xff2e1b28,0xff45283c,0xffefd8e6,0xffa07d94,0xffff5fc8,0xffff9de0,0xffff2e55},
    {"RED",0xff140b0b,0xff221313,0xff2e1b1b,0xff452828,0xffefd8d8,0xffa07d7d,0xffff3b3b,0xffff8a6a,0xffffb347},
    {"ORANGE",0xff140f0b,0xff221a13,0xff2e231b,0xff453528,0xffefe2d8,0xffa0897d,0xffff9a2e,0xffffd06a,0xffff2e55},
    {"YELLOW",0xff13120b,0xff211f13,0xff2c291b,0xff433e28,0xffefecd8,0xffa09c7d,0xffffe23b,0xfffff59a,0xffff2e55},
    {"GREEN",0xff0b130c,0xff132115,0xff1b2c1e,0xff28432c,0xffd8efdb,0xff7da082,0xff4dff6a,0xffb6ff5a,0xffff2e55},
    {"CYAN",0xff0b1214,0xff131f22,0xff1b2a2e,0xff284045,0xffd8ebef,0xff7d9aa0,0xff3ee0ff,0xff9af0ff,0xffff2e55},
    {"BLACK",0xff000000,0xff0a0a0a,0xff141414,0xff262626,0xffe6e6e6,0xff808080,0xfff0f0f0,0xffa0a0a0,0xffff2e55},
    {"WHITE",0xfff0f1f4,0xffffffff,0xffe4e6eb,0xffc9ccd4,0xff1b1d22,0xff6b707c,0xff222630,0xff2f6bff,0xffe0284a}
};
juce::File themeFile(){
    const bool testing=juce::SystemStats::getEnvironmentVariable("EGO_NERVE_OFFLINE_TEST",{})=="1";
    return juce::File::getSpecialLocation(testing?juce::File::tempDirectory:juce::File::userApplicationDataDirectory)
        .getChildFile(testing?"EgoNerveTests":"EgoNerve").getChildFile("theme.txt");
}
}
int themeCount(){return int(std::size(themes));}
const Theme& palette(int index){return themes[juce::jlimit(0,themeCount()-1,index)];}
int savedTheme(){return juce::jlimit(0,themeCount()-1,themeFile().loadFileAsString().trim().getIntValue());}
void saveTheme(int index){auto file=themeFile();if(file.getParentDirectory().createDirectory().wasOk())file.replaceWithText(juce::String(juce::jlimit(0,themeCount()-1,index)));}
}
