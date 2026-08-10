#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>

// ==========================================================================
// FormulaGenerator
//
// Ported from D:\VST_Project\Wavetable\Assets\index.html (the online formula
// generator): WAVE_DB / MOD_DB / generate() assembly logic, in C++.
// Called from the FormulaPanel GUI to build DUNE3-style formula strings.
// (All text kept in English on purpose to avoid source-encoding issues.)
// ==========================================================================
namespace FormulaGen
{
    struct WaveDef
    {
        const char* name;
        const char* formula; // template containing {x} / {t}
        const char* desc;
    };

    struct WaveCategory
    {
        const char* name;
        std::vector<WaveDef> waves;
    };

    struct ModDef
    {
        const char* name;
        const char* type; // none, phase_add, mix, time_scale, x_shift, x_warp, amp, shape, bitcrush
        const char* code; // template containing {t} {x} {v} {amt} (bitcrush doesn't use this)
        double maxVal;
        bool window = false;
        const char* desc;
    };

    static constexpr int SLOT_COUNT = 3;

    inline const std::vector<WaveCategory>& waveDb()
    {
        static const std::vector<WaveCategory> db = {
            { "Morph / Multi-Stage", {
                { "Sine -> Square -> FM", "lerp(sin({t}),sgn(sin({t})),min(1,y*2))*(1-step(.5,y))+lerp(sgn(sin({t})),sin({t}+sin(2*{t})*4),max(0,(y-.5)*2))*step(.5,y)", "Morphs from Pure Sine (y=0) to Square (y=0.5) to Metallic FM Growl (y=1)." },
                { "Sine -> Saw -> Fold", "lerp(sin({t}),1-2*{x},min(1,y*2))*(1-step(.5,y))+sin((1-2*{x})*(1+(y-.5)*8))*step(.5,y)", "Morphs from Sine to Moog Saw to Wavefolder distortion." },
                { "Pulse -> PWM -> Sync", "sgn(sin({t}+y*3.14))*(1-step(.7,y))+(sin(10*{t}*(1+y*3))*(1-cos({t}))/2)*step(.7,y)", "Pulse width modulation morphing into windowed sync." },
                { "Additive Sub Sweep", "sin({t})+y*.5*sin(2*{t})+pow(y,2)*.3*sin(3*{t})+pow(y,3)*.2*sin(4*{t})", "Harmonics 1 to 4 build up smoothly across WT position." },
            }},
            { "Analog / Basic", {
                { "Pure Sine",     "sin({t})",                              "Pure sine wave. Sub bass / FM base." },
                { "Linear Saw",    "1-2*{x}",                               "Ideal sawtooth. Bright, rich harmonics." },
                { "Soft Saw",      "sin({t})-.5*sin(2*{t})",                "Moog-style warm saw." },
                { "Triangle",      "abs(2*{x}-1)*2-1",                      "Triangle wave. Flute / lead tones." },
                { "Pulse (Narrow)","sgn(sin({t})-.5)",                      "Pulse wave. Acid bass, chiptune." },
                { "Square",        "sgn(sin({t}))",                         "Square wave. Hollow, clarinet-like." },
            }},
            { "Saturation", {
                { "Hard Clip",  "max(min(sin({t})*3,1),-1)",     "Hard-clipped, fat waveform." },
                { "Tube Sat",   "tanh(sin({t})*5)",               "Warm tube-style saturation." },
                { "Donk Fold",  "sin(sin({t})*3)",                "FM-ish metallic donk bass." },
                { "Asymmetric", "sin({t})+.5*pow(sin({t}),2)",    "Asymmetric distortion, even harmonics." },
                { "Rectified",  "max(sin({t}),0)",                "Half-wave rectified, octave up." },
            }},
            { "FM / Metal", {
                { "Simple FM",  "sin({t}+sin({t}))",           "Basic FM. Fat bass." },
                { "Octave FM",  "sin({t}+sin(2*{t}))",         "Sharp octave FM." },
                { "Power FM",   "sin(2*{t}+sin(3*{t}))",       "Fifth power-chord FM." },
                { "Bell FM",    "sin({t}+sin(5.4*{t}))",       "Bell-like inharmonic partials." },
                { "Feedback",   "sin({t}+sin({t})*3)",         "Noisy, aggressive FM." },
            }},
            { "Organ / Additive", {
                { "Drawbar",       "sin({t})+.5*sin(2*{t})+.3*sin(3*{t})", "Classic drawbar organ." },
                { "Hollow",        "sin({t})+sin(3*{t})/3+sin(5*{t})/5",   "Hollow, woodwind-like." },
                { "Octave Stack",  "sin({t})+.5*sin(2*{t})+.25*sin(4*{t})","Big pad-style octave stack." },
                { "Liquid Saw",    "sin({t})+sin(2*{t})/2+sin(3*{t})/3",   "Smooth, liquid saw tone." },
                { "Chord",         "sin({t})+sin(1.5*{t})+sin(2*{t})",     "Major chord from one note." },
            }},
            { "Vowel / Formant", {
                { "Formant 'Ah'",  "exp(-2*{x})*sin(8*{t})",                 "'Ah' vowel formant." },
                { "Formant 'Ee'",  "exp(-{x})*(sin(3*{t})+sin(20*{t}))",     "'Ee' vowel formant." },
                { "Windowed Sync", "sin(10*{t})*(1-cos({t}))/2",             "Windowed sync, vocal-ish." },
                { "Nasal",         "sin({t})*cos(4*{t})",                    "Nasal, muffled tone." },
                { "Vocal Fry",     "sin({t})*(1+.5*rnd({x}))",               "Raspy vocal-fry texture." },
            }},
            { "Math / Exotic", {
                { "Sinc",       "sin(5*{t})/(1+5*{t})",  "Hard digital tone (sinc function)." },
                { "Parabolic",  "4*{x}*(1-{x})",          "Parabolic curve. Cheap to compute." },
                { "Hyperbolic", "1/(1+{x}*10)",           "Spiky hyperbolic shape." },
                { "AM Noise",   "sin(20*{t})*sin(22*{t})","Sci-fi ring-mod noise." },
                { "Abs Sine",   "abs(sin({t}))",          "Full-wave rectified (2x frequency)." },
            }},
            { "Granular / FX", {
                { "Ring Mod",       "sin({t})*sin(6*{t})",                        "Bell-like metallic tone." },
                { "Gated Burst",    "sin(15*{t})*max(sin({t}),0)",                "Glitchy burst noise." },
                { "Tremolo",        "sin(10*{t})*(.5+.5*sin({t}))",               "Strong amplitude wobble." },
                { "Gaussian Grain", "sin(10*{t})*exp(-50*pow({x}-.5,2))",         "Smooth granular grain." },
                { "Tri Grain",      "sin(10*{t})*(1-abs(2*{x}-1))",               "Sharp digital grain." },
            }},
            { "Wobble / Dubstep", {
                { "Cyber Wobble",  "tanh(sin({t}*(1+y*8))*(2+y*12))", "Heavy growl wobble morphing across position y." },
                { "Talking Growl", "sin({t}+sin({t}*(1.5+y*4))*(3+y*8))*(.6+.4*cos(2*{t}*(1+y)))", "Vowel talking growl bass." },
                { "Modern Yoi",    "lerp(sin({t}+sin(2*{t})*2),sgn(sin({t}*3))*sin(5*{t}),y)", "Modern dubstep Yoi morph." },
                { "Sub Wobbler",   "sin({t})+sin({t}*(.5+y*2))*y*.7", "Deep sub bass wobble." },
            }},
            { "Sizzle / High Noise", {
                { "Hi-Hat Sizzle", "sin(12*{t})*exp(-4*{x})+noise({x}*120)*exp(-3*{x})", "High-frequency metallic sizzle." },
                { "Cymbal Crash",  "(sin(17.3*{t})+sin(29.7*{t})+noise({x}*200)*2)*exp(-2*{x})", "Dense metallic cymbal sizzle." },
                { "White Sizzle",  "noise({x}*300)*sin(50*{t})", "Aggressive sizzle noise burst." },
            }},
            { "Glass / Shatter", {
                { "Glass Shatter", "sin(33.1*{t}+noise({x}*400)*25)*exp(-12*{x})*(1-step(.6,{x}))", "Sharp shattering glass transient." },
                { "Crystal Shard", "(sin(14.7*{t})+sin(37.1*{t})*.7)*exp(-8*{x})+noise({x}*300)*exp(-20*{x})", "Shimmering crystal break." },
                { "Ice Fracture",  "sin({t}*(10+30*pow({x},.3)))*exp(-15*{x})", "High-pitch ice fracture crackle." },
            }},
            { "Water / Droplets", {
                { "Water Drop",  "sin({t}*(1+12*exp(-18*{x})))*exp(-6*{x})", "Frequency-dropping water droplet." },
                { "Hydro Pluck", "sin(8*{t}+25*exp(-35*{x}))*exp(-8*{x})", "Aquatic hydro droplet transient." },
                { "Ripple Wave", "sin(6*{t})*exp(-4*{x})*cos(40*{x})", "Smooth liquid ripple texture." },
            }},
            { "Creative / FX", {
                { "Quantum Plasma", "sin({t}*(1+sin(7*{t}*y)*3))*(1-abs(2*{x}-1))", "Morphing energy beam plasma." },
                { "Cyber Laser",    "sin(100*{t}*exp(-15*{x}))*exp(-4*{x})", "Sci-fi laser beam sweep." },
                { "Stargate Warp",  "sin({t}+sin({t}*5.5)*cos({t}*.5*y)*10)", "Complex cosmic portal texture." },
            }},
        };
        return db;
    }

    inline const std::vector<ModDef>& modDb()
    {
        static const std::vector<ModDef> db = {
            { "-- None --",  "none",       "",                                       0,  false, "No modulation" },
            { "Disperser",   "phase_add",  "sin({t})*{amt}*20",                      2,  false, "All-pass phase smear (laser)" },
            { "FM (Metal)",  "phase_add",  "sin({t})*{amt}*8",                       5,  false, "Basic FM (growl)" },
            { "Self FM",     "phase_add",  "sin({t})*{amt}*5",                       3,  false, "Noisy self-modulation" },
            { "Reverb",      "mix",        "{v}+.6*sin({t}+{amt}*20)",               1,  false, "Metallic comb filter" },
            { "Diffusion",   "mix",        "{v}+{amt}*.3*sin({x}*251)*exp(-{x}*5)",  1,  false, "High-frequency noise grain" },
            { "Sub Gen",     "mix",        "{v}+.5*{amt}*sin({t}*.5)",               1,  false, "Sub-octave bass generator" },
            { "Hard Sync",   "time_scale", "(1+{amt})",                             10,  false, "Pitch rise" },
            { "Win Sync",    "time_scale", "(1+{amt})",                             10,  true,  "Windowed sync (formant)" },
            { "PWM",         "x_shift",    "{amt}*.5",                               1,  false, "Pulse width" },
            { "Bend",        "x_warp",     "pow({x},1/(1+{amt}))",                   3,  false, "Left/right stretch (warp)" },
            { "Tremolo",     "amp",        "{v}*(1-{amt}*.5+{amt}*.5*sin({t}))",     1,  false, "Volume wobble" },
            { "Ring Mod",    "amp",        "{v}*sin({t}*(1+{amt}*10))",              5,  false, "Dissonant ring mod" },
            { "Formant Shift","amp",       "{v}*(.5+.5*cos({t}*(1+{amt}*4)))",       1,  false, "Vocal formant shift" },
            { "Gater",       "amp",        "{v}*max(sgn(sin({t}*{amt}*10)),0)",      5,  false, "Rhythmic gate" },
            { "Bitcrush",    "bitcrush",   "",                                       1,  false, "Lo-fi stepped waveform" },
            { "Fold Dist",   "shape",      "sin({v}*(1+{amt}*4))",                   3,  false, "Foldback distortion" },
            { "Saturator",   "shape",      "tanh({v}*(1+{amt}*10))",                 2,  false, "Fat saturation" },
            { "Rectify",     "shape",      "max({v},-{v}*(1-{amt}))",                1,  false, "Half-wave rectify / invert" },
            { "Asym Push",   "shape",      "{v}+{amt}*.5*pow({v},2)",                1,  false, "Asymmetric distortion" },
            { "Gate Dist",   "shape",      "{v}*max(sgn(abs({v})-{amt}*.5),0)",      1,  false, "Low-level cut" },
            { "Invert",      "shape",      "{v}*(1-2*{amt})",                        1,  false, "Phase invert" },
        };
        return db;
    }

    // Equivalent of JS "val.toFixed(2).replace(/\.?0+$/,'').replace(/^0\./,'.')"
    inline juce::String formatNum(double v)
    {
        juce::String s(v, 10);
        if (s.containsChar('.'))
        {
            while (s.endsWithChar('0')) s = s.dropLastCharacters(1);
            if (s.endsWithChar('.')) s = s.dropLastCharacters(1);
        }
        if (s.startsWith("0.")) s = s.substring(1);
        else if (s.startsWith("-0.")) s = "-" + s.substring(2);
        return s;
    }

    // modType[i]  : index into modDb() (0 = None)
    // amt01[i]    : slider value 0.0-1.0 (rawVal)
    // linkY[i]    : whether LINK Y (follow frame position) is enabled
    inline juce::String generate(const juce::String& baseFormulaIn,
                                  const std::array<int, SLOT_COUNT>& modType,
                                  const std::array<double, SLOT_COUNT>& amt01,
                                  const std::array<bool, SLOT_COUNT>& linkY)
    {
        const auto& mods = modDb();
        const juce::String PI2 = "6.28318530717958647692";

        juce::String t_scale, t_add, x_shift;
        juce::String x_warp_code = "{x}";

        struct PostOp { bool isBitcrush; juce::String code; juce::String amt; juce::String step; };
        std::vector<PostOp> postOps;

        for (int i = 0; i < SLOT_COUNT; ++i)
        {
            int idx = modType[(size_t)i];
            if (idx < 0 || idx >= (int)mods.size()) continue;
            const ModDef& mod = mods[(size_t)idx];
            juce::String type(mod.type);
            if (type == "none") continue;

            double rawVal = amt01[(size_t)i];
            bool isLink = linkY[(size_t)i];
            double maxVal = mod.maxVal != 0.0 ? mod.maxVal : 1.0;
            double val = rawVal * maxVal;
            if (val == 0.0) continue;

            juce::String valStr = formatNum(val);
            juce::String amtStr = isLink ? ("(" + valStr + "*y)") : valStr;

            if (type == "time_scale")
                t_scale += "*(1+" + amtStr + ")";
            else if (type == "x_shift")
                x_shift += "+" + amtStr;
            else if (type == "x_warp")
                x_warp_code = juce::String(mod.code).replace("{x}", x_warp_code).replace("{amt}", amtStr);
            else if (type == "phase_add")
            {
                juce::String internal_t = "(x*" + PI2 + ")";
                juce::String code = juce::String(mod.code).replace("{t}", internal_t).replace("{x}", "x").replace("{amt}", amtStr);
                t_add += "+" + code;
            }
            else if (type == "bitcrush")
            {
                double q_static = 30.0 - (val * 28.0);
                juce::String q_link = "(30-" + formatNum(val * 28.0) + "*y)";
                juce::String step = isLink ? ("1/" + q_link) : formatNum(1.0 / q_static);
                postOps.push_back({ true, {}, {}, step });
            }
            else if (type == "amp" || type == "shape" || type == "mix")
            {
                postOps.push_back({ false, mod.code, amtStr, {} });
            }
        }

        juce::String x_fin_raw = (x_warp_code == "{x}") ? juce::String("x") : x_warp_code.replace("{x}", "x");
        if (x_shift.isNotEmpty()) x_fin_raw = "(" + x_fin_raw + x_shift + ")";

        juce::String t_fin = x_fin_raw + "*" + PI2 + t_scale;
        if (t_add.isNotEmpty()) t_fin = "(" + t_fin + t_add + ")";

        juce::String x_fin_str = x_fin_raw;
        if (baseFormulaIn.contains("{x}"))
            x_fin_str = "mod(" + t_fin + "/" + PI2 + ",1)";

        juce::String result = baseFormulaIn.replace("{t}", t_fin).replace("{x}", x_fin_str);

        for (auto& op : postOps)
        {
            if (op.isBitcrush)
            {
                juce::String v = "(" + result + ")";
                result = v + "-mod(" + v + "," + op.step + ")";
            }
            else
            {
                result = juce::String(op.code)
                             .replace("{v}", "(" + result + ")")
                             .replace("{t}", t_fin)
                             .replace("{x}", x_fin_str)
                             .replace("{amt}", op.amt);
            }
        }

        result = result.removeCharacters(" \t\r\n");
        return result;
    }
}
