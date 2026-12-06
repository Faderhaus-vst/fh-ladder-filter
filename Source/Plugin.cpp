#include "PbPlugin.h"
#include "LadderFilterDsp.h"
#include "PbDisplays.h"

using namespace juce;

/** FH Ladder Filter: Cutoff, Resonanz, Drive, Typ (Transistor/Diode) - ohne Latenz. */
class LadderFilterProcessor : public pb::Processor
{
public:
    LadderFilterProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::hzParam ("cutoff", "param.cutoff", 20.0f, 20000.0f, 1000.0f));
        layout.add (pb::percentParam ("resonance", "param.resonance", 0.4f));
        layout.add (pb::dbParam ("drive", "param.drive", 0.0f, 24.0f, 0.0f));
        layout.add (pb::choiceParam ("type", "param.type", { "Transistor", "Diode" }, 0));
        layout.add (pb::floatParam ("bias", "param.bias", -100.0f, 100.0f, 0.0f, "%", 0.0f, 0));
        layout.add (pb::boolParam ("saturate", "param.saturate", false));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "cutoff", "resonance", "drive", "type", "bias", "saturate" }; }
    Point<int> getEditorSize() const override { return { 700, 360 }; }

    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Cutoff 1000 Hz, Resonanz 40 %, Drive 0, Transistor, Bias 0 %, Saturate aus).
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Bass", "Bass rund",                    { { "cutoff", 400 },  { "resonance", 20 }, { "drive", 4 } } },
            { "Bass", "Bass knurrt",                  { { "cutoff", 700 },  { "resonance", 55 }, { "drive", 10 }, { "saturate", 1 } } },
            { "Bass", "Acid",                         { { "cutoff", 900 },  { "resonance", 85 }, { "drive", 12 }, { "type", 1 }, { "saturate", 1 } } },

            { "Synth", "Pad weich",                   { { "cutoff", 2500 }, { "resonance", 15 } } },
            { "Synth", "Lead singt",                  { { "cutoff", 1800 }, { "resonance", 65 }, { "drive", 6 } } },
            { "Synth", "Kreischt",                    { { "cutoff", 2200 }, { "resonance", 95 }, { "drive", 16 }, { "type", 1 } } },

            { "Drums", "Drums wärmer",            { { "cutoff", 6000 }, { "resonance", 10 }, { "drive", 6 }, { "saturate", 1 } } },
            { "Drums", "Drums gedämpft",              { { "cutoff", 900 },  { "resonance", 30 }, { "drive", 8 } } },

            { "Kreativ", "Schief verzerrt",           { { "cutoff", 1500 }, { "resonance", 50 }, { "drive", 10 }, { "bias", 60 }, { "saturate", 1 } } },
            { "Kreativ", "Diode dreckig",             { { "cutoff", 1200 }, { "resonance", 70 }, { "drive", 12 }, { "type", 1 }, { "bias", -40 }, { "saturate", 1 } } },
        };
    }

    std::unique_ptr<Component> createDisplay() override
    {
        return std::make_unique<pb::ResponseDisplay> (
            [this] { const auto s = settings(); return String (s.cutoffHz) + "/" + String (s.resonance) + "/" + String (s.driveDb) + "/"
                                                       + String (s.type) + "/" + String (displayRate()); },
            [this] (double hz) { return LadderFilterDsp::responseDb (settings(), hz, displayRate()); },
            -48.0f, 24.0f, 12.0f,
            [this] { return params.getParameter ("type")->getCurrentValueAsText(); },   // Statuszeile (7a)
            [this] { return std::vector<double> { param ("cutoff") }; });   // Griff an der Grenzfrequenz
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override { dsp.process (buffer, settings()); }

private:
    LadderFilterDsp::Settings settings() const
    {
        LadderFilterDsp::Settings s;
        s.cutoffHz = param ("cutoff");
        s.resonance = param ("resonance");
        s.driveDb = param ("drive");
        s.type = roundToInt (param ("type"));
        s.bias = param ("bias") / 100.0f;
        s.saturate = param ("saturate") > 0.5f;
        return s;
    }

    double displayRate() const { return jmax (44100.0, getProcessingSampleRate()); }

    LadderFilterDsp dsp;
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LadderFilterProcessor(); }
