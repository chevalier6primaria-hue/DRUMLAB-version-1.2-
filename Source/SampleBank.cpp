#include "SampleBank.h"

namespace dl
{
void SampleBank::set (int part, std::shared_ptr<Sample> s)
{
    if (part < 0 || part >= kParts) return;
    const juce::ScopedLock sl (lock);
    if (owned[(size_t) part] != nullptr)
        retired.push_back ({ owned[(size_t) part], juce::Time::getMillisecondCounter() });
    owned[(size_t) part] = s;
    raw[(size_t) part].store (s.get(), std::memory_order_release);
    ++ver;
}

std::shared_ptr<Sample> SampleBank::getOwned (int part) const
{
    const juce::ScopedLock sl (lock);
    return owned[(size_t) juce::jlimit (0, kParts - 1, part)];
}

juce::String SampleBank::getName (int part) const
{
    const juce::ScopedLock sl (lock);
    auto s = owned[(size_t) juce::jlimit (0, kParts - 1, part)];
    return s != nullptr ? s->name : juce::String();
}

void SampleBank::collectGarbage()
{
    const juce::ScopedLock sl (lock);
    const auto now = juce::Time::getMillisecondCounter();
    for (size_t i = retired.size(); i-- > 0;)
        if (now - retired[i].t > 10000u) retired.erase (retired.begin() + (long) i);
}

//==============================================================================
int detectPart (const juce::File& f)
{
    juce::String s = f.getFileNameWithoutExtension();
    auto p1 = f.getParentDirectory();
    s << " " << p1.getFileName() << " " << p1.getParentDirectory().getFileName();
    s = s.toLowerCase();

    auto has = [&] (std::initializer_list<const char*> ks)
    {
        for (auto k : ks) if (s.contains (k)) return true;
        return false;
    };

    if (has ({ "open hi", "open hat", "openhat", "open-hat", "open_hat", "ohat", "open hh", "openhh", "open-hi" })) return OpenHat;
    if (has ({ "hi-hat", "hihat", "hi hat", "hi_hat", "hat", "hh" }))                                         return HiHat;
    if (has ({ "kick", "bassdrum", "bass drum", "bd " }))                                                    return Kick;
    if (has ({ "snare", "snr" }))                                                                            return Snare;
    if (has ({ "clap" }))                                                                                    return Clap;
    if (has ({ "rim", "stick" }))                                                                            return Perc;
    if (has ({ "tom" }))                                                                                     return Tom;
    if (has ({ "cymbal", "crash", "ride", "splash", "china" }))                                              return Cymbal;
    if (has ({ "perc", "tamb", "shaker", "cowbell", "bell", "conga", "bongo", "block", "egg" }))             return Perc;
    return -1;
}

std::shared_ptr<Sample> loadSampleFile (const juce::File& f, double maxSeconds)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 16) return nullptr;

    const int n = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * maxSeconds));
    auto s = std::make_shared<Sample>();
    s->buf.setSize (2, n);
    reader->read (&s->buf, 0, n, 0, true, true);
    if (reader->numChannels == 1) s->buf.copyFrom (1, 0, s->buf, 0, 0, n);
    s->rate = reader->sampleRate;
    s->name = f.getFileName();

    // recortar el silencio inicial (deja 2 ms) para que el golpe suene justo en el tiempo
    const float* a = s->buf.getReadPointer (0);
    const float* b = s->buf.getReadPointer (1);
    int start = 0;
    while (start < n - 1 && std::abs (a[start]) < 0.002f && std::abs (b[start]) < 0.002f) ++start;
    start = juce::jmax (0, start - (int) (0.002 * s->rate));
    if (start > 0)
    {
        const int m = n - start;
        juce::AudioBuffer<float> t (2, m);
        for (int ch = 0; ch < 2; ++ch) t.copyFrom (ch, 0, s->buf, ch, start, m);
        s->buf = std::move (t);
    }
    s->frames = s->buf.getNumSamples();

    // fundido final de 5 ms contra clics
    const int fade = juce::jmin (s->frames, (int) (0.005 * s->rate));
    for (int ch = 0; ch < 2; ++ch)
    {
        float* d = s->buf.getWritePointer (ch);
        for (int i = 0; i < fade; ++i) d[s->frames - 1 - i] *= (float) i / (float) fade;
    }
    return s;
}
} // namespace dl
