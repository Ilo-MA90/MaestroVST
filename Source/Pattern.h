#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <array>

// The beat pattern. Each beat has a state (ACCENT, BEAT or OFF, held in its first hit's channels)
// and normally follows the SUBDIVISION knob: the hits between beats play the SUB sound.
// A beat can instead have its own subdivision ("custom"), stored here as hits + channels per hit.
// One beat packs into a 64-bit word so the audio thread reads it lock-free.
//   bits 0-3: hits - 1      bits 4-51: 3 bits per hit (1 = ACCENT, 2 = BEAT, 4 = SUB)      bit 63: custom
class Pattern
{
public:
    static constexpr int maxBeats = 128, maxHits = 16;   // 16 hits: 64th notes in 4/4   // 128 beats: far past any real time signature

    Pattern() { setDefault(); }

    using Word = juce::uint64;
    static Word pack (int hits, const int* masks)
    {
        hits = juce::jlimit (1, maxHits, hits);
        Word w = (Word) (hits - 1);
        for (int h = 0; h < hits; ++h)
            w |= ((Word) (masks[h] & 7)) << (4 + 3 * h);
        return w;
    }
    static constexpr Word customFlag = (Word) 1 << 63;
    static int hitsOf (Word w)          { return (int) (w & 15u) + 1; }
    static bool isCustom (Word w)       { return (w & customFlag) != 0; }
    enum State { Off = 0, Accent = 1, Beat = 2 };
    static int stateOf (Word w)         { const int m = (int) ((w >> 4) & 7u); return (m & 1) ? Accent : (m & 2) ? Beat : Off; }
    static Word withFirstMask (Word w, int m0) { return (w & ~((Word) 7 << 4)) | ((Word) (m0 & 7) << 4); }

    // what actually plays: a custom beat as stored, otherwise the knob's subdivision on the SUB sound
    static Word resolve (Word w, int subdivision)
    {
        if (isCustom (w)) return w & ~customFlag;
        const int n = juce::jlimit (1, maxHits, subdivision);
        int m[maxHits] {};
        m[0] = (int) ((w >> 4) & 7u);
        for (int h = 1; h < n; ++h) m[h] = 4;
        return pack (n, m);
    }
    static int maskOf (Word w, int h)   { return (int) ((w >> (4 + 3 * h)) & 7u); }

    Word beat (int b) const noexcept    { return beats[(size_t) (b % maxBeats)].load (std::memory_order_relaxed); }
    void setBeat (int b, Word w)        { beats[(size_t) juce::jlimit (0, maxBeats - 1, b)].store (w); ++version; }

    int hits (int b) const                      { return hitsOf (beat (b)); }
    int mask (int b, int h) const               { return maskOf (beat (b), h); }

    void setState (int b, int state)
    {
        const auto w = beat (b);
        setBeat (b, withFirstMask (w, (maskOf (w, 0) & ~3) | (state & 3)));
    }
    void setCustom (int b, int hits)   // this beat gets its own subdivision
    {
        const auto w = beat (b);
        int m[maxHits] {};
        m[0] = maskOf (w, 0);
        for (int h = 1; h < hits; ++h) m[h] = 4;
        setBeat (b, pack (hits, m) | customFlag);
    }
    void clearCustom (int b)           // back to following the knob
    {
        int m[maxHits] { maskOf (beat (b), 0) };
        setBeat (b, pack (1, m));
    }

    void setHits (int b, int n)
    {
        int m[maxHits] {};
        const auto w = beat (b);
        for (int h = 0; h < maxHits; ++h) m[h] = h < hitsOf (w) ? maskOf (w, h) : 0;
        setBeat (b, pack (n, m));
    }

    void toggle (int b, int h, int channel)
    {
        const auto w = beat (b);
        int m[maxHits] {};
        for (int i = 0; i < hitsOf (w); ++i) m[i] = maskOf (w, i);
        if (h < hitsOf (w)) m[h] ^= (1 << channel);
        setBeat (b, pack (hitsOf (w), m));
    }

    // a plain click: ACCENT on beat 1, BEAT on the others
    void setDefault()
    {
        for (int b = 0; b < maxBeats; ++b)
        {
            int m[maxHits] { b == 0 ? 1 : 2 };
            beats[(size_t) b].store (pack (1, m));
        }
        ++version;
    }

    // "2:1,4;1:2;..." = hits:mask,mask per beat
    juce::String toString() const
    {
        juce::StringArray parts;
        for (int b = 0; b < maxBeats; ++b)
        {
            const auto w = beat (b);
            juce::StringArray m;
            for (int h = 0; h < hitsOf (w); ++h) m.add (juce::String (maskOf (w, h)));
            parts.add ((isCustom (w) ? "c" : "") + juce::String (hitsOf (w)) + ":" + m.joinIntoString (","));
        }
        return parts.joinIntoString (";");
    }

    void fromString (const juce::String& s)
    {
        if (s.isEmpty()) { setDefault(); return; }
        auto parts = juce::StringArray::fromTokens (s, ";", "");
        for (int b = 0; b < maxBeats; ++b)
        {
            if (b >= parts.size()) { int m[maxHits] { 2 }; beats[(size_t) b].store (pack (1, m)); continue; }
            const bool custom = parts[b].startsWith ("c");
            const auto part = custom ? parts[b].substring (1) : parts[b];
            const int hitsN = part.upToFirstOccurrenceOf (":", false, false).getIntValue();
            auto ms = juce::StringArray::fromTokens (part.fromFirstOccurrenceOf (":", false, false), ",", "");
            int m[maxHits] {};
            for (int h = 0; h < juce::jmin (maxHits, ms.size()); ++h) m[h] = ms[h].getIntValue();
            beats[(size_t) b].store (pack (custom ? juce::jmax (1, hitsN) : 1, m) | (custom ? customFlag : 0));
        }
        ++version;
    }

    // Accent grouping, e.g. 2+2+3 in 7/8: the first hit of each group's first beat gets the ACCENT pin,
    // every other beat's first hit gets BEAT. The rest of each beat (subdivisions, SUB pins) is left alone.
    void applyGrouping (const juce::Array<int>& groups, int num)
    {
        num = juce::jlimit (1, maxBeats, num);
        juce::Array<int> starts;
        int at = 0;
        for (int g : groups) { if (at < num) starts.add (at); at += juce::jmax (1, g); }
        for (int b = 0; b < num; ++b)
        {
            const auto w = beat (b);
            beats[(size_t) b].store (withFirstMask (w, (maskOf (w, 0) & ~3) | (starts.contains (b) ? 1 : 2)));
        }
        ++version;
    }

    // reads the grouping back from where the accents are: "2+2+3", or "" if beat 1 has no accent
    juce::String groupingOf (int num) const
    {
        num = juce::jlimit (1, maxBeats, num);
        if ((mask (0, 0) & 1) == 0) return {};
        juce::StringArray parts;
        int last = 0;
        for (int b = 1; b < num; ++b)
            if ((mask (b, 0) & 1) != 0) { parts.add (juce::String (b - last)); last = b; }
        parts.add (juce::String (num - last));
        return parts.joinIntoString ("+");
    }

    std::atomic<int> version { 0 };   // bumps on every edit, so the screen knows to redraw

private:
    std::array<std::atomic<Word>, maxBeats> beats;
    static_assert (std::atomic<Word>::is_always_lock_free, "the audio thread must read beats without locks");
};
