#pragma once
#include <juce_core/juce_core.h>

// Every automatable control in Maestro. The beat pattern itself is not a parameter:
// it lives in the plugin state (see Pattern.h).
namespace Params
{
enum Index
{
    master, hiCut,
    sndA, volA, muteA, pitchA,          // A = ACCENT channel
    sndB, volB, muteB, pitchB,          // B = BEAT channel
    sndC, volC, muteC, pitchC,          // C = SUB (subdivision) channel
    swing, pocket, doubleTime,
    countMode, countWait, countEntry, countBars, countVol, countClick, afterCount,
    humanMode, humanAmount, humanLock, humanLoose,
    subdivision,
    countStyle, conductMode,            // added later: kept at the end so saved songs still load
    count
};

inline const char* const ids[count] {
    "master", "hiCut",
    "sndA", "volA", "muteA", "pitchA",
    "sndB", "volB", "muteB", "pitchB",
    "sndC", "volC", "muteC", "pitchC",
    "swing", "pocket", "doubleTime",
    "countMode", "countWait", "countEntry", "countBars", "countVol", "countClick", "afterCount",
    "humanMode", "humanAmount", "humanLock", "humanLoose",
    "subdivision",
    "countStyle", "conductMode"
};

inline const char* id (Index i) { return ids[i]; }

// The sound list. YOUR SAMPLE must stay last.
enum Sound
{
    Click, Beep, Clave, Woodblock, Cowbell, Shaker, Tambourine, Rim,
    Kick, Snare, HiHat, Kick808, Clap, ESnare, EHat, YourSample, NumSounds
};
inline const juce::StringArray soundNames {
    "CLICK", "BEEP", "CLAVE", "WOODBLOCK", "COWBELL", "SHAKER", "TAMBOURINE", "RIMSHOT",
    "KICK", "SNARE", "HI-HAT", "808 KICK", "CLAP", "E-SNARE", "E-HAT", "YOUR SAMPLE"
};

inline const juce::StringArray channelNames { "ACCENT", "BEAT", "SUB" };

enum CountMode { CountOff, CountFromPlay, CountAtBar };
inline const juce::StringArray countModeNames { "OFF", "FROM PLAY", "AT BAR" };
inline const juce::StringArray countBarsNames { "1 BAR", "2 BARS" };
inline const juce::StringArray afterNames     { "CLICK", "SILENT" };
inline const juce::StringArray countStyleNames { "1 TO N", "GROUPS" };   // count straight through, or restart at each group (7/8: 1 2, 1 2, 1 2 3)

enum ConductMode { ConductAuto, ConductAllBeats, ConductMainBeats };
inline const juce::StringArray conductNames { "AUTO", "ALL BEATS", "MAIN BEATS" };   // 6/8 in 6, or in 2; AUTO goes by the tempo

enum HumanMode { HumanOff, Rush, Drag, Breathe, PushPull };
inline const juce::StringArray humanNames { "OFF", "RUSH", "DRAG", "BREATHE", "PUSH-PULL" };
inline const juce::StringArray lockNames  { "1", "2", "4", "8" };
inline constexpr int lockBars[] { 1, 2, 4, 8 };

// what plays between the beats (on the SUB sound), for every beat that doesn't have its own setting
inline const juce::StringArray subdivisionNames { "OFF", "2 PER BEAT", "3 PER BEAT", "4 PER BEAT", "5 PER BEAT",
                                                  "6 PER BEAT", "7 PER BEAT", "8 PER BEAT", "12 PER BEAT", "16 PER BEAT" };
inline constexpr int subdivisionHits[] { 1, 2, 3, 4, 5, 6, 7, 8, 12, 16 };

constexpr int channelBase (int ch) { return sndA + ch * 4; }   // snd, vol, mute, pitch follow
}
