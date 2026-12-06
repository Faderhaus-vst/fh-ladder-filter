// FH Ladder Filter: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Auswahl Transistor/Diode in beiden Sprachen gleich)
        { "param.cutoff",    "Cutoff",    "Cutoff" },
        { "param.resonance", "Resonance", "Resonanz" },
        { "param.drive",     "Drive",     "Drive" },
        { "param.type",      "Type",      "Typ" },
        { "param.bias",      "Bias",      "Bias" },
        { "param.saturate",  "Saturate",  "Saturate" },

        // Werks-Presets (Kategorie Kreativ aus dem Kit)
        { "Bass rund",        "Round Bass",       "Bass rund" },
        { "Bass knurrt",      "Growling Bass",    "Bass knurrt" },
        { "Pad weich",        "Soft Pad",         "Pad weich" },
        { "Lead singt",       "Singing Lead",     "Lead singt" },
        { "Kreischt",         "Screaming",        "Kreischt" },
        { "Drums wärmer",     "Warmer Drums",     "Drums wärmer" },
        { "Drums gedämpft",   "Muffled Drums",    "Drums gedämpft" },
        { "Schief verzerrt",  "Skewed Distortion", "Schief verzerrt" },
        { "Diode dreckig",    "Dirty Diode",      "Diode dreckig" },
    };
    return table;
}
