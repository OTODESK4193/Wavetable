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

    enum class LinkMode
    {
        LinkX_Off, // "x" (小文字, 消灯): X軸リニアグラデーション (amt * x)
        LinkX_On,  // "X" (大文字, 点灯): X軸ウインドウモジュレーション (amt * sin(x * pi))
        LinkY_Off, // "y" (小文字, 消灯): 固定モジュレーション (amt)
        LinkY_On   // "Y" (大文字, 点灯): Y軸フレームグラデーション (amt * y)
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
                { "PWM Pulse Morph", "x<(0.05+0.9*y)?1:-1", "PWM pulse wave morphing duty cycle continuously across Pos." },
                { "Sliced Wave", "x<y?sin({t}):0", "Waveform sliced off as Pos increases." },
                { "Threshold Clip", "abs(sin({t}))>(1-y*.9)?sgn(sin({t})):sin({t})", "Dynamic peak clipping across Pos using conditional logic." },
                { "Split Dual Tone", "x<.5?sin({t}):sin({t}*(1+4*y))", "Dual-tone split wave; second half harmonics grow with Pos." },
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
                { "Ring Mod",       "sin({t})*sin((4+8*y)*{t})",                        "Bell-like metallic tone; carrier ratio widens as Pos (y) moves." },
                { "Gated Burst",    "sin((10+14*y)*{t})*max(sin({t}),0)",               "Glitchy burst noise; burst pitch rises with Pos." },
                { "Tremolo",        "sin((6+10*y)*{t})*(.5+.5*sin({t}))",               "Strong amplitude wobble; wobble rate follows Pos." },
                { "Gaussian Grain", "sin(10*{t})*exp(-50*pow({x}-y,2))",                "Smooth granular grain that scans across the cycle as Pos moves." },
                { "Tri Grain",      "sin((5+10*y)*{t})*(1-abs(2*{x}-1))",               "Sharp digital grain that brightens as Pos increases." },
            }},
            { "Wobble / Dubstep", {
                { "Cyber Wobble",  "tanh(sin({t}*(1+y*8))*(2+y*12))", "Heavy growl wobble morphing across position y." },
                { "Talking Growl", "sin({t}+sin({t}*(1.5+y*4))*(3+y*8))*(.6+.4*cos(2*{t}*(1+y)))", "Vowel talking growl bass." },
                { "Modern Yoi",    "lerp(sin({t}+sin(2*{t})*2),sgn(sin({t}*3))*sin(5*{t}),y)", "Modern dubstep Yoi morph." },
                { "Sub Wobbler",   "sin({t})+sin({t}*(.5+y*2))*y*.7", "Deep sub bass wobble." },
            }},
            { "Sizzle / High Noise", {
                { "Hi-Hat Sizzle", "sin((8+10*y)*{t})*exp(-(2+6*y)*{x})+noise({x}*(80+150*y))*exp(-(1+4*y)*{x})", "High-frequency metallic sizzle; density and decay grow with Pos." },
                { "Cymbal Crash",  "(sin((10+12*y)*{t})+sin((20+18*y)*{t})+noise({x}*(120+180*y))*2)*exp(-(1+3*y)*{x})", "Dense metallic cymbal sizzle that opens up across Pos." },
                { "White Sizzle",  "noise({x}*(100+300*y))*sin((20+60*y)*{t})", "Aggressive sizzle noise burst; brightness tracks Pos." },
            }},
            { "Glass / Shatter", {
                { "Glass Shatter",   "sin((15+25*y)*{t}+noise({x}*(200+400*y))*(10+25*y))*exp(-(6+10*y)*{x})*(1-step(.5+.3*y,{x}))", "Sharp shattering glass transient; shards spread wider as Pos rises." },
                { "Crystal Shard",   "(sin((8+12*y)*{t})+sin((20+25*y)*{t})*.7)*exp(-(4+8*y)*{x})+noise({x}*(150+250*y))*exp(-(10+15*y)*{x})", "Shimmering crystal break that fragments further across Pos." },
                { "Ice Fracture",    "sin({t}*(6+(20+30*y)*pow({x},.3+.4*y)))*exp(-(8+12*y)*{x})", "High-pitch ice fracture crackle, cracking faster as Pos moves." },
                { "Ice Crack Train", "sgn(sin({t}*(20+40*y)))*exp(-mod({x}*(4+8*y),1)*(15+10*y))*noise({x}*(50+100*y))", "Repeating ice-cracking bursts; crack rate and grit increase with Pos." },
            }},
            { "Water / Droplets", {
                { "Water Drop",  "sin({t}*(1+(6+14*y)*exp(-(10+15*y)*{x})))*exp(-(3+6*y)*{x})", "Frequency-dropping water droplet; pitch dive deepens with Pos." },
                { "Hydro Pluck", "sin((4+8*y)*{t}+(10+30*y)*exp(-(20+25*y)*{x}))*exp(-(4+8*y)*{x})", "Aquatic hydro droplet transient that thickens across Pos." },
                { "Ripple Wave", "sin((3+8*y)*{t})*exp(-(2+5*y)*{x})*cos((15+40*y)*{x})", "Liquid ripple texture; ripple density follows Pos." },
                { "Bubble Fizz", "sin({t}*(3+10*y))*exp(-mod({x}*(8+14*y),1)*(8+10*y))", "Bubbling fizz made of repeating bursts (buku-buku); bubble rate rises with Pos." },
            }},
            { "EDM Pluck", {
                { "Pluck Bell",    "sin({t})+(0.3+0.5*y)*sin((3+2*y)*{t})*exp(-3*{x})",       "Bright plucked-bell tone; overtone bite grows with Pos." },
                { "Pluck Perc",    "sgn(sin({t}))*exp(-4*{x})+y*sin((7+6*y)*{t})*exp(-6*{x})", "Percussive digital pluck; clicky top end fades in with Pos." },
                { "Pluck Mallet",  "sin({t}+(2+3*y)*sin(2.01*{t}))*exp(-2*{x})",               "Inharmonic FM mallet pluck (kalimba/marimba-ish)." },
                { "Pluck Kalimba", "sin({t})+(0.4*y)*sin(2.76*{t})+(0.2*y*y)*sin(5.4*{t})",     "Soft kalimba-style pluck that gains upper partials with Pos." },
            }},
            { "EDM Lead", {
                { "Super Lead",   "lerp(sgn(sin({t})),1-2*{x},y)",                    "Morphs square to saw across Pos; classic supersaw-style lead base." },
                { "Trance Lead",  "sin({t})+y*.6*sin(2*{t})+y*y*.4*sin(3*{t})+y*y*y*.25*sin(5*{t})", "Trance lead that stacks harmonics as Pos increases." },
                { "Screech Lead", "sin({t}+sin({t})*(1+y*6))",                        "Screechy FM lead that grows more aggressive with Pos." },
                { "PWM Lead",     "sgn(sin({t})-(0.5-0.45*y))",                       "Pulse-width lead; width tracks Pos directly." },
                { "Formant Lead", "sin({t})*(0.5+0.5*cos({t}*(2+y*6)))",              "Vocal formant-shifted lead across Pos." },
            }},
            { "EDM Bass", {
                { "Reese Growl",   "sin({t})+sin({t}*(1.01+y*0.3))*(0.4+0.4*y)",       "Detuned reese bass; beating growl intensifies with Pos." },
                { "Distorted Sub", "tanh(sin({t})*(2+y*6))",                            "Saturated sub bass that gets grittier as Pos rises." },
                { "Neuro Bass",    "sin({t}+sin(3*{t})*(1+y*5))*(1-0.3*y)",             "Complex neuro/tearout FM bass." },
                { "Sub Growl",     "sin({t})*(1-y)+sgn(sin({t}))*y*0.6+sin({t}*3)*y*0.3","Clean sub morphing into aggressive growl across Pos." },
                { "808 Punch",     "sin({t}*(1+3*exp(-6*{x})))*(1-0.5*y)+tanh(sin({t})*4)*y*0.5", "808-style pitch-drop punch that saturates as Pos rises." },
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
            { "Gate Cut",    "shape",      "abs({v})>{amt}*.8?{v}:0",                1,  false, "Noise gate / amplitude cut via conditional logic" },
            { "Hard Limiter","shape",      "{v}>(1-{amt}*.8)?(1-{amt}*.8):({v}<-(1-{amt}*.8)?-(1-{amt}*.8):{v})", 1, false, "Hard ceiling limiter" },
            { "Zone Mod",    "shape",      "(x>.25&&x<.75)?{v}*(1+{amt}*2):{v}",     1,  false, "Mid-cycle 50% zone focus mod" },
            { "Wavefolder",  "shape",      "sin({v}*(1+{amt}*8))",                   3,  false, "Serge/West-coast wavefolder" },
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
    // linkMode[i] : LinkMode enum (LinkX_Off, LinkX_On, LinkY_Off, LinkY_On)
    inline juce::String generate(const juce::String& baseFormulaIn,
                                  const std::array<int, SLOT_COUNT>& modType,
                                  const std::array<double, SLOT_COUNT>& amt01,
                                  const std::array<LinkMode, SLOT_COUNT>& linkMode)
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
            double maxVal = mod.maxVal != 0.0 ? mod.maxVal : 1.0;
            double val = rawVal * maxVal;
            if (val == 0.0) continue;

            juce::String valStr = formatNum(val);
            juce::String amtStr;
            switch (linkMode[(size_t)i])
            {
                case LinkMode::LinkX_Off: amtStr = "(" + valStr + "*x*y)"; break;
                case LinkMode::LinkX_On:  amtStr = "(" + valStr + "*sin(x*3.14159265358979323846)*y)"; break;
                case LinkMode::LinkY_Off: amtStr = valStr; break;
                case LinkMode::LinkY_On:  amtStr = "(" + valStr + "*y)"; break;
            }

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
                bool isLinkY = (linkMode[(size_t)i] == LinkMode::LinkY_On);
                double q_static = 30.0 - (val * 28.0);
                juce::String q_link = "(30-" + formatNum(val * 28.0) + "*y)";
                juce::String step = isLinkY ? ("1/" + q_link) : formatNum(1.0 / q_static);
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

    // Overload for backward compatibility
    inline juce::String generate(const juce::String& baseFormulaIn,
                                  const std::array<int, SLOT_COUNT>& modType,
                                  const std::array<double, SLOT_COUNT>& amt01,
                                  const std::array<bool, SLOT_COUNT>& linkY)
    {
        std::array<LinkMode, SLOT_COUNT> modes;
        for (size_t i = 0; i < SLOT_COUNT; ++i)
            modes[i] = linkY[i] ? LinkMode::LinkY_On : LinkMode::LinkY_Off;
        return generate(baseFormulaIn, modType, amt01, modes);
    }

    struct ModPipeline
    {
        juce::String xReadExpr;                  // サンプル読み出し位置 (0..1, x,y の式)
        std::vector<juce::String> postOpExprs;    // 順番に適用する v の変換式 (x,y,v の式)
    };

    inline ModPipeline buildModPipeline(const std::array<int, SLOT_COUNT>& modType,
                                         const std::array<double, SLOT_COUNT>& amt01,
                                         const std::array<LinkMode, SLOT_COUNT>& linkMode)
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
            double maxVal = mod.maxVal != 0.0 ? mod.maxVal : 1.0;
            double val = rawVal * maxVal;
            if (val == 0.0) continue;

            juce::String valStr = formatNum(val);
            juce::String amtStr;
            switch (linkMode[(size_t)i])
            {
                case LinkMode::LinkX_Off: amtStr = "(" + valStr + "*x*y)"; break;
                case LinkMode::LinkX_On:  amtStr = "(" + valStr + "*sin(x*3.14159265358979323846)*y)"; break;
                case LinkMode::LinkY_Off: amtStr = valStr; break;
                case LinkMode::LinkY_On:  amtStr = "(" + valStr + "*y)"; break;
            }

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
                bool isLinkY = (linkMode[(size_t)i] == LinkMode::LinkY_On);
                double q_static = 30.0 - (val * 28.0);
                juce::String q_link = "(30-" + formatNum(val * 28.0) + "*y)";
                juce::String step = isLinkY ? ("1/" + q_link) : formatNum(1.0 / q_static);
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

        // Stock Morph は必ず配列参照なので、読み出し位置は常に 0..1 にラップしておく
        juce::String x_fin_str = "mod(" + t_fin + "/" + PI2 + ",1)";

        ModPipeline pipe;
        pipe.xReadExpr = x_fin_str.removeCharacters(" \t\r\n");

        for (auto& op : postOps)
        {
            juce::String expr;
            if (op.isBitcrush)
                expr = "v-mod(v," + op.step + ")";
            else
                expr = juce::String(op.code)
                           .replace("{v}", "v")
                           .replace("{t}", t_fin)
                           .replace("{x}", x_fin_str)
                           .replace("{amt}", op.amt);
            pipe.postOpExprs.push_back(expr.removeCharacters(" \t\r\n"));
        }

        return pipe;
    }
}
