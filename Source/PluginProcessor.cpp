#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Params;

MaestroProcessor::MaestroProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MAESTRO", createLayout())
{
    for (int i = 0; i < count; ++i)
        raw[(size_t) i] = apvts.getRawParameterValue (id ((Index) i));
    formats.registerBasicFormats();
    loadVoice();
    Presets::apply (0, apvts, pattern);
}

juce::AudioProcessorValueTreeState::ParameterLayout MaestroProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto pid = [] (Index i) { return juce::ParameterID { id (i), 1 }; };
    auto dB = [&] (Index i, const juce::String& name, float lo, float hi, float def)
    {
        p.push_back (std::make_unique<juce::AudioParameterFloat> (pid (i), name, juce::NormalisableRange<float> (lo, hi, 0.1f), def,
            juce::AudioParameterFloatAttributes().withLabel ("dB")
                .withStringFromValueFunction ([lo] (float v, int) { return v <= lo + 0.05f ? juce::String ("OFF") : juce::String (v, 1) + " dB"; })));
    };
    auto choice = [&] (Index i, const juce::String& name, const juce::StringArray& names, int def)
    { p.push_back (std::make_unique<juce::AudioParameterChoice> (pid (i), name, names, def)); };
    auto toggle = [&] (Index i, const juce::String& name, bool def)
    { p.push_back (std::make_unique<juce::AudioParameterBool> (pid (i), name, def)); };
    auto num = [&] (Index i, const juce::String& name, int lo, int hi, int def)
    { p.push_back (std::make_unique<juce::AudioParameterInt> (pid (i), name, lo, hi, def)); };

    dB (master, "Master", -36.0f, 6.0f, 0.0f);
    juce::NormalisableRange<float> cut (1000.0f, 20000.0f, 1.0f);
    cut.setSkewForCentre (5000.0f);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (pid (hiCut), "Hi-Cut", cut, 20000.0f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return v >= 19500.0f ? juce::String ("OFF") : juce::String (v / 1000.0f, 1) + " kHz"; })));

    const int defSound[3] { Click, Click, Click };
    const float defVol[3] { 0.0f, -3.0f, -12.0f }, defPitch[3] { 7.0f, 0.0f, 0.0f };
    for (int ch = 0; ch < 3; ++ch)
    {
        const auto title = channelNames[ch].substring (0, 1) + channelNames[ch].substring (1).toLowerCase();
        const auto base = channelBase (ch);
        choice ((Index) base, title + " Sound", soundNames, defSound[ch]);
        dB ((Index) (base + 1), title + " Volume", -36.0f, 6.0f, defVol[ch]);
        toggle ((Index) (base + 2), title + " Mute", false);
        p.push_back (std::make_unique<juce::AudioParameterFloat> (pid ((Index) (base + 3)), title + " Pitch",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 1.0f), defPitch[ch],
            juce::AudioParameterFloatAttributes().withLabel ("st")
                .withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String ((int) v) + " st"; })));
    }

    p.push_back (std::make_unique<juce::AudioParameterFloat> (pid (swing), "Swing", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<juce::AudioParameterFloat> (pid (pocket), "Pocket", juce::NormalisableRange<float> (-50.0f, 50.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) { return std::abs (v) < 0.25f ? juce::String ("ON THE BEAT") : (v < 0 ? juce::String (-v, 1) + " ms AHEAD" : juce::String (v, 1) + " ms BEHIND"); })));
    toggle (doubleTime, "2X Time", false);

    choice (countMode, "Count-In", countModeNames, CountOff);
    num (countWait, "Count-In Wait (bars)", 0, 32, 0);
    num (countEntry, "Count-In Entry Bar", 2, 999, 5);
    choice (countBars, "Count-In Length", countBarsNames, 0);
    dB (countVol, "Count Voice Volume", -36.0f, 6.0f, 0.0f);
    toggle (countClick, "Click Under Count", true);
    choice (afterCount, "After Count", afterNames, 0);
    choice (countStyle, "Count Style", countStyleNames, 0);
    choice (conductMode, "Conducting", conductNames, ConductAuto);

    choice (humanMode, "Humanise", humanNames, HumanOff);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (pid (humanAmount), "Humanise Amount", juce::NormalisableRange<float> (0.0f, 40.0f, 0.5f), 12.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));
    choice (humanLock, "Humanise Re-lock (bars)", lockNames, 2);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (pid (humanLoose), "Humanise Looseness", juce::NormalisableRange<float> (0.0f, 15.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    choice (subdivision, "Subdivision", subdivisionNames, 0);

    return { p.begin(), p.end() };
}

void MaestroProcessor::loadVoice()
{
    // the spoken count: takes a, b, c ... each count_<take>_1.wav up to count_<take>_12.wav, whichever exist
    std::vector<std::vector<SampleData>> takes;
    for (char take = 'a'; take <= 'z'; ++take)
    {
        std::vector<SampleData> words;
        for (int i = 1; i <= 12; ++i)
        {
            int size = 0;
            const auto* data = BinaryData::getNamedResource (("count_" + juce::String::charToString (take) + "_" + juce::String (i) + "_wav").toRawUTF8(), size);
            if (data == nullptr) break;
            std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (data, (size_t) size, false)));
            if (r == nullptr) break;
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            SampleData w;
            w.sourceRate = r->sampleRate;
            w.data.assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
            // where the vowel starts: the first 5 ms window above -15 dB of the word's peak
            float peak = 0.0f;
            for (float x : w.data) peak = juce::jmax (peak, std::abs (x));
            const int hop = juce::jmax (1, (int) (0.005 * w.sourceRate));
            for (int s = 0; s < (int) w.data.size(); s += hop)
            {
                float m = 0.0f;
                for (int k = s; k < juce::jmin ((int) w.data.size(), s + hop); ++k) m = juce::jmax (m, std::abs (w.data[(size_t) k]));
                if (m > 0.18f * peak) { w.beatPointSec = s / w.sourceRate; break; }
            }
            words.push_back (std::move (w));
        }
        if (words.empty()) break;
        takes.push_back (std::move (words));
    }
    conductor.setVoiceTakes (std::move (takes));
}

bool MaestroProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void MaestroProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    conductor.prepare (sampleRate, samplesPerBlock);
}

ConductorSettings MaestroProcessor::readSettings() const
{
    auto v = [this] (Index i) { return raw[(size_t) i]->load(); };
    ConductorSettings s;
    s.masterDb = v (master) <= -35.95f ? -120.0f : v (master);
    s.hiCutHz = v (hiCut);
    for (int ch = 0; ch < 3; ++ch)
    {
        const auto base = channelBase (ch);
        s.sound[ch] = juce::roundToInt (v ((Index) base));
        s.volDb[ch] = v ((Index) (base + 1)) <= -35.95f ? -120.0f : v ((Index) (base + 1));
        s.mute[ch] = v ((Index) (base + 2)) > 0.5f;
        s.pitch[ch] = v ((Index) (base + 3));
    }
    s.swing = v (swing) / 100.0f;
    s.pocketMs = v (pocket);
    s.doubleTime = v (doubleTime) > 0.5f;
    s.countMode = juce::roundToInt (v (countMode));
    s.countWait = juce::roundToInt (v (countWait));
    s.countEntry = juce::roundToInt (v (countEntry));
    s.countBars = juce::roundToInt (v (countBars)) + 1;
    s.countVolDb = v (countVol) <= -35.95f ? -120.0f : v (countVol);
    s.countClick = v (countClick) > 0.5f;
    s.silentAfter = juce::roundToInt (v (afterCount)) == 1;
    s.countGroups = juce::roundToInt (v (countStyle)) == 1;
    s.humanMode = juce::roundToInt (v (humanMode));
    s.humanMs = v (humanAmount);
    s.lockBars = lockBars[juce::jlimit (0, 3, juce::roundToInt (v (humanLock)))];
    s.humanLooseMs = v (humanLoose);
    s.subdivision = subdivisionHits[juce::jlimit (0, 9, juce::roundToInt (v (subdivision)))];
    return s;
}

void MaestroProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();

    // blocks coming back after a long silence from Logic: it had stopped running us, so this is a fresh start
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const double blockMs = 1000.0 * buffer.getNumSamples() / juce::jmax (8000.0, getSampleRate());
        if (lastBlockMs > 0.0 && now - lastBlockMs > juce::jmax (350.0, blockMs * 6.0)) conductor.hostWasAway();
        lastBlockMs = now;
    }

    Transport tp;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            tp.playing = pos->getIsPlaying();
            if (auto b = pos->getBpm())                  tp.bpm = *b;
            if (auto q = pos->getPpqPosition())          tp.ppq = *q;
            else                                         tp.playing = false;   // no musical position: nothing to follow
            if (auto bs = pos->getPpqPositionOfLastBarStart()) tp.barStartPpq = *bs;
            if (auto bc = pos->getBarCount())            tp.barIndex = *bc;
            if (auto ts = pos->getTimeSignature())       { tp.num = ts->numerator; tp.den = ts->denominator; }
        }

    const auto s = readSettings();
    conductor.updateDisplayState (tp, s);

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    conductor.process (L, R, buffer.getNumSamples(), tp, s, pattern);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
}

bool MaestroProcessor::loadUserSample (int channel, const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file));
    if (r == nullptr || r->lengthInSamples <= 0) return false;
    const int len = (int) juce::jmin<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 10.0));   // up to 10 s
    juce::AudioBuffer<float> b ((int) r->numChannels, len);
    r->read (&b, 0, len, 0, true, true);
    auto s = std::make_unique<SampleData>();
    s->sourceRate = r->sampleRate;
    s->data.assign ((size_t) len, 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c)
        juce::FloatVectorOperations::addWithMultiply (s->data.data(), b.getReadPointer (c), 1.0f / (float) b.getNumChannels(), len);
    s->data.push_back (0.0f);
    conductor.setUserSample (channel, s.get());
    keepAlive.push_back (std::move (s));
    userFiles[(size_t) channel] = file;
    return true;
}

void MaestroProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("pattern", pattern.toString(), nullptr);
    for (int ch = 0; ch < 3; ++ch)
        state.setProperty ("sample" + juce::String (ch), userFiles[(size_t) ch].getFullPathName(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void MaestroProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.isValid()) return;
        pattern.fromString (state.getProperty ("pattern").toString());
        for (int ch = 0; ch < 3; ++ch)
        {
            const juce::File f (state.getProperty ("sample" + juce::String (ch)).toString());
            if (f.existsAsFile()) loadUserSample (ch, f);
        }
        apvts.replaceState (state);
        ++presetVersion;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MaestroProcessor(); }
