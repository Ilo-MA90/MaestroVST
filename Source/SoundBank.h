#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <cmath>
#include "Parameters.h"

// Every built-in sound is synthesised here, once, at the session's sample rate.
// Recipes are deterministic (fixed noise seeds), so a sound is identical every time.
namespace SoundBank
{
namespace detail
{
    constexpr double twoPi = 6.283185307179586;

    struct Noise
    {
        juce::uint32 s;
        explicit Noise (juce::uint32 seed) : s (seed) {}
        float next() { s = s * 1664525u + 1013904223u; return (float) (s >> 8) / 8388608.0f - 1.0f; }
    };

    // a simple RBJ biquad, used only offline here
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        static Biquad make (int type, double sr, double f, double q)
        {
            Biquad b; const double w = twoPi * juce::jlimit (10.0, sr * 0.45, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
            double B0, B1, B2, A0 = 1 + al, A1 = -2 * c, A2 = 1 - al;
            if (type == 0)      { B0 = (1 - c) / 2; B1 = 1 - c; B2 = (1 - c) / 2; }          // low-pass
            else if (type == 1) { B0 = (1 + c) / 2; B1 = -(1 + c); B2 = (1 + c) / 2; }       // high-pass
            else                { B0 = al; B1 = 0; B2 = -al; }                              // band-pass
            b.b0 = B0 / A0; b.b1 = B1 / A0; b.b2 = B2 / A0; b.a1 = A1 / A0; b.a2 = A2 / A0;
            return b;
        }
        float process (float x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
    };
    enum { LP = 0, HP = 1, BP = 2 };

    inline float env (double t, double attack, double decay)
    {
        if (t < 0) return 0.0f;
        const float a = attack > 0 ? (float) juce::jmin (1.0, t / attack) : 1.0f;
        return a * (float) std::exp (-t / decay);
    }

    // the six detuned square waves behind classic drum-machine hats and cowbells
    inline float metallic (double t, double scale)
    {
        static const double f[] { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
        float s = 0.0f;
        for (double fr : f) s += std::fmod (t * fr * scale, 1.0) < 0.5 ? 1.0f : -1.0f;
        return s / 6.0f;
    }

    inline void finish (std::vector<float>& v, double sr, float peakDb = -6.0f)
    {
        // trim the silent tail, short fade-out, normalise
        int end = (int) v.size();
        while (end > 1 && std::abs (v[(size_t) end - 1]) < 1.0e-4f) --end;
        v.resize ((size_t) juce::jmax (2, end));
        const int fade = juce::jmin ((int) v.size(), (int) (0.004 * sr));
        for (int i = 0; i < fade; ++i) v[v.size() - 1 - (size_t) i] *= (float) i / (float) fade;
        float peak = 0.0f;
        for (float x : v) peak = juce::jmax (peak, std::abs (x));
        if (peak > 0.0f)
        {
            const float g = juce::Decibels::decibelsToGain (peakDb) / peak;
            for (auto& x : v) x *= g;
        }
    }
}

inline std::vector<float> make (int sound, double sr)
{
    using namespace detail;
    auto len = [&] (double seconds) { return std::vector<float> ((size_t) (seconds * sr), 0.0f); };
    std::vector<float> v;
    Noise rnd ((juce::uint32) (sound * 7919 + 17));

    switch (sound)
    {
        case Params::Click:   // a crisp, woody tick: a high ping plus a tiny noise snap
        {
            v = len (0.06);
            auto hp = Biquad::make (HP, sr, 2000, 0.7);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                v[i] = 0.8f * env (t, 0.0002, 0.009) * (float) std::sin (twoPi * 3150 * t)
                     + 0.35f * env (t, 0.0001, 0.004) * (float) std::sin (twoPi * 5400 * t)
                     + 0.5f * env (t, 0.0, 0.0015) * hp.process (rnd.next());
            }
            break;
        }
        case Params::Beep:    // the classic sine bleep
        {
            v = len (0.07);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                const float a = (float) juce::jmin (1.0, t / 0.002) * (float) (t < 0.045 ? 1.0 : std::exp (-(t - 0.045) / 0.006));
                v[i] = a * (float) std::sin (twoPi * 1000 * t);
            }
            break;
        }
        case Params::Clave:
        {
            v = len (0.12);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                v[i] = env (t, 0.0003, 0.028) * (float) (std::sin (twoPi * 2480 * t) + 0.18 * std::sin (twoPi * 4950 * t + 0.3));
            }
            break;
        }
        case Params::Woodblock:
        {
            v = len (0.12);
            auto bp = Biquad::make (BP, sr, 1300, 4);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                v[i] = env (t, 0.0003, 0.03) * (float) (std::sin (twoPi * 920 * t) + 0.55 * std::sin (twoPi * 1720 * t + 1.1))
                     + 0.6f * env (t, 0.0, 0.003) * bp.process (rnd.next());
            }
            break;
        }
        case Params::Cowbell:  // two detuned squares through a band-pass, drum-machine style
        {
            v = len (0.35);
            auto bp = Biquad::make (BP, sr, 2600, 1.2);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                const float sq = (std::fmod (t * 562, 1.0) < 0.5 ? 1.0f : -1.0f) + (std::fmod (t * 845, 1.0) < 0.5 ? 1.0f : -1.0f);
                const float e = 0.65f * env (t, 0.0005, 0.012) + 0.35f * env (t, 0.0005, 0.11);
                v[i] = bp.process (sq * e);
            }
            break;
        }
        case Params::Shaker:
        {
            v = len (0.14);
            auto bp = Biquad::make (BP, sr, 7200, 1.1), hp = Biquad::make (HP, sr, 4500, 0.7);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                const float e = (float) juce::jmin (1.0, t / 0.012) * (float) std::exp (-juce::jmax (0.0, t - 0.012) / 0.03);
                v[i] = e * hp.process (bp.process (rnd.next()));
            }
            break;
        }
        case Params::Tambourine:   // jingles: bright noise plus clusters of inharmonic pings
        {
            v = len (0.35);
            auto hp = Biquad::make (HP, sr, 6500, 0.7);
            static const double jf[] { 5120, 6430, 7310, 8090, 9560, 11020 };
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                float j = 0.0f;
                for (int k = 0; k < 6; ++k) j += (float) std::sin (twoPi * jf[k] * t + k);
                const float wobble = 0.75f + 0.25f * (float) std::sin (twoPi * 33 * t);
                v[i] = (0.7f * hp.process (rnd.next()) + 0.12f * j) * env (t, 0.001, 0.075) * wobble;
            }
            break;
        }
        case Params::Rim:
        {
            v = len (0.1);
            auto bp = Biquad::make (BP, sr, 3500, 2);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                v[i] = env (t, 0.0002, 0.02) * (float) (std::sin (twoPi * 1700 * t) + 0.5 * std::sin (twoPi * 420 * t))
                     + 0.8f * env (t, 0.0, 0.004) * bp.process (rnd.next());
            }
            break;
        }
        case Params::Kick:     // acoustic: pitch-dropping body plus a beater click
        {
            v = len (0.45);
            auto lp = Biquad::make (LP, sr, 3000, 0.7);
            double ph = 0.0;
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                ph += twoPi * (52.0 + 75.0 * std::exp (-t / 0.035)) / sr;
                v[i] = env (t, 0.001, 0.16) * (float) std::sin (ph) + 0.5f * env (t, 0.0, 0.003) * lp.process (rnd.next());
            }
            break;
        }
        case Params::Snare:
        {
            v = len (0.4);
            auto bp = Biquad::make (BP, sr, 4200, 0.6);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                v[i] = 0.7f * env (t, 0.0005, 0.06) * (float) (std::sin (twoPi * 188 * t) + 0.4 * std::sin (twoPi * 330 * t))
                     + 0.9f * env (t, 0.0005, 0.12) * bp.process (rnd.next());
            }
            break;
        }
        case Params::HiHat:    // acoustic closed hat: bright noise, short
        {
            v = len (0.15);
            auto hp = Biquad::make (HP, sr, 7000, 0.7), bp = Biquad::make (BP, sr, 10000, 0.9);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                v[i] = env (t, 0.0003, 0.028) * hp.process (bp.process (rnd.next()) + 0.3f * metallic (t, 1.6));
            }
            break;
        }
        case Params::Kick808:
        {
            v = len (0.9);
            double ph = 0.0;
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                ph += twoPi * (50.0 + 100.0 * std::exp (-t / 0.02)) / sr;
                v[i] = (float) std::tanh (1.6 * env (t, 0.001, 0.32) * std::sin (ph));
            }
            break;
        }
        case Params::Clap:     // three quick bursts, then the room tail
        {
            v = len (0.35);
            auto bp = Biquad::make (BP, sr, 1250, 1.4);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                float e = 0.0f;
                for (int k = 0; k < 3; ++k) e = juce::jmax (e, env (t - k * 0.011, 0.0003, 0.006));
                e = juce::jmax (e, 0.55f * env (t - 0.03, 0.002, 0.075));
                v[i] = e * bp.process (rnd.next());
            }
            break;
        }
        case Params::ESnare:   // drum-machine snare: two tones plus bright noise
        {
            v = len (0.3);
            auto hp = Biquad::make (HP, sr, 1800, 0.7);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                v[i] = 0.6f * env (t, 0.0005, 0.04) * (float) (std::sin (twoPi * 180 * t) + std::sin (twoPi * 330 * t))
                     + 0.8f * env (t, 0.0005, 0.085) * hp.process (rnd.next());
            }
            break;
        }
        case Params::EHat:
        {
            v = len (0.1);
            auto hp = Biquad::make (HP, sr, 8000, 0.7);
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / sr;
                v[i] = env (t, 0.0002, 0.018) * hp.process (metallic (t, 2.0) + 0.3f * rnd.next());
            }
            break;
        }
        default:
            v = { 0.0f, 0.0f };
            return v;
    }

    finish (v, sr);
    return v;
}
}
