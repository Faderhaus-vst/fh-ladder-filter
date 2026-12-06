// Messprogramm für FH Ladder Filter - läuft im Release-CI, Release nur wenn alles grün ist.
#include "LadderFilterDsp.h"
#include "PbTest.h"

using namespace pbtest;

namespace
{
    constexpr double sr = 48000.0;
    const char* names[] = { "Transistor", "Diode" };

    LadderFilterDsp::Settings make (int type, float hz, float res, float driveDb = 0.0f)
    {
        LadderFilterDsp::Settings s;
        s.type = type;
        s.cutoffHz = hz;
        s.resonance = res;
        s.driveDb = driveDb;
        return s;
    }

    LadderFilterDsp preparedWith (const LadderFilterDsp::Settings& s)
    {
        LadderFilterDsp dsp;
        dsp.prepare (sr, 512, 2);
        auto prime = silence (0.1, sr);
        dsp.process (prime, s);
        dsp.reset();
        return dsp;
    }

    /** Pegel (dB) eines eingeschwungenen Sinus (gemessen in der zweiten Sekunde). hz ganzzahlig. */
    float measureDb (const LadderFilterDsp::Settings& s, double hz, float amplitude = 0.001f)
    {
        auto dsp = preparedWith (s);
        auto x = sine (hz, 2.0, sr, amplitude);
        dsp.process (x, s);
        return toDb (magnitudeAt (x, hz, sr, 0, 48000, 48000) / amplitude);
    }

    /** Frequenz der größten Überhöhung laut berechnetem Frequenzgang. */
    float peakHz (const LadderFilterDsp::Settings& s)
    {
        double best = -1.0e9, bestHz = 0.0;
        for (double hz = 20.0; hz < 20000.0; hz *= 1.001)
        {
            const double db = LadderFilterDsp::responseDb (s, hz, sr);
            if (db > best) { best = db; bestHz = hz; }
        }
        return (float) bestHz;
    }
}

int main()
{
    Report r ("FH Ladder Filter");

    for (int type = 0; type < LadderFilterDsp::numTypes; ++type)
    {
        const juce::String name = juce::String (names[type]) + ": ";

        // Durchlass bleibt bei 0 dB, auch mit viel Resonanz (Bassverlust ausgeglichen)
        const auto pass0 = measureDb (make (type, 5000.0f, 0.0f), 50.0);
        const auto pass9 = measureDb (make (type, 5000.0f, 0.9f), 50.0);
        r.check (near (pass0, 0.0f, 0.1f) && near (pass9, 0.0f, 0.1f), name + "Cutoff 5 kHz, Durchlass 50 Hz bei Resonanz 0 / 90 %: " + fmt (pass0) + " / " + fmt (pass9) + " dB (soll 0)");

        // 24 dB/Okt (4 Pole): zwei Oktaven weit oberhalb rund 48 dB weniger
        const auto a = measureDb (make (type, 150.0f, 0.0f), 1600.0), b = measureDb (make (type, 150.0f, 0.0f), 6400.0);
        r.check (near (a - b, 48.0f, 3.0f) && a < -30.0f, name + "Steilheit 1,6 -> 6,4 kHz: " + fmt (a - b, 1) + " dB pro 2 Okt (soll ~48), 1,6 kHz " + fmt (a, 1) + " dB");

        // Resonanzspitze sitzt auf der Cutoff-Frequenz (bei voller Resonanz genau, bei 90 % etwas darunter)
        for (float fc : { 200.0f, 1000.0f, 5000.0f })
        {
            const auto ph = peakHz (make (type, fc, 1.0f)), ph9 = peakHz (make (type, fc, 0.9f));
            r.check (std::abs (ph / fc - 1.0f) < 0.01f && std::abs (ph9 / fc - 1.0f) < 0.06f,
                     name + "Cutoff " + fmt (fc, 0) + " Hz: Spitze bei " + fmt (ph, 0) + " Hz (Resonanz 100 %), " + fmt (ph9, 0) + " Hz (90 %)");
        }
        const auto atFc = measureDb (make (type, 1000.0f, 0.9f), 1000.0);
        r.check (atFc > 10.0f, name + "Resonanz 90 %: Überhöhung bei 1 kHz " + fmt (atFc, 1) + " dB");

        // Anzeige = Messung (Kleinsignal)
        float worst = 0.0f;
        for (auto s : { make (type, 300.0f, 0.2f), make (type, 1500.0f, 0.7f, 12.0f), make (type, 8000.0f, 0.5f) })
            for (double hz : { 60.0, 300.0, 1000.0, 1500.0, 4000.0, 9000.0 })
            {
                const auto m = measureDb (s, hz);
                if (m > -60.0f)
                    worst = juce::jmax (worst, std::abs (m - (float) LadderFilterDsp::responseDb (s, hz, sr)));
            }
        r.check (worst < 0.1f, name + "Anzeige zeigt den echten Frequenzgang (größte Abweichung " + fmt (worst, 3) + " dB)");

        // Stabil: Resonanz 100 %, Drive 24 dB, lautes Rauschen und +20 dB-Sinus - begrenzt, keine ungültigen Werte
        {
            auto s = make (type, 800.0f, 1.0f, 24.0f);
            auto dsp = preparedWith (s);
            auto x = noise (2.0, sr, 1.0f);
            dsp.process (x, s);
            auto y = sine (800.0, 1.0, sr, 10.0f);
            dsp.process (y, s);
            r.check (allFinite (x) && allFinite (y) && peak (x) < 2.0f && peak (y) < 2.0f,
                     name + "Resonanz 100 %, Drive 24 dB, Rauschen / +20-dB-Sinus: Spitze " + fmt (peak (x), 2) + " / " + fmt (peak (y), 2) + " (begrenzt)");
        }

        // Resonanz 100 % schwingt nicht selbst: Impuls klingt aus
        {
            auto s = make (type, 1000.0f, 1.0f);
            auto dsp = preparedWith (s);
            auto x = impulse ((int) (4.0 * sr), 0);
            dsp.process (x, s);
            const auto tail = peakDb (x, (int) (3.5 * sr));
            r.check (tail < -90.0f && allFinite (x), name + "Resonanz 100 %: Impuls nach 3,5 s bei " + fmt (tail, 1) + " dB (klingt aus)");
        }

        // Drive sättigt: Obertöne bei 24 dB Drive, sauber bei kleinem Pegel ohne Drive
        {
            const auto sClean = make (type, 18000.0f, 0.0f, 0.0f), sDrive = make (type, 18000.0f, 0.0f, 24.0f);
            auto clean = sine (200.0, 1.0, sr, 0.05f);
            auto dsp = preparedWith (sClean);
            dsp.process (clean, sClean);
            auto driven = sine (200.0, 1.0, sr, 0.5f);
            auto dsp2 = preparedWith (sDrive);
            dsp2.process (driven, sDrive);
            const auto h3Clean = toDb (magnitudeAt (clean, 600.0, sr, 0, 24000, 24000) / magnitudeAt (clean, 200.0, sr, 0, 24000, 24000));
            const auto h3Drive = toDb (magnitudeAt (driven, 600.0, sr, 0, 24000, 24000) / magnitudeAt (driven, 200.0, sr, 0, 24000, 24000));
            r.check (h3Clean < -60.0f && h3Drive > -30.0f, name + "3. Oberton: ohne Drive " + fmt (h3Clean, 1) + " dB, mit 24 dB Drive " + fmt (h3Drive, 1) + " dB");
        }
    }

    // Pegel mit Standardwerten: 1 kHz bei -18 dBFS nicht deutlich lauter oder leiser
    {
        const LadderFilterDsp::Settings s;
        const auto tone = measureDb (s, 1000.0, juce::Decibels::decibelsToGain (-18.0f));
        r.check (std::abs (tone) < 3.0f, "Standardwerte, -18 dBFS: 1 kHz " + fmt (tone, 1) + " dB (Cutoff 1 kHz, Resonanz 40 %)");
    }

    // Bias: kleine Signale unverändert, laut gerade Obertöne, kein Gleichanteil
    {
        auto s = make (0, 3000.0f, 0.3f);
        s.bias = 0.8f;
        float worst = 0.0f;
        for (double hz : { 100.0, 1000.0, 3000.0, 6000.0 })
            worst = juce::jmax (worst, std::abs (measureDb (s, hz) - (float) LadderFilterDsp::responseDb (s, hz, sr)));
        r.check (worst < 0.1f, "Bias 80 %: kleiner Pegel = Anzeige (größte Abweichung " + fmt (worst, 3) + " dB)");

        float h2[2];
        double dc = 0.0;
        for (int i = 0; i < 2; ++i)
        {
            auto t = make (0, 18000.0f, 0.0f, 12.0f);
            t.bias = i == 0 ? 0.0f : 0.8f;
            auto dsp = preparedWith (t);
            auto x = sine (200.0, 3.0, sr, 0.5f);
            dsp.process (x, t);
            h2[i] = toDb (magnitudeAt (x, 400.0, sr, 0, 96000, 48000) / magnitudeAt (x, 200.0, sr, 0, 96000, 48000));
            if (i == 1)
            {
                for (int k = 96000; k < 144000; ++k)
                    dc += x.getSample (0, k);
                dc /= 48000.0;
            }
        }
        r.check (h2[0] < -80.0f && h2[1] > -40.0f && std::abs (dc) < 0.002,
                 "Bias, Drive 12 dB: 2. Oberton ohne " + fmt (h2[0], 1) + " / mit 80 % " + fmt (h2[1], 1) + " dB, Gleichanteil " + fmt ((float) dc, 4));
    }

    // Saturate: kleine Signale unverändert, bei mittlerem Pegel mehr Obertöne
    {
        auto s = make (1, 2000.0f, 0.5f);
        s.saturate = true;
        float worst = 0.0f;
        for (double hz : { 100.0, 1000.0, 2000.0, 5000.0 })
            worst = juce::jmax (worst, std::abs (measureDb (s, hz, 0.0005f) - (float) LadderFilterDsp::responseDb (s, hz, sr)));

        float h3[2];
        for (int i = 0; i < 2; ++i)
        {
            auto t = make (0, 18000.0f, 0.0f, 0.0f);
            t.saturate = i == 1;
            auto dsp = preparedWith (t);
            auto x = sine (200.0, 1.0, sr, 0.5f);
            dsp.process (x, t);
            h3[i] = toDb (magnitudeAt (x, 600.0, sr, 0, 24000, 24000) / magnitudeAt (x, 200.0, sr, 0, 24000, 24000));
        }
        r.check (worst < 0.1f && h3[1] > h3[0] + 10.0f,
                 "Saturate: kleiner Pegel = Anzeige (" + fmt (worst, 3) + " dB), -6 dBFS 3. Oberton aus " + fmt (h3[0], 1) + " / an " + fmt (h3[1], 1) + " dB");

        auto ext = make (0, 800.0f, 1.0f, 24.0f);
        ext.saturate = true;
        ext.bias = -1.0f;
        auto dsp = preparedWith (ext);
        auto x = noise (2.0, sr, 1.0f);
        dsp.process (x, ext);
        r.check (allFinite (x) && peak (x) < 2.0f, "Resonanz 100 %, Drive 24 dB, Bias -100 %, Saturate, Rauschen 0 dBFS: Spitze " + fmt (peak (x), 2));
    }

    // Die beiden Typen klingen verschieden (Diode: weicherer Knick)
    {
        const auto t = measureDb (make (0, 1000.0f, 0.0f), 1000.0), d = measureDb (make (1, 1000.0f, 0.0f), 1000.0);
        r.check (std::abs (t - d) > 1.0f, "Transistor / Diode bei Cutoff, Resonanz 0: " + fmt (t, 1) + " / " + fmt (d, 1) + " dB (verschieden)");
    }

    // Latenz 0
    {
        const auto s = make (0, 15000.0f, 0.0f);
        auto dsp = preparedWith (s);
        auto x = impulse (2048, 200);
        dsp.process (x, s);
        r.check (peak (x, 0, 200) == 0.0f && std::abs (x.getSample (0, 200)) > 0.05f, "Latenz 0: Antwort beginnt im Impuls-Sample");
    }

    // Regler und Typ während der Wiedergabe umschalten: kein Sprung
    {
        LadderFilterDsp dsp;
        dsp.prepare (sr, 512, 2);
        auto x = sine (110.0, 4.0, sr, 0.25f);
        for (int start = 0, block = 0; start < x.getNumSamples(); start += 256, ++block)
        {
            LadderFilterDsp::Settings s;
            s.type = (block / 17) % 2;
            s.cutoffHz = (block / 10) % 2 == 0 ? 300.0f : 3000.0f;
            s.resonance = (block / 13) % 2 == 0 ? 0.2f : 0.8f;
            s.driveDb = (block / 7) % 2 == 0 ? 0.0f : 12.0f;
            s.bias = (block / 5) % 3 == 0 ? 0.0f : ((block / 5) % 3 == 1 ? 0.7f : -0.7f);
            s.saturate = (block / 8) % 2 == 1;
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, start, juce::jmin (256, x.getNumSamples() - start));
            dsp.process (view, s);
        }
        r.check (maxStep (x) < 0.08f && allFinite (x), "Typ/Cutoff/Resonanz/Drive/Bias/Saturate umschalten ohne Sprung (größter Schritt " + fmt (maxStep (x), 4) + ")");
    }

    // Mono, 96 kHz, Stille
    {
        LadderFilterDsp mono;
        mono.prepare (96000.0, 512, 1);
        auto m = sine (100.0, 1.0, 96000.0, 0.01f, 1);
        mono.process (m, make (1, 2000.0f, 0.5f));
        const auto db = toDb (magnitudeAt (m, 100.0, 96000.0, 0, 48000, 48000) / 0.01f);
        r.check (near (db, 0.0f, 0.1f), "Mono, 96 kHz: Durchlass 100 Hz " + fmt (db) + " dB");

        auto s = make (0, 1000.0f, 1.0f, 24.0f);
        auto dsp = preparedWith (s);
        auto quiet = silence (0.5, sr);
        dsp.process (quiet, s);
        r.check (peak (quiet) == 0.0f, "Stille bleibt still");
    }

    return r.finish();
}
