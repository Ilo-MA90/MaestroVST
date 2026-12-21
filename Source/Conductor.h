#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <array>
#include <vector>
#include <cmath>
#include "Parameters.h"
#include "Pattern.h"
#include "SoundBank.h"

// A recorded or loaded sound: mono, at its own sample rate.
struct SampleData
{
    std::vector<float> data;
    double sourceRate = 44100.0;
    double beatPointSec = 0.0;   // for spoken words: where the vowel lands (played this early)
};

// Where the host is, at the first sample of the block.
struct Transport
{
    bool playing = false;
    double bpm = 120.0;
    double ppq = 0.0;             // quarter notes since the song start
    double barStartPpq = -1.0;    // start of the current bar (< 0 = host didn't say)
    juce::int64 barIndex = -1;    // 0-based bar number of that bar (< 0 = host didn't say)
    int num = 4, den = 4;
    bool looping = false;         // cycle on, with its start and end (quarter notes)
    double loopStart = 0.0, loopEnd = 0.0;
};

// Every control value, read once per block.
struct ConductorSettings
{
    float masterDb = 0.0f, hiCutHz = 20000.0f;
    int sound[3] { Params::Click, Params::Click, Params::Click };
    float volDb[3] { 0.0f, -4.0f, -12.0f };
    bool mute[3] {};
    float pitch[3] { 5.0f, 0.0f, 0.0f };
    float swing = 0.0f;           // 0..1 (1 = full triplet shuffle)
    float pocketMs = 0.0f;        // + = behind the beat
    bool doubleTime = false;
    int countMode = Params::CountOff, countWait = 0, countEntry = 5, countBars = 1;
    float countVolDb = 0.0f;
    bool countClick = true, silentAfter = false;
    bool countGroups = false;     // count restarts at each group: 1 2, 1 2, 1 2 3
    int humanMode = Params::HumanOff;
    float humanMs = 12.0f, humanLooseMs = 0.0f;
    int lockBars = 4;
    int subdivision = 1;          // hits per beat for beats without their own setting
};

class Conductor
{
public:
    static constexpr int maxPlayers = 64;

    // takes of the spoken count, each one..twelve; each count-in uses one take, turn and turn about by where it starts
    void setVoiceTakes (std::vector<std::vector<SampleData>> takes) { voiceTakes = std::move (takes); }
    void setUserSample (int ch, const SampleData* s)       { userSample[(size_t) ch].store (s); }
    const SampleData* getUserSample (int ch) const         { return userSample[(size_t) ch].load(); }

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        sr = sampleRate;
        for (int s = 0; s < Params::NumSounds; ++s)
            bank[(size_t) s] = SoundBank::make (s, sr);
        for (auto& p : players) p.active = false;
        z1 = z2 = 0.0;
        lastCut = -1.0f;
        wasPlaying = false;
        ringCount = 0;
    }

    // ---------------------------------------------------------------- audio
    void process (float* outL, float* outR, int n, const Transport& tpIn, const ConductorSettings& s, const Pattern& pattern)
    {
        juce::FloatVectorOperations::clear (outL, n);

        Transport tp = tpIn;
        tp.num = juce::jlimit (1, Pattern::maxBeats, tp.num);
        tp.den = juce::jlimit (1, 128, tp.den);
        tp.bpm = juce::jlimit (10.0, 999.0, tp.bpm);

        if (tp.playing)
            schedule (n, tp, s, pattern);
        else
            wasPlaying = false;

        render (outL, n);
        hiCut (outL, n, s.hiCutHz);

        const float g = juce::Decibels::decibelsToGain (s.masterDb, -80.0f);
        for (int i = 0; i < n; ++i)
        {
            // gentle soft clip above -2 dBFS, so stacked hits never crack
            float x = outL[i] * g;
            const float a = std::abs (x);
            if (a > 0.8f) x = std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
            outL[i] = x;
        }
        if (outR != nullptr) juce::FloatVectorOperations::copy (outR, outL, n);

        publish (tp, n);
    }

    // ---------------------------------------------------------------- for the screen
    struct Display
    {
        std::atomic<bool> playing { false };
        std::atomic<double> ppq { 0.0 }, barStart { 0.0 }, bpm { 120.0 }, stampMs { 0.0 };
        std::atomic<int> num { 4 }, den { 4 }, state { 1 }, countWord { 0 }, bar { 0 };
        std::atomic<double> hitMs[4] { 0.0, 0.0, 0.0, 0.0 };   // when each channel (and the voice) last fired
        std::atomic<int> entryBar { -1 };                     // where the count leads to (1-based), -1 = none
    } display;

    enum BarState { Silent = 0, Clicking = 1, Counting = 2 };

    // public so the tests can check the count-in rules directly
    int barState (juce::int64 bar, const ConductorSettings& s, int& countIndex) const
    {
        countIndex = -1;
        if (s.countMode == Params::CountOff) return Clicking;
        const juce::int64 entry = entryBar0 (s);
        if (entry < 0) return Clicking;
        const juce::int64 start = entry - s.countBars;
        if (start < 0 && s.countMode == Params::CountAtBar) return Clicking;   // no room before bar 1
        if (bar < start)  return Silent;
        if (bar < entry)  { countIndex = (int) (bar - start); return Counting; }
        return s.silentAfter ? Silent : Clicking;
    }

    // the timing nudge (ms) for a click at this position: pocket + humanise drift + looseness
    double offsetMs (double barPos, juce::uint64 key, const ConductorSettings& s, bool humanise) const
    {
        double ms = s.pocketMs;
        if (humanise && s.humanMode != Params::HumanOff)
        {
            const double L = (double) juce::jmax (1, s.lockBars);
            const double phrase = std::floor (barPos / L);
            const double t = (barPos - phrase * L) / L;            // 0..1 through the phrase
            const double pi = juce::MathConstants<double>::pi;
            double d = 0.0;
            switch (s.humanMode)
            {
                case Params::Rush:     d = -std::sin (pi * t); break;
                case Params::Drag:     d =  std::sin (pi * t); break;
                case Params::PushPull: d = -std::sin (2.0 * pi * t); break;
                case Params::Breathe:
                {
                    // a smooth wander that is different for each phrase but identical on every playback
                    double w = 0.0;
                    const double amps[] { 1.0, 0.5, 0.3 };
                    for (int k = 1; k <= 3; ++k)
                        w += amps[k - 1] * std::sin (2.0 * pi * k * t + 6.2831853 * hash01 ((juce::uint64) (phrase + 1000) * 31 + (juce::uint64) k));
                    d = std::sin (pi * t) * w / 1.8;   // 1.8 = the most the three waves can add up to
                    break;
                }
                default: break;
            }
            ms += s.humanMs * d;
        }
        if (humanise && s.humanLooseMs > 0.0f)
            ms += s.humanLooseMs * (hash01 (key) * 2.0 - 1.0);
        return ms;
    }

private:
    struct Player
    {
        const float* data = nullptr;
        int len = 0;
        double pos = 0.0, rate = 1.0;
        float gain = 1.0f;
        int wait = 0;          // samples into this block before it starts
        int group = 0;         // 0-2 = channels, 3 = spoken count
        int fade = -1;         // >= 0 while choking: samples of fade left
        bool active = false;
        int fadeIn = 0;        // > 0: started part-way in, so it eases in over this many samples
        int fadeInLeft = 0;
    };

    static double hash01 (juce::uint64 k)
    {
        k ^= k >> 33; k *= 0xff51afd7ed558ccdULL; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ULL; k ^= k >> 33;
        return (double) (k & 0xffffffULL) / 16777215.0;
    }

    juce::int64 entryBar0 (const ConductorSettings& s) const
    {
        if (s.countMode == Params::CountAtBar) return (juce::int64) s.countEntry - 1;
        if (s.countMode == Params::CountFromPlay && playStartBar >= 0) return playStartBar + s.countWait + s.countBars;
        return -1;
    }

    bool alreadyFired (juce::uint64 key) const
    {
        for (int i = 0; i < ringCount; ++i) if (ring[(size_t) i] == key) return true;
        return false;
    }
    void remember (juce::uint64 key)
    {
        if (ringCount < (int) ring.size()) ring[(size_t) ringCount++] = key;
        else { ring[(size_t) ringHead] = key; ringHead = (ringHead + 1) % (int) ring.size(); }
    }

    void schedule (int n, const Transport& tp, const ConductorSettings& s, const Pattern& pattern)
    {
        const double pps = tp.bpm / (60.0 * sr);                  // quarter notes per sample
        const double ppq0 = tp.ppq, ppq1 = ppq0 + n * pps;
        const double barLen = tp.num * 4.0 / tp.den;

        double barOrigin = tp.barStartPpq;
        juce::int64 barIdx = tp.barIndex;
        if (barOrigin < 0.0 || barOrigin > ppq0 + 1.0e-6)
            barOrigin = std::floor (ppq0 / barLen + 1.0e-9) * barLen;
        if (barIdx < 0)
            barIdx = (juce::int64) std::llround (barOrigin / barLen);

        const bool contiguous = wasPlaying && std::abs (ppq0 - expectedPpq) < 4.0 * pps + 1.0e-7;
        // A jump is a cycle going round only if it lands on the cycle start from (near) the cycle end.
        const bool cycleWrap = wasPlaying && ! contiguous && tp.looping && tp.loopEnd > tp.loopStart
                               && std::abs (ppq0 - tp.loopStart) < 0.25 && expectedPpq > tp.loopEnd - 0.5;
        // Anything else that isn't smooth playback is a start: play pressed, the playhead moved while playing,
        // or Logic starting from where it stopped and then jumping to the cycle start a moment later.
        // In the first half second of playing, every jump re-decides where the count starts.
        if (! wasPlaying) samplesPlaying = 0;
        const bool settling = samplesPlaying < (juce::int64) (0.5 * sr);
        const bool freshStart = ! wasPlaying || (! contiguous && ! cycleWrap) || (settling && ! contiguous);
        samplesPlaying += n;
        if (! contiguous)
        {
            ringCount = 0; ringHead = 0;
            if (freshStart)
            {
                // where the count starts from: this bar if we're on (or just past) its downbeat, otherwise the next one.
                // "Just past" is generous: Logic can start a few ms after the line, and that still means "this bar".
                const double into = ppq0 - barOrigin;
                playStartBar = barIdx + (into < startTolerance * (4.0 / tp.den) ? 0 : 1);
            }
        }
        wasPlaying = true;
        expectedPpq = ppq1;

        const double maxOffMs = std::abs (s.pocketMs) + s.humanMs + s.humanLooseMs + 80.0;
        const double Mp = maxOffMs * 0.001 * tp.bpm / 60.0;
        const double lowBound = contiguous ? -64.0 : 0.0;

        const juce::int64 firstBar = (juce::int64) std::floor ((ppq0 - Mp - barOrigin) / barLen);
        const juce::int64 lastBar = (juce::int64) std::floor ((ppq1 + Mp - barOrigin) / barLen);
        const double q = 4.0 / tp.den;

        auto fire = [&] (double e, double offMs, juce::uint64 key, auto&& start)
        {
            const double at = (e - ppq0) / pps + offMs * 0.001 * sr;
            if (at >= (double) n || alreadyFired (key)) return;
            if (at < lowBound)
            {
                // Just started (or the cycle jumped back) and this was due a moment ago, but only because it
                // leads in early (the count's words start before their beat; a click pushed ahead of it).
                // The beat itself is now or still to come, so play it now; a word skips the bit of its
                // lead-in that has already gone, so its vowel still lands on the beat.
                const double beatAt = (e - ppq0) / pps;
                // on a fresh start, a beat we're only just past (inside the start tolerance) still plays, straight away
                const double lateOk = freshStart ? startTolerance * (4.0 / tp.den) / pps : 2.0;
                if (contiguous || beatAt < -lateOk) return;
                remember (key);
                leadInSkip = juce::jmax (0, (int) (-at - 0.012 * sr));
                start (0);
                leadInSkip = 0;
                return;
            }
            remember (key);
            start (juce::jmax (0, (int) std::floor (at + 1.0e-6)));
        };

        for (juce::int64 b = firstBar; b <= lastBar; ++b)
        {
            const double barStart = barOrigin + (double) b * barLen;
            const juce::int64 barNo = barIdx + b;
            if (barNo < 0) continue;
            int countIndex = -1;
            const int state = barState (barNo, s, countIndex);
            if (state == Silent) continue;

            if (state == Counting)
            {
                const bool firstOfTwo = (s.countBars == 2 && countIndex == 0);
                const int mid = (tp.num + 1) / 2;
                // counting in groups: where each group starts, and which group each beat is in
                int groupSizes[32] {}, groupOf[Pattern::maxBeats] {}, groupStart[Pattern::maxBeats] {};
                int G = 1;
                if (s.countGroups)
                {
                    G = pattern.groupsOf (tp.num, tp.den, false, groupSizes, 32);
                    for (int gi = 0, at = 0; gi < G; at += groupSizes[gi++])
                        for (int j = at; j < juce::jmin (tp.num, at + groupSizes[gi]); ++j) { groupOf[j] = gi; groupStart[j] = at; }
                }
                for (int k = 0; k < tp.num; ++k)
                {
                    int word = k + 1;
                    if (s.countGroups && G >= 2)
                        word = firstOfTwo ? (k == groupStart[k] ? groupOf[k] + 1 : 0)   // first of two bars: the big beats, 1 . 2 . 3 . .
                                          : k - groupStart[k] + 1;                       // 1 2, 1 2, 1 2 3
                    else if (firstOfTwo) word = (k == 0 ? 1 : (k == mid && tp.num > 1 ? 2 : 0));
                    const double e = barStart + k * q;
                    const juce::uint64 kbase = ((juce::uint64) std::llround (e * 7680.0) << 4);

                    if (word > 0)
                    {
                        // one take for the whole count-in, chosen by the bar it starts on (same every playback)
                        const SampleData* w = nullptr;
                        if (! voiceTakes.empty())
                        {
                            const auto& take = voiceTakes[(size_t) ((barNo - countIndex) % (juce::int64) voiceTakes.size())];
                            if (word <= (int) take.size()) w = &take[(size_t) word - 1];
                        }
                        if (w != nullptr && ! w->data.empty())
                            fire (e, s.pocketMs - w->beatPointSec * 1000.0, kbase | 3u, [&] (int at)
                            {
                                choke (3);
                                startPlayer (w->data.data(), (int) w->data.size(), w->sourceRate / sr,
                                             juce::Decibels::decibelsToGain (s.countVolDb), at, 3);
                                display.countWord.store (word);
                            });
                        else    // no recording for this number yet: a bright accented click instead
                            fire (e, s.pocketMs, kbase | 3u, [&] (int at)
                            {
                                const auto& snd = bank[(size_t) Params::Clave];
                                startPlayer (snd.data(), (int) snd.size(), std::pow (2.0, (word == 1 ? 7.0 : 0.0) / 12.0),
                                             juce::Decibels::decibelsToGain (s.countVolDb - 3.0f), at, 3);
                                display.countWord.store (word);
                            });
                    }
                    if (s.countClick)
                    {
                        const int ch = k == 0 ? 0 : 1;
                        if (! s.mute[ch])
                            fire (e, s.pocketMs, kbase | (juce::uint64) (4 + ch), [&] (int at) { trigger (ch, s, at, 1.0f); });
                    }
                }
                continue;
            }

            // Clicking: walk the pattern
            const int reps = s.doubleTime ? 2 : 1;
            const double qe = q / reps;
            for (int k = 0; k < tp.num * reps; ++k)
            {
                const auto w = Pattern::resolve (pattern.beat (k % tp.num), s.subdivision);
                const int hits = Pattern::hitsOf (w);
                const double hitLen = qe / hits;
                for (int h = 0; h < hits; ++h)
                {
                    const int mask = Pattern::maskOf (w, h);
                    if (mask == 0) continue;
                    double frac = (double) h;
                    if (hits % 2 == 0 && (h % 2) == 1) frac += s.swing / 3.0;     // swing the off-hits
                    const double e = barStart + k * qe + frac * hitLen;
                    const double barPos = (double) barNo + (e - barStart) / barLen;
                    const juce::uint64 key = (juce::uint64) std::llround (e * 7680.0) << 4;
                    // never let the nudges reorder hits
                    const double hitMs = hitLen * 60000.0 / tp.bpm;
                    const double off = juce::jlimit (-0.45 * hitMs, 0.45 * hitMs, offsetMs (barPos, key, s, true));
                    for (int ch = 0; ch < 3; ++ch)
                        if ((mask & (1 << ch)) != 0 && ! s.mute[ch])
                            fire (e, off, key | (juce::uint64) ch, [&] (int at) { trigger (ch, s, at, 1.0f); });
                }
            }
        }
    }

    void trigger (int ch, const ConductorSettings& s, int at, float gainScale)
    {
        const double pitchRatio = std::pow (2.0, s.pitch[ch] / 12.0);
        const float gain = gainScale * juce::Decibels::decibelsToGain (s.volDb[ch], -80.0f);
        if (s.sound[ch] == Params::YourSample)
        {
            if (auto* u = userSample[(size_t) ch].load(); u != nullptr && ! u->data.empty())
                startPlayer (u->data.data(), (int) u->data.size(), u->sourceRate / sr * pitchRatio, gain, at, ch);
            return;
        }
        const auto& snd = bank[(size_t) juce::jlimit (0, Params::NumSounds - 1, s.sound[ch])];
        startPlayer (snd.data(), (int) snd.size(), pitchRatio, gain, at, ch);
    }

    void startPlayer (const float* data, int len, double rate, float gain, int at, int group)
    {
        Player* slot = nullptr;
        for (auto& p : players) if (! p.active) { slot = &p; break; }
        if (slot == nullptr)   // steal the one furthest through its sound
        {
            slot = &players[0];
            for (auto& p : players) if (p.pos / juce::jmax (1, p.len) > slot->pos / juce::jmax (1, slot->len)) slot = &p;
        }
        *slot = Player { data, len, 0.0, rate, gain, at, group, -1, true };
        if (group == 3 && leadInSkip > 0)   // a word started late: skip what's gone and ease in
        {
            slot->pos = leadInSkip * rate;
            slot->fadeIn = slot->fadeInLeft = juce::jmax (1, (int) (0.004 * sr));
        }
        pendingHit[(size_t) group] = juce::jmin (pendingHit[(size_t) group] < 0 ? at : pendingHit[(size_t) group], at);
    }

    void choke (int group)
    {
        const int fadeLen = juce::jmax (1, (int) (0.006 * sr));
        for (auto& p : players)
            if (p.active && p.group == group && p.fade < 0) p.fade = fadeLen;
    }

    void render (float* out, int n)
    {
        const int fadeLen = juce::jmax (1, (int) (0.006 * sr));
        for (auto& p : players)
        {
            if (! p.active) continue;
            int i = juce::jmin (p.wait, n);
            p.wait -= i;
            for (; i < n; ++i)
            {
                const int i0 = (int) p.pos;
                if (i0 + 1 >= p.len) { p.active = false; break; }
                const float fr = (float) (p.pos - i0);
                float x = p.data[i0] + fr * (p.data[i0 + 1] - p.data[i0]);
                if (p.fadeInLeft > 0) { x *= 1.0f - (float) p.fadeInLeft / (float) p.fadeIn; --p.fadeInLeft; }
                if (p.fade >= 0)
                {
                    x *= (float) p.fade / (float) fadeLen;
                    if (--p.fade <= 0) { p.active = false; break; }
                }
                out[i] += x * p.gain;
                p.pos += p.rate;
            }
        }
    }

    void hiCut (float* x, int n, float hz)
    {
        if (hz >= 19500.0f) { z1 = z2 = 0.0; return; }
        if (std::abs (hz - lastCut) > 0.5f)
        {
            lastCut = hz;
            const double w = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (200.0, sr * 0.45, (double) hz) / sr;
            const double c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071), a0 = 1.0 + al;
            b0 = (1.0 - c) / 2.0 / a0; b1 = (1.0 - c) / a0; b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
        }
        for (int i = 0; i < n; ++i)
        {
            const double y = b0 * x[i] + z1;
            z1 = b1 * x[i] - a1 * y + z2;
            z2 = b2 * x[i] - a2 * y;
            x[i] = (float) y;
        }
    }

    void publish (const Transport& tp, int n)
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        for (int g = 0; g < 4; ++g)
            if (pendingHit[(size_t) g] >= 0)
            {
                display.hitMs[g].store (now + pendingHit[(size_t) g] * 1000.0 / sr);
                pendingHit[(size_t) g] = -1;
            }
        display.playing.store (tp.playing);
        display.ppq.store (tp.ppq);
        display.bpm.store (tp.bpm);
        display.num.store (tp.num);
        display.den.store (tp.den);
        display.stampMs.store (now);
        const double barLen = tp.num * 4.0 / tp.den;
        const double origin = tp.barStartPpq >= 0.0 && tp.barStartPpq <= tp.ppq + 1.0e-6 ? tp.barStartPpq : std::floor (tp.ppq / barLen + 1.0e-9) * barLen;
        display.barStart.store (origin);
        juce::ignoreUnused (n);
    }

public:
    // called once per block before process(), so the screen can show the count state
    void updateDisplayState (const Transport& tp, const ConductorSettings& s)
    {
        const double barLen = juce::jlimit (1, Pattern::maxBeats, tp.num) * 4.0 / juce::jlimit (1, 128, tp.den);
        juce::int64 bar = tp.barIndex >= 0 ? tp.barIndex : (juce::int64) std::floor (tp.ppq / barLen + 1.0e-9);
        int ci = -1;
        display.state.store (tp.playing ? barState (bar, s, ci) : Clicking);
        display.bar.store ((int) bar + 1);
        const auto e = entryBar0 (s);
        display.entryBar.store (s.countMode == Params::CountOff || e < 0 ? -1 : (int) e + 1);
    }

private:
    double sr = 44100.0;
    std::array<std::vector<float>, Params::NumSounds> bank;
    std::vector<std::vector<SampleData>> voiceTakes;
    int leadInSkip = 0;   // set while firing a word that started late: samples of it already gone
    std::array<std::atomic<const SampleData*>, 3> userSample { nullptr, nullptr, nullptr };
    std::array<Player, maxPlayers> players {};
    std::array<int, 4> pendingHit { -1, -1, -1, -1 };

    bool wasPlaying = false;
    juce::int64 samplesPlaying = 0;
public:
    static constexpr double startTolerance = 0.12;   // of a beat (~85 ms at 85 bpm)
private:
    double expectedPpq = 0.0;
    juce::int64 playStartBar = -1;
    std::array<juce::uint64, 256> ring {};
    int ringCount = 0, ringHead = 0;

    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float lastCut = -1.0f;
};
