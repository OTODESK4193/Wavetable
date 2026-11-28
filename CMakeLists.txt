cmake_minimum_required(VERSION 3.22)

project(Wavetable VERSION 1.1.2 LANGUAGES C CXX)

# VST3の互換エラー回避
set(JUCE_VST3_AUTO_MANIFEST OFF)
add_compile_definitions(JUCE_VST3_CAN_REPLACE_VST2=0)
add_compile_definitions(JUCE_USE_WINDOWS_MEDIA_FORMAT=1)

# 1. C++20の有効化
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 2. JUCEディレクトリの指定
set(JUCE_DIR "C:/JUCE")
add_subdirectory(${JUCE_DIR} build_juce)

# 3. プラグインの定義
juce_add_plugin(Wavetable
    COMPANY_NAME "OTODESK"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_AUTO_MANIFEST FALSE
    PLUGIN_MANUFACTURER_CODE "Otdk"
    PLUGIN_CODE "Wvt2"
    FORMATS VST3 Standalone
    PRODUCT_NAME "Wavetable1.1.2"
    CHANNEL_CONFIGS 0,2
)

# 4. コンパイルオプション（SIMD最適化と文字コード設定）
target_compile_options(Wavetable PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:
        $<$<CONFIG:Release>:/O2 /fp:fast> /arch:AVX2 /wd4819 /utf-8
    >
)

# 5. ソースコード
target_sources(Wavetable PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h

    # DSP Group (BassSynth からの完全移植)
    Source/DSP/WavetableOscillator.h
    Source/DSP/WavetableData.h
    Source/DSP/LadderFilter.h
    Source/DSP/SineShaper.h
    Source/DSP/SpectralMorphProcessor.h
    Source/DSP/DualFilterEngine.h
    Source/DSP/MsegEngine.h
    Source/DSP/ZeroLatencyLimiter.h
    Source/DSP/ColorIREngine.h
    Source/DSP/DimensionChorus.h
    Source/DSP/StereoDelay.h
    Source/DSP/SimpleReverb.h
    Source/DSP/AmpSim.h
    Source/DSP/DynamicsEngine.h
    Source/DSP/Arpeggiator.h
    Source/DSP/Arpeggiator.cpp

    # Logic Group
    Source/Logic/BassSynthVoice.h
    Source/Logic/PolyVoiceManager.h
    Source/Logic/MonoVoiceManager.h
    Source/Logic/AdsrEnvelope.h
    Source/Logic/FormulaParser.h
    Source/Logic/FormulaGenerator.h
    Source/Logic/FactoryPresets.h
    Source/Logic/Lfo.h
    Source/Logic/Mseg.h
    Source/Logic/ScaleQuantizer.h

    # GUI Group (Granular 由来の ArcStyle / カラーテーマ / ドット表示)
    Source/GUI/ColorPalette.h
    Source/GUI/ArcDial.h
    Source/GUI/ArcDial.cpp
    Source/GUI/ValueKnob.h
    Source/GUI/KnobModMenu.h
    Source/GUI/GlowToggle.h
    Source/GUI/ModDestSelector.h
    Source/GUI/PanelBase.h
    Source/GUI/DotScope.h
    Source/GUI/DotScope.cpp
    Source/GUI/FilterCurve.h
    Source/GUI/DynVisual.h
    Source/GUI/FxPresets.h
    Source/GUI/Panels.h
    Source/GUI/Panels.cpp
    Source/GUI/ScaleSelector.h
    Source/GUI/ArpPanel.h
    Source/GUI/ArpPanel.cpp

    # UI Group (ブラウザ類)
    Source/UI/WavetableBrowser.h
    Source/UI/PresetBrowser.h
)

# 6. インクルードパス
target_include_directories(Wavetable PRIVATE
    Source
    Source/DSP
    Source/UI
    Source/GUI
    Source/Logic
    Source/Generated
)

# 7. JUCEモジュールのリンク
target_link_libraries(Wavetable PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_graphics
    juce::juce_core
    juce::juce_events
    WavetableFactoryTables
)

# 8. 埋め込みファクトリー・ウェーブテーブル（BassSynth と同一の13波形）
juce_add_binary_data(WavetableFactoryTables
    SOURCES
        Assets/Wavetables_Factory/Circle_VPS.wav
        Assets/Wavetables_Factory/Shaper_Wave6.wav
        Assets/Wavetables_Factory/Growl_We_Wow.wav
        Assets/Wavetables_Factory/Vocal_AhWoYeYo.wav
        Assets/Wavetables_Factory/Vocal_Ahhh_01.wav
        Assets/Wavetables_Factory/Vocal_Ayee_Ahh_02.wav
        Assets/Wavetables_Factory/Growl_11.wav
        Assets/Wavetables_Factory/Square_Saw_I.wav
        Assets/Wavetables_Factory/Dist_Tube.wav
        Assets/Wavetables_Factory/Digital_Bell_03.wav
        Assets/Wavetables_Factory/Electric_Guitar.wav
        Assets/Wavetables_Factory/Deep_Saw.wav
        Assets/Wavetables_Factory/Saw_Collection.wav
        Assets/Wavetables_Factory/ESW_Digital_Simple_Formant.wav
        Assets/Wavetables_Factory/ESW_Growl_Roar.wav
        Assets/Wavetables_Factory/FM_13.wav
        Assets/Wavetables_Factory/ESW_D_Saw.wav
        Assets/Wavetables_Factory/ESW_Real_Organ_01.wav
        Assets/Wavetables_Factory/ESW_FM_Advanced.wav
        Assets/Wavetables_Factory/Mechanic_Pluck.wav
)

juce_generate_juce_header(Wavetable)

if(MSVC)
    target_compile_options(WavetableFactoryTables PRIVATE /Od)
endif()

if(WIN32)
    target_compile_definitions(Wavetable PRIVATE JUCE_DIRECT2D=1)
endif()
