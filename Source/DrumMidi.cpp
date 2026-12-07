#include "DrumMidi.h"

namespace dl
{
bool writeDrumMidi (const juce::File& target, const Pattern& groove, const Pattern* fill, double bpm, int loops)
{
    static const int gm[kParts] { 36, 38, 39, 42, 46, 45, 49, 37 };
    constexpr int ppq = 960;
    const double stepTicks = ppq * 0.25;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / juce::jlimit (30.0, 300.0, bpm))), 0.0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);
    loops = juce::jlimit (1, 32, loops);
    for (int L = 0; L < loops; ++L)
    {
        const Pattern& pat = (fill != nullptr && L == loops - 1) ? *fill : groove;
        for (int p = 0; p < kParts; ++p)
            for (int s = 0; s < kSteps; ++s)
            {
                const int v = pat.vel[p][s];
                if (v == 0) continue;
                double t = ((double) L * kSteps + s) * stepTicks + (double) pat.micro[p][s] * stepTicks / 24.0;
                if (s & 1) t += (double) pat.swing * stepTicks * 0.33;     // igual que el secuenciador: swing * 0.0825 pulsos
                t = juce::jmax (0.0, t);
                seq.addEvent (juce::MidiMessage::noteOn (10, gm[p], (juce::uint8) juce::jlimit (1, 127, v)), t);
                seq.addEvent (juce::MidiMessage::noteOff (10, gm[p]), t + stepTicks * 0.9);
            }
    }
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (seq);
    target.deleteFile();
    juce::FileOutputStream out (target);
    return out.openedOk() && mf.writeTo (out);
}
}
