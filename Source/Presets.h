#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "Pattern.h"

// The starting setup: a plain click, accent on the one. (No preset menu: Logic's own presets save setups.)
namespace Presets
{
struct Hit { int mask; };          // 1 = ACCENT, 2 = BEAT, 4 = SUB (add them up to layer)
struct Preset
{
    const char* name;
    int snd[3]; float vol[3]; float pitch[3];
    std::vector<std::vector<int>> beats;   // per beat: the masks of its hits (beats past the end repeat the last two)
    float swing = 0.0f;
    int countMode = Params::CountOff, countBars = 0; bool silentAfter = false;   // countBars: 0 = 1 bar, 1 = 2 bars
};

using namespace Params;
constexpr int A = 1, B = 2, C = 4;

inline const std::vector<Preset>& all()
{
    static const std::vector<Preset> list {
        { "Click",                { Click, Click, Click },       { 0, -3, -12 },  { 7, 0, 0 },     { { A }, { B } } },
    };
    return list;
}

inline void set (juce::AudioProcessorValueTreeState& apvts, Params::Index i, float plainValue)
{
    if (auto* p = apvts.getParameter (Params::id (i)))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

inline void apply (int index, juce::AudioProcessorValueTreeState& apvts, Pattern& pattern)
{
    const auto& list = all();
    if (index < 0 || index >= (int) list.size()) return;
    const auto& p = list[(size_t) index];

    for (int ch = 0; ch < 3; ++ch)
    {
        const auto base = channelBase (ch);
        set (apvts, (Index) base,       (float) p.snd[ch]);
        set (apvts, (Index) (base + 1), p.vol[ch]);
        set (apvts, (Index) (base + 2), 0.0f);
        set (apvts, (Index) (base + 3), p.pitch[ch]);
    }
    set (apvts, master, 0.0f);
    set (apvts, hiCut, 20000.0f);
    set (apvts, swing, p.swing * 100.0f);
    set (apvts, pocket, 0.0f);
    set (apvts, doubleTime, 0.0f);
    set (apvts, countMode, (float) p.countMode);
    set (apvts, countWait, 0.0f);
    set (apvts, countBars, (float) p.countBars);
    set (apvts, afterCount, p.silentAfter ? 1.0f : 0.0f);
    set (apvts, humanMode, 0.0f);
    set (apvts, subdivision, 0.0f);

    // the pattern: the listed beats, then repeats: with two listed, beat 2 carries on;
    // with four, the last two alternate (so grooves fill 6/8, 7/8...)
    const int listed = (int) p.beats.size();
    for (int b = 0; b < Pattern::maxBeats; ++b)
    {
        const int src = b < listed ? b : (listed <= 2 ? listed - 1 : listed - 2 + (b - listed) % 2);
        const auto& hits = p.beats[(size_t) src];
        int masks[Pattern::maxHits] {};
        for (size_t h = 0; h < hits.size() && h < (size_t) Pattern::maxHits; ++h) masks[h] = hits[h];
        pattern.setBeat (b, Pattern::pack ((int) hits.size(), masks));
    }
}
}
