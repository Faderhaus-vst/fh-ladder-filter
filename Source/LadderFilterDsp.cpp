#include "LadderFilterDsp.h"

namespace
{
    using cd = std::complex<double>;

    /** Zustandsmatrizen (normiert auf w = 1): Transistor = vier Tiefpass-Stufen hintereinander,
        Diode = Stufen, die sich gegenseitig belasten: y_n' = (y_n-1 - y_n) + c (y_n+1 - y_n), Kopplung c = 0,5 ("coupling").
        Eingang in Stufe 1; beide haben DC-Verstärkung 1 und reelle, negative Pole (stabil, Phase monoton). */
    constexpr double coupling = 0.5;
    constexpr double matrices[LadderFilterDsp::numTypes][4][4] = {
        { { -1, 0, 0, 0 }, { 1, -1, 0, 0 }, { 0, 1, -1, 0 }, { 0, 0, 1, -1 } },
        { { -1 - coupling, coupling, 0, 0 }, { 1, -1 - coupling, coupling, 0 }, { 0, 1, -1 - coupling, coupling }, { 0, 0, 1, -1 } },
    };

    /** Löst M x = rhs (4x4, Gauß mit Pivotsuche). */
    template <typename T>
    void solve4 (T M[4][4], T rhs[4])
    {
        for (int c = 0; c < 4; ++c)
        {
            int p = c;
            for (int r = c + 1; r < 4; ++r)
                if (std::abs (M[r][c]) > std::abs (M[p][c]))
                    p = r;
            if (p != c)
            {
                for (int j = 0; j < 4; ++j)
                    std::swap (M[c][j], M[p][j]);
                std::swap (rhs[c], rhs[p]);
            }
            for (int r = c + 1; r < 4; ++r)
            {
                const T f = M[r][c] / M[c][c];
                for (int j = c; j < 4; ++j)
                    M[r][j] -= f * M[c][j];
                rhs[r] -= f * rhs[c];
            }
        }
        for (int r = 3; r >= 0; --r)
        {
            for (int j = r + 1; j < 4; ++j)
                rhs[r] -= M[r][j] * rhs[j];
            rhs[r] /= M[r][r];
        }
    }

    /** Offene Leiter (ohne Rückkopplung) bei normierter analoger Frequenz s: y4 / u. */
    cd openLoop (int type, cd s)
    {
        cd M[4][4], v[4] = { 1.0, 0.0, 0.0, 0.0 };
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                M[r][c] = (r == c ? s : cd (0.0)) - matrices[type][r][c];
        solve4 (M, v);
        return v[3];
    }

    /** Je Topologie: Frequenz der Resonanz (Phase -180 Grad) und Rückkopplung für Selbstoszillation. */
    struct Tuning { double omega = 1.0, kOsc = 4.0; };

    Tuning computeTuning (int type)
    {
        double lo = 0.01, hi = 100.0;   // Phase fällt monoton von 0 auf -360 Grad
        for (int i = 0; i < 200; ++i)
        {
            const double mid = std::sqrt (lo * hi);
            const auto h = openLoop (type, cd (0.0, mid));
            // bis -180 Grad ist der Imaginärteil negativ, danach (bis -360 Grad) positiv
            if (h.imag() > 0.0) hi = mid; else lo = mid;
        }
        Tuning t;
        t.omega = std::sqrt (lo * hi);
        t.kOsc = 1.0 / std::abs (openLoop (type, cd (0.0, t.omega)));
        return t;
    }

    const Tuning& tuning (int type)
    {
        static const Tuning t[LadderFilterDsp::numTypes] = { computeTuning (0), computeTuning (1) };
        return t[type];
    }

    double integratorGain (int type, double hz, double sr)
    {
        hz = juce::jlimit (20.0, 0.45 * sr, hz);
        return std::tan (juce::MathConstants<double>::pi * hz / sr) / tuning (type).omega;
    }

    double feedbackFor (int type, double resonance)
    {
        return 0.995 * tuning (type).kOsc * juce::jlimit (0.0, 1.0, resonance);
    }

    inline double saturate (double x) noexcept
    {
        constexpr double h = LadderFilterDsp::headroom;
        return h * std::tanh (x / h);
    }
}

void LadderFilterDsp::Ladder::configure (int type, double g)
{
    double M[4][4];
    for (int c = 0; c < 4; ++c)
    {
        // Spalte c von (I - g A)^-1
        for (int r = 0; r < 4; ++r)
            for (int j = 0; j < 4; ++j)
                M[r][j] = (r == j ? 1.0 : 0.0) - g * matrices[type][r][j];
        double e[4] = { 0.0, 0.0, 0.0, 0.0 };
        e[c] = 1.0;
        solve4 (M, e);
        for (int r = 0; r < 4; ++r)
            P[r][c] = e[r];
    }
    for (int r = 0; r < 4; ++r)
        Pb[r] = g * P[r][0];   // b = (1, 0, 0, 0)
}

float LadderFilterDsp::Ladder::process (int ch, float x, double inGain, double k, double b, double stageSat) noexcept
{
    auto& st = s[ch];
    double ps[4];
    for (int r = 0; r < 4; ++r)
        ps[r] = P[r][0] * st[0] + P[r][1] * st[1] + P[r][2] * st[2] + P[r][3] * st[3];

    // Rückkopplung ohne Verzögerung: u = in - k * y4, y4 = ps[3] + Pb[3] * u  ->  linear lösen, dann sättigen.
    // Bias b verschiebt den Arbeitspunkt; durch die Steigung dort geteilt, damit kleine Signale unverändert durchgehen.
    const double uLinear = (inGain * x - k * ps[3]) / (1.0 + k * Pb[3]);
    double u = saturate (uLinear);
    if (b != 0.0)
    {
        const double t = std::tanh (b / headroom);
        u = (saturate (uLinear + b) - saturate (b)) / (1.0 - t * t);
    }

    double y4 = 0.0;
    for (int r = 0; r < 4; ++r)
    {
        double y = ps[r] + Pb[r] * u;
        if (stageSat > 0.0)
            y += stageSat * (stageHeadroom * std::tanh (y / stageHeadroom) - y);
        st[r] = 2.0 * y - st[r];
        if (std::abs (st[r]) < 1.0e-25)
            st[r] = 0.0;
        if (r == 3)
            y4 = y;
    }
    return (float) y4;
}

void LadderFilterDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    cutoff.reset (sr, 0.02);
    drive.reset (sr, 0.02);
    resonance.reset (sr, 0.02);
    typeMix.reset (sr, 0.03);
    bias.reset (sr, 0.02);
    stageSat.reset (sr, 0.03);
    dcCoeff = std::exp (-juce::MathConstants<double>::twoPi * 2.0 / sr);
    reset();
}

void LadderFilterDsp::reset()
{
    cutoff.setCurrentAndTargetValue (cutoff.getTargetValue());
    drive.setCurrentAndTargetValue (drive.getTargetValue());
    resonance.setCurrentAndTargetValue (resonance.getTargetValue());
    typeMix.setCurrentAndTargetValue (typeMix.getTargetValue());
    bias.setCurrentAndTargetValue (bias.getTargetValue());
    stageSat.setCurrentAndTargetValue (stageSat.getTargetValue());
    for (int ch = 0; ch < 2; ++ch)
        dcIn[ch] = dcOut[ch] = 0.0;
    for (int t = 0; t < numTypes; ++t)
    {
        ladders[t].clear();
        ladders[t].configure (t, integratorGain (t, cutoff.getCurrentValue(), sampleRate));
    }
    fresh = true;
}

void LadderFilterDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    cutoff.setTargetValue (juce::jlimit (20.0f, 20000.0f, s.cutoffHz));
    resonance.setTargetValue (juce::jlimit (0.0f, 1.0f, s.resonance));
    drive.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (0.0f, 24.0f, s.driveDb)));
    typeMix.setTargetValue (s.type == diode ? 1.0f : 0.0f);
    bias.setTargetValue (juce::jlimit (-1.0f, 1.0f, s.bias));
    stageSat.setTargetValue (s.saturate ? 1.0f : 0.0f);

    if (fresh)   // nach prepare/reset: erste Einstellungen direkt übernehmen, nicht hingleiten
    {
        fresh = false;
        cutoff.setCurrentAndTargetValue (cutoff.getTargetValue());
        drive.setCurrentAndTargetValue (drive.getTargetValue());
        resonance.setCurrentAndTargetValue (resonance.getTargetValue());
        typeMix.setCurrentAndTargetValue (typeMix.getTargetValue());
        bias.setCurrentAndTargetValue (bias.getTargetValue());
        stageSat.setCurrentAndTargetValue (stageSat.getTargetValue());
        for (int t = 0; t < numTypes; ++t)
            ladders[t].configure (t, integratorGain (t, cutoff.getCurrentValue(), sampleRate));
    }

    const int n = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());

    for (int i = 0; i < n; ++i)
    {
        if (cutoff.isSmoothing())
        {
            const double hz = cutoff.getNextValue();
            for (int t = 0; t < numTypes; ++t)
                ladders[t].configure (t, integratorGain (t, hz, sampleRate));
        }

        const double r = resonance.getNextValue();
        const double dg = drive.getNextValue();
        const float mix = typeMix.getNextValue();
        const double outGain = std::pow (dg, outputExponent);
        const double b = 0.5 * headroom * bias.getNextValue();
        const double sat = stageSat.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* x = buffer.getWritePointer (ch);
            double y = 0.0;
            for (int t = 0; t < numTypes; ++t)
            {
                const double k = feedbackFor (t, r);
                const double inGain = dg * (1.0 + k);   // DC-Verstärkung beider Leitern ist 1 -> Durchlass 0 dB
                const float v = ladders[t].process (ch, x[i], inGain, k, b, sat);
                y += (t == diode ? mix : 1.0f - mix) * v;
            }
            y *= outGain;

            // Gleichanteil entfernen (Bias und Sättigung erzeugen ihn), 2 Hz
            const double blocked = y - dcIn[ch] + dcCoeff * dcOut[ch];
            dcIn[ch] = y;
            dcOut[ch] = std::abs (blocked) < 1.0e-25 ? 0.0 : blocked;
            x[i] = (float) blocked;
        }
    }
}

double LadderFilterDsp::responseDb (const Settings& s, double hz, double sr)
{
    const int type = juce::jlimit (0, numTypes - 1, s.type);
    const double g = integratorGain (type, juce::jlimit (20.0f, 20000.0f, s.cutoffHz), sr);
    const double k = feedbackFor (type, s.resonance);
    const double dg = juce::Decibels::decibelsToGain ((double) juce::jlimit (0.0f, 24.0f, s.driveDb));

    const double omega = std::tan (juce::MathConstants<double>::pi * juce::jmin (hz, 0.4999 * sr) / sr) / g;
    const cd h0 = openLoop (type, cd (0.0, omega));
    const cd h = dg * std::pow (dg, outputExponent) * (1.0 + k) * h0 / (1.0 + k * h0);
    return 20.0 * std::log10 (std::max (1.0e-9, std::abs (h)));
}
