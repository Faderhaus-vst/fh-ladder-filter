#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <complex>

/** DSP von FH Ladder Filter: 4-poliger Leiter-Tiefpass (24 dB/Okt), ohne Latenz.
    Zwei Topologien: Transistor (vier entkoppelte Stufen) und Diode (gekoppelte Stufen, weicherer Knick,
    andere Resonanz). Beide werden als lineares Zustandsmodell mit Trapez-Integration ohne Verzögerung in der
    Rückkopplung gerechnet (ZDF) - der Kleinsignal-Frequenzgang ist damit exakt berechenbar (Anzeige = Messung).
    Nichtlinear: der Eingang der Leiter (Signal minus Rückkopplung) läuft durch eine Sättigung - Drive treibt sie,
    hohe Resonanz wird dadurch weich begrenzt. Der Eingang kommt nur durch die Sättigung in die Leiter, der Ausgang
    ist deshalb für jedes Eingangssignal begrenzt.
    Resonanz 100 % liegt knapp unter der Selbstoszillation (klingt lange, schaukelt sich nie auf).
    Bias verschiebt den Arbeitspunkt der Eingangssättigung (gerade Obertöne, Kleinsignal-Verstärkung bleibt 1,
    Gleichanteil wird am Ausgang entfernt). Saturate sättigt zusätzlich jede der vier Stufen.
    Durchlass: bei jeder Resonanz 0 dB (Bassverlust ausgeglichen). Cutoff = Frequenz der Resonanzspitze bei voller
    Resonanz (bei wenig Resonanz liegt der sanfte Buckel etwas darunter). */
class LadderFilterDsp
{
public:
    enum Type { transistor, diode, numTypes };

    struct Settings
    {
        float cutoffHz = 1000.0f;   // 20..20000
        float resonance = 0.4f;     // 0..1
        float driveDb = 0.0f;       // 0..24
        int type = transistor;
        float bias = 0.0f;          // -1..1: Arbeitspunkt der Eingangssättigung verschoben -> gerade Obertöne
        bool saturate = false;      // zusätzlich jede Stufe sättigen (dichter, „analoger“)
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Exakter Kleinsignal-Frequenzgang in dB (inkl. Drive-Pegel) - für Anzeige und Test. */
    static double responseDb (const Settings&, double hz, double sampleRate);

    /** Ausgangspegel-Ausgleich für Drive: Ausgang * drive^-0,75 (Kleinsignal also +6 dB bei 24 dB Drive). */
    static constexpr double outputExponent = -0.75;
    static constexpr double headroom = 2.0;   // Sättigung: headroom * tanh (x / headroom)
    static constexpr double stageHeadroom = 1.0;   // Saturate: Grenze je Stufe

private:
    struct Ladder
    {
        double s[2][4] {};          // Integrator-Zustände je Kanal
        double P[4][4] {};          // (I - g A)^-1
        double Pb[4] {};            // g * P * b
        void configure (int type, double g);
        float process (int ch, float x, double inGain, double k, double bias, double stageSat) noexcept;
        void clear() { for (auto& c : s) for (auto& v : c) v = 0.0; }
    };

    double sampleRate = 44100.0;
    Ladder ladders[numTypes];
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoff { 1000.0f }, drive { 1.0f };
    juce::SmoothedValue<float> resonance { 0.4f }, typeMix { 0.0f };   // typeMix: 0 = Transistor, 1 = Diode
    juce::SmoothedValue<float> bias { 0.0f }, stageSat { 0.0f };
    double dcIn[2] {}, dcOut[2] {}, dcCoeff = 0.9997;   // Gleichanteil-Filter 2 Hz am Ausgang (Bias erzeugt Gleichanteil)
    bool fresh = true;
};
