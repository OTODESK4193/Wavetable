// ==============================================================================
// Source/PluginProcessor.cpp
// ==============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Logic/ScaleQuantizer.h" // ★Ver2.0 (LIFT-X より完全移植)

WavetableAudioProcessor::WavetableAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
    apvts(*this, nullptr, "PARAMS", createParameterLayout())
{
    outputScopeData.fill(0.0f); tempScopeBuffer.fill(0.0f);

    // ★ Ver2.0 RT安全: ノートオン時の push_back で再確保が起きないよう先に確保しておく
    activeMidiNotes.reserve(128);
    arpNotesScratch.reserve(128);

    pOscOn = apvts.getRawParameterValue("osc_on"); pWave = apvts.getRawParameterValue("osc_wave"); pPos = apvts.getRawParameterValue("osc_pos");
    pOscLevel = apvts.getRawParameterValue("osc_level"); pOscPitch = apvts.getRawParameterValue("osc_pitch");
    pPDecayAmt = apvts.getRawParameterValue("osc_pdecay_amt"); pPDecayTime = apvts.getRawParameterValue("osc_pdecay_time");
    pFm = apvts.getRawParameterValue("osc_fm"); pFmWave = apvts.getRawParameterValue("osc_fm_wave");
    pMorphAMode = apvts.getRawParameterValue("osc_morph_a_mode"); pMorphAAmt = apvts.getRawParameterValue("osc_morph_a_amt"); pMorphAShift = apvts.getRawParameterValue("osc_morph_a_shift");
    pMorphBMode = apvts.getRawParameterValue("osc_morph_b_mode"); pMorphBAmt = apvts.getRawParameterValue("osc_morph_b_amt"); pMorphBShift = apvts.getRawParameterValue("osc_morph_b_shift");
    pMorphCMode = apvts.getRawParameterValue("osc_morph_c_mode"); pMorphCAmt = apvts.getRawParameterValue("osc_morph_c_amt"); pMorphCShift = apvts.getRawParameterValue("osc_morph_c_shift");
    pUni = apvts.getRawParameterValue("osc_uni"); pDetune = apvts.getRawParameterValue("osc_detune"); pWidth = apvts.getRawParameterValue("osc_width"); pDrift = apvts.getRawParameterValue("osc_drift");
    pDetuneMode = apvts.getRawParameterValue("osc_detune_mode");
    pSubOn = apvts.getRawParameterValue("sub_on"); pSubWave = apvts.getRawParameterValue("sub_wave"); pSubVol = apvts.getRawParameterValue("sub_vol"); pSubPitch = apvts.getRawParameterValue("sub_pitch");
    // ★ Ver2.3: ルーティング（8 段 x OSC/SUB）
    {
        static const char* kIds[8] = { "dst", "flt", "ott", "sth", "cho", "dly", "rev", "amp" };
        for (int i = 0; i < 8; ++i) {
            pRouteOsc[(size_t)i] = apvts.getRawParameterValue(juce::String("rt_") + kIds[i] + "_osc");
            pRouteSub[(size_t)i] = apvts.getRawParameterValue(juce::String("rt_") + kIds[i] + "_sub");
        }
    }

    pFltAType = apvts.getRawParameterValue("flt_a_type"); pFltACutoff = apvts.getRawParameterValue("flt_a_cutoff"); pFltAReso = apvts.getRawParameterValue("flt_a_res");
    pFltBType = apvts.getRawParameterValue("flt_b_type"); pFltBCutoff = apvts.getRawParameterValue("flt_b_cutoff"); pFltBReso = apvts.getRawParameterValue("flt_b_res");
    pFltAOn = apvts.getRawParameterValue("flt_a_on"); pFltBOn = apvts.getRawParameterValue("flt_b_on");
    pFltAFormant = apvts.getRawParameterValue("flt_a_formant"); pFltACombMix = apvts.getRawParameterValue("flt_a_combmix"); pFltASlope = apvts.getRawParameterValue("flt_a_slope");
    pFltBFormant = apvts.getRawParameterValue("flt_b_formant"); pFltBCombMix = apvts.getRawParameterValue("flt_b_combmix"); pFltBSlope = apvts.getRawParameterValue("flt_b_slope");
    pFltRouting = apvts.getRawParameterValue("flt_routing"); pFltMix = apvts.getRawParameterValue("flt_mix");
    pFltAEnvAmt = apvts.getRawParameterValue("flt_a_env_amt"); pFltBEnvAmt = apvts.getRawParameterValue("flt_b_env_amt");

    pDrive = apvts.getRawParameterValue("dist_drive"); pShpAmt = apvts.getRawParameterValue("shp_amt"); pShpRate = apvts.getRawParameterValue("shp_rate"); pShpBit = apvts.getRawParameterValue("shp_bit");
    pGain = apvts.getRawParameterValue("m_gain"); pGlide = apvts.getRawParameterValue("m_glide"); pLegato = apvts.getRawParameterValue("m_legato");
    pMasterPitch = apvts.getRawParameterValue("m_pitch"); // ★①マスターピッチ
    pPbUp = apvts.getRawParameterValue("m_pb_up");       // ★Upピッチベンドレンジ
    pPbDown = apvts.getRawParameterValue("m_pb_down");   // ★Downピッチベンドレンジ
    pVib = apvts.getRawParameterValue("m_vib"); // ★ビブラート深さ
    pScaleOn = apvts.getRawParameterValue("scale_on");
    pScaleKey = apvts.getRawParameterValue("scale_key");
    pScaleType = apvts.getRawParameterValue("scale_type");
    pVelSens = apvts.getRawParameterValue("m_velsens");   // ★Velocity感度
    pFmRatio = apvts.getRawParameterValue("osc_fm_ratio");
    pVelSmooth = apvts.getRawParameterValue("cfg_vel_smooth");
    pVelGateN = apvts.getRawParameterValue("cfg_velgate_n");
    pVelGateSmooth = apvts.getRawParameterValue("cfg_velgate_smooth");
    pTrigRanSmooth = apvts.getRawParameterValue("cfg_trigran_smooth");
    pOversampling = apvts.getRawParameterValue("oversampling");

    // ★④ FX パラメータ
    pChoOn = apvts.getRawParameterValue("fx_cho_on"); pChoMix = apvts.getRawParameterValue("fx_cho_mix"); pChoDepth = apvts.getRawParameterValue("fx_cho_depth"); pChoSpeed = apvts.getRawParameterValue("fx_cho_speed");
    pChoWidth = apvts.getRawParameterValue("fx_cho_width"); pChoTone = apvts.getRawParameterValue("fx_cho_tone");
    pDlyOn = apvts.getRawParameterValue("fx_dly_on"); pDlyTime = apvts.getRawParameterValue("fx_dly_time"); pDlyFb = apvts.getRawParameterValue("fx_dly_fb"); pDlyMix = apvts.getRawParameterValue("fx_dly_mix"); pDlyDamp = apvts.getRawParameterValue("fx_dly_damp"); pDlyPing = apvts.getRawParameterValue("fx_dly_pingpong");
    pDlyDuck = apvts.getRawParameterValue("fx_dly_duck"); pDlySync = apvts.getRawParameterValue("fx_dly_sync");
    pRevOn = apvts.getRawParameterValue("fx_rev_on"); pRevMix = apvts.getRawParameterValue("fx_rev_mix"); pRevSize = apvts.getRawParameterValue("fx_rev_size"); pRevWidth = apvts.getRawParameterValue("fx_rev_width"); pRevDecay = apvts.getRawParameterValue("fx_rev_decay");
    pRevDamp = apvts.getRawParameterValue("fx_rev_damp"); pRevPreDelay = apvts.getRawParameterValue("fx_rev_predelay");
    pAmpOn = apvts.getRawParameterValue("fx_amp_on"); pAmpType = apvts.getRawParameterValue("fx_amp_type");
    pAmpDrive = apvts.getRawParameterValue("fx_amp_drive"); pAmpMix = apvts.getRawParameterValue("fx_amp_mix");
    pAmpTone = apvts.getRawParameterValue("fx_amp_tone"); pAmpPresence = apvts.getRawParameterValue("fx_amp_presence");
    for (int s = 0; s < kNumFxSlots; ++s)
        pFxOrd[(size_t)s] = apvts.getRawParameterValue("fx_ord_" + juce::String(s));
    pAAtk = apvts.getRawParameterValue("a_atk"); pADec = apvts.getRawParameterValue("a_dec"); pASus = apvts.getRawParameterValue("a_sus"); pARel = apvts.getRawParameterValue("a_rel");
    pFAtkA = apvts.getRawParameterValue("f_a_atk"); pFDecA = apvts.getRawParameterValue("f_a_dec"); pFSusA = apvts.getRawParameterValue("f_a_sus"); pFRelA = apvts.getRawParameterValue("f_a_rel");
    pFAtkB = apvts.getRawParameterValue("f_b_atk"); pFDecB = apvts.getRawParameterValue("f_b_dec"); pFSusB = apvts.getRawParameterValue("f_b_sus"); pFRelB = apvts.getRawParameterValue("f_b_rel");

    pColorOn = apvts.getRawParameterValue("color_on"); pColorType = apvts.getRawParameterValue("color_type");
    pColorMix = apvts.getRawParameterValue("color_mix"); pColorIrVol = apvts.getRawParameterValue("color_ir_vol");
    pColorPreHp = apvts.getRawParameterValue("color_pre_hp"); pColorPostHp = apvts.getRawParameterValue("color_post_hp");
    pColorAtk = apvts.getRawParameterValue("color_atk"); pColorDec = apvts.getRawParameterValue("color_dec");
    pColorTilt = apvts.getRawParameterValue("color_tilt"); pColorSpread = apvts.getRawParameterValue("color_spread");
    pColorWater = apvts.getRawParameterValue("color_water"); pColorSizzle = apvts.getRawParameterValue("color_sizzle");
    pColorMetal = apvts.getRawParameterValue("color_metal"); pColorCleanUp = apvts.getRawParameterValue("color_clean_up");

    pOttDepth = apvts.getRawParameterValue("ott_depth"); pOttTime = apvts.getRawParameterValue("ott_time");
    pOttUp = apvts.getRawParameterValue("ott_up"); pOttDown = apvts.getRawParameterValue("ott_down"); pOttGain = apvts.getRawParameterValue("ott_gain");
    pOttOn = apvts.getRawParameterValue("ott_on");
    pSootheOn = apvts.getRawParameterValue("soothe_on");
    pOttGate = apvts.getRawParameterValue("ott_gate");
    pOttXLo = apvts.getRawParameterValue("ott_xlo"); pOttXHi = apvts.getRawParameterValue("ott_xhi");
    {
        const char* bandId[3] = { "lo", "mid", "hi" };
        for (int b = 0; b < 3; ++b) {
            pOttBandUp[(size_t)b]   = apvts.getRawParameterValue(juce::String("ott_up_") + bandId[b]);
            pOttBandDn[(size_t)b]   = apvts.getRawParameterValue(juce::String("ott_dn_") + bandId[b]);
            pOttBandGain[(size_t)b] = apvts.getRawParameterValue(juce::String("ott_g_") + bandId[b]);
        }
    }
    pSootheDepth = apvts.getRawParameterValue("soothe_depth");
    pSootheSelectivity = apvts.getRawParameterValue("soothe_sel"); pSootheSharpness = apvts.getRawParameterValue("soothe_shp"); pSootheFocus = apvts.getRawParameterValue("soothe_foc");

    pArpWave = apvts.getRawParameterValue("arp_wave"); pArpMode = apvts.getRawParameterValue("arp_mode");
    pArpSpeed = apvts.getRawParameterValue("arp_speed"); pArpPitch = apvts.getRawParameterValue("arp_pitch"); pArpLevel = apvts.getRawParameterValue("arp_level");
    pArpStrum = apvts.getRawParameterValue("arp_strum"); pArpFlourish = apvts.getRawParameterValue("arp_flourish");
    pArpCresc = apvts.getRawParameterValue("arp_cresc");
    pArpRange = apvts.getRawParameterValue("arp_range");
    pArpSync = apvts.getRawParameterValue("arp_sync"); pArpBeat = apvts.getRawParameterValue("arp_beat");

    pLimitOn = apvts.getRawParameterValue("limit_on");
    pLimitCeil = apvts.getRawParameterValue("limit_ceil");

    for (int i = 0; i < 3; ++i) {
        juce::String ms = "mod" + juce::String(i + 1) + "_";
        pModOn[i] = apvts.getRawParameterValue(ms + "on");
        pModAtk[i] = apvts.getRawParameterValue(ms + "atk"); pModDec[i] = apvts.getRawParameterValue(ms + "dec");
        pModSus[i] = apvts.getRawParameterValue(ms + "sus"); pModRel[i] = apvts.getRawParameterValue(ms + "rel");
        pModAmt[i] = apvts.getRawParameterValue(ms + "amt");
        pModSpeed[i] = apvts.getRawParameterValue(ms + "speed"); // ★ Ver2.2e

        juce::String ls = "lfo" + juce::String(i + 1) + "_";
        pLfoOn[i] = apvts.getRawParameterValue(ls + "on");
        pLfoWave[i] = apvts.getRawParameterValue(ls + "wave"); pLfoSync[i] = apvts.getRawParameterValue(ls + "sync");
        pLfoRate[i] = apvts.getRawParameterValue(ls + "rate"); pLfoBeat[i] = apvts.getRawParameterValue(ls + "beat");
        pLfoAmt[i] = apvts.getRawParameterValue(ls + "amt"); pLfoTrig[i] = apvts.getRawParameterValue(ls + "trig");
        pLfoSmooth[i] = apvts.getRawParameterValue(ls + "smooth"); // ★ Ver2.4
        pLfoDelay[i] = apvts.getRawParameterValue(ls + "delay");   // ★ Ver2.4
    }

    for (int i = 0; i < 2; ++i) {
        juce::String msegId = "mseg" + juce::String(i + 1) + "_";
        pMsegOn[i] = apvts.getRawParameterValue(msegId + "on");
        pMsegSync[i] = apvts.getRawParameterValue(msegId + "sync");
        pMsegRate[i] = apvts.getRawParameterValue(msegId + "rate");
        pMsegBeat[i] = apvts.getRawParameterValue(msegId + "beat");
        pMsegAmt[i] = apvts.getRawParameterValue(msegId + "amt");
        pMsegTrig[i] = apvts.getRawParameterValue(msegId + "trig");
        pMsegLoop[i] = apvts.getRawParameterValue(msegId + "loop"); // ★ Ver2.2b
        pMsegDelay[i] = apvts.getRawParameterValue(msegId + "delay"); // ★ Ver2.4
    }

    pMaxVoices = apvts.getRawParameterValue("max_voices");
    pColorTheme = apvts.getRawParameterValue("colorTheme");

    // ★ 新設: 最強アルペジエイター (Advanced Arpeggiator - ユニークID化で衝突根絶)
    pMainArpOn = apvts.getRawParameterValue("main_arp_on");
    pMainArpLatch = apvts.getRawParameterValue("main_arp_latch");
    pMainArpSync = apvts.getRawParameterValue("main_arp_sync");
    pMainArpPattern = apvts.getRawParameterValue("main_arp_pattern");
    pMainArpBeat = apvts.getRawParameterValue("main_arp_beat");
    pMainArpRateFree = apvts.getRawParameterValue("main_arp_rate_free");
    pMainArpGate = apvts.getRawParameterValue("main_arp_gate");
    pMainArpSwing = apvts.getRawParameterValue("main_arp_swing");
    pMainArpOctaves = apvts.getRawParameterValue("main_arp_octaves");
    pMainArpOffset = apvts.getRawParameterValue("main_arp_offset");
    pMainArpRepeat = apvts.getRawParameterValue("main_arp_repeat");
    pMainArpAccent = apvts.getRawParameterValue("main_arp_accent");
    pMainArpEuclidOn = apvts.getRawParameterValue("main_arp_euclid_on");
    pMainArpEuclidSteps = apvts.getRawParameterValue("main_arp_euclid_steps");
    pMainArpEuclidHits = apvts.getRawParameterValue("main_arp_euclid_hits");
    pMainArpEuclidOffset = apvts.getRawParameterValue("main_arp_euclid_offset");
    pMainArpEuclidSyncRnd = apvts.getRawParameterValue("main_arp_euclid_sync_rnd");
    pMainArpEuclidSyncRate = apvts.getRawParameterValue("main_arp_euclid_sync_rate");
    pMainArpHumanVel = apvts.getRawParameterValue("main_arp_human_vel");
    pMainArpHumanTime = apvts.getRawParameterValue("main_arp_human_time");
    pMainArpStepOn = apvts.getRawParameterValue("main_arp_step_on");
    pMainArpStepSyncRnd = apvts.getRawParameterValue("main_arp_step_sync_rnd");
    pMainArpStepSyncRate = apvts.getRawParameterValue("main_arp_step_sync_rate");
    pMainArpLoopStart = apvts.getRawParameterValue("main_arp_loop_start");
    pMainArpLoopEnd = apvts.getRawParameterValue("main_arp_loop_end");
    for (int i = 0; i < 16; ++i) {
        juce::String sIdx = juce::String(i);
        pMainArpStepVel[(size_t)i] = apvts.getRawParameterValue("main_arp_step_vel_" + sIdx);
        pMainArpStepGate[(size_t)i] = apvts.getRawParameterValue("main_arp_step_gate_" + sIdx);
        pMainArpStepAct[(size_t)i] = apvts.getRawParameterValue("main_arp_step_act_" + sIdx);
        pMainArpStepTie[(size_t)i] = apvts.getRawParameterValue("main_arp_step_tie_" + sIdx);
        pMainArpStepOct[(size_t)i] = apvts.getRawParameterValue("main_arp_step_oct_" + sIdx);
    }

    for (int i = 0; i < kNumMatrixSlots; ++i) {
        const juce::String si = juce::String(i);
        pMatrixSrc[i]  = apvts.getRawParameterValue("matrix_src_" + si);
        pMatrixDest[i] = apvts.getRawParameterValue("matrix_dest_" + si);
        pMatrixAmt[i]  = apvts.getRawParameterValue("matrix_amt_" + si);
        pMatrixBip[i]  = apvts.getRawParameterValue("matrix_bip_" + si);
    }

    VoiceParams vp;
    vp.pOscOn = pOscOn; vp.pWave = pWave; vp.pPos = pPos; vp.pOscLevel = pOscLevel; vp.pOscPitch = pOscPitch;
    vp.pPDecayAmt = pPDecayAmt; vp.pPDecayTime = pPDecayTime; vp.pFm = pFm; vp.pFmWave = pFmWave;
    vp.pMorphAMode = pMorphAMode; vp.pMorphAAmt = pMorphAAmt; vp.pMorphAShift = pMorphAShift;
    vp.pMorphBMode = pMorphBMode; vp.pMorphBAmt = pMorphBAmt; vp.pMorphBShift = pMorphBShift;
    vp.pMorphCMode = pMorphCMode; vp.pMorphCAmt = pMorphCAmt; vp.pMorphCShift = pMorphCShift;
    vp.pUni = pUni; vp.pDetune = pDetune; vp.pWidth = pWidth; vp.pDrift = pDrift;
    vp.pDetuneMode = pDetuneMode;
    vp.pSubOn = pSubOn; vp.pSubWave = pSubWave; vp.pSubVol = pSubVol; vp.pSubPitch = pSubPitch;
    // ★ Ver2.3: ボイス段（DIST / FILTER）のルーティング
    vp.pDstOsc = pRouteOsc[0]; vp.pDstSub = pRouteSub[0];
    vp.pFltOsc = pRouteOsc[1]; vp.pFltSub = pRouteSub[1];
    vp.pMasterPitch = pMasterPitch; // ★①マスターピッチ
    vp.pPitchBendSt = &pitchBendSemitones; // ★ピッチベンドセミトーン値
    vp.pVibDepth = pVib;            // ★ビブラート深さ
    vp.pModWheel = &modWheelNorm;   // ★Modulationホイール値
    vp.pScaleOn = pScaleOn; vp.pScaleKey = pScaleKey; vp.pScaleType = pScaleType;
    vp.pVelSens = pVelSens;         // ★Velocity感度
    vp.pFmRatio = pFmRatio; vp.pVelSmooth = pVelSmooth; vp.pVelGateN = pVelGateN; vp.pVelGateSmooth = pVelGateSmooth; vp.pTrigRanSmooth = pTrigRanSmooth;
    vp.pFltAType = pFltAType; vp.pFltACutoff = pFltACutoff; vp.pFltAReso = pFltAReso;
    vp.pFltBType = pFltBType; vp.pFltBCutoff = pFltBCutoff; vp.pFltBReso = pFltBReso;
    vp.pFltAOn = pFltAOn; vp.pFltBOn = pFltBOn;
    vp.pFltAFormant = pFltAFormant; vp.pFltACombMix = pFltACombMix; vp.pFltASlope = pFltASlope;
    vp.pFltBFormant = pFltBFormant; vp.pFltBCombMix = pFltBCombMix; vp.pFltBSlope = pFltBSlope;
    vp.pFltRouting = pFltRouting; vp.pFltMix = pFltMix; vp.pFltAEnvAmt = pFltAEnvAmt; vp.pFltBEnvAmt = pFltBEnvAmt;
    vp.pAAtk = pAAtk; vp.pADec = pADec; vp.pASus = pASus; vp.pARel = pARel;
    vp.pFAtkA = pFAtkA; vp.pFDecA = pFDecA; vp.pFSusA = pFSusA; vp.pFRelA = pFRelA;
    vp.pFAtkB = pFAtkB; vp.pFDecB = pFDecB; vp.pFSusB = pFSusB; vp.pFRelB = pFRelB;
    vp.pDrive = pDrive; vp.pShpAmt = pShpAmt; vp.pShpRate = pShpRate; vp.pShpBit = pShpBit;
    vp.pColorMix = pColorMix; vp.pGlide = pGlide;
    
    for (int i = 0; i < 3; ++i) {
        vp.pModOn[i] = pModOn[i]; vp.pModAtk[i] = pModAtk[i]; vp.pModDec[i] = pModDec[i];
        vp.pModSus[i] = pModSus[i]; vp.pModRel[i] = pModRel[i]; vp.pModAmt[i] = pModAmt[i];
        vp.pModSpeed[i] = pModSpeed[i]; // ★ Ver2.2e
        vp.pLfoOn[i] = pLfoOn[i]; vp.pLfoWave[i] = pLfoWave[i]; vp.pLfoSync[i] = pLfoSync[i];
        vp.pLfoRate[i] = pLfoRate[i]; vp.pLfoBeat[i] = pLfoBeat[i]; vp.pLfoAmt[i] = pLfoAmt[i];
        vp.pLfoTrig[i] = pLfoTrig[i];
        vp.pLfoSmooth[i] = pLfoSmooth[i]; vp.pLfoDelay[i] = pLfoDelay[i]; // ★ Ver2.4
    }
    for (int i = 0; i < 2; ++i) {
        vp.pMsegOn[i] = pMsegOn[i]; vp.pMsegSync[i] = pMsegSync[i]; vp.pMsegRate[i] = pMsegRate[i];
        vp.pMsegBeat[i] = pMsegBeat[i]; vp.pMsegAmt[i] = pMsegAmt[i]; vp.pMsegTrig[i] = pMsegTrig[i];
        vp.pMsegLoop[i] = pMsegLoop[i]; // ★ Ver2.2b
        vp.pMsegDelay[i] = pMsegDelay[i]; // ★ Ver2.4
    }
    for (int i = 0; i < kNumMatrixSlots; ++i) {
        vp.pMatrixSrc[i] = pMatrixSrc[i]; vp.pMatrixDest[i] = pMatrixDest[i];
        vp.pMatrixAmt[i] = pMatrixAmt[i]; vp.pMatrixBip[i] = pMatrixBip[i];
    }

    voiceManager.init(vp);
    // ★ Phase 4: GUI 専用 displayOscillator へ共有ロックフリースロットを配線
    displayOscillator.setSharedWavetableSlots(voiceManager.getMainWavetableSlot(),
                                              voiceManager.getPreviewWavetableSlot());
    commitMsegState(0, msegStates[0]);
    commitMsegState(1, msegStates[1]);
    voiceManager.updateMsegStates(msegStates[0], msegStates[1]);
    globalMsegs[0].pushNewState(msegStates[0]);
    globalMsegs[1].pushNewState(msegStates[1]);
    lastMsegGen = msegGeneration.load(std::memory_order_acquire);
    lastMsegHash = computeMsegHash(); // 互換保持

    // ★ Ver2.5 (F1): ウェーブテーブルの生成はオシレーターのコンストラクタから外したので、
    //   ここで【1 セットだけ】作って全ボイスで共有する。
    //   従来はボイス 32 個がそれぞれ 5.24MB を確保して 31 個ぶんを捨てていた
    //   （合計 168MB + 帯域制限 FFT 18,432 回 + スレッド 32 本）。
    voiceManager.loadFactoryWavetable(0);
    loadedWaveIdx.store(0); // ★ Ver2.6

    // グローバル設定からのフォルダ復元
    juce::PropertiesFile::Options options;
    options.applicationName = "Wavetable1.1.0";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    options.folderName = "OtodeskWavetable";
 
    juce::PropertiesFile propertiesFile(options);
    juce::String foldersStr = propertiesFile.getValue("UserFolders", "");
    if (foldersStr.isNotEmpty()) {
        userWavetableFolders.clear();
        userWavetableFolders.addTokens(foldersStr, "|", "");
    }
    juce::String favsStr = propertiesFile.getValue("FavoriteWavetables", "");
    if (favsStr.isNotEmpty()) {
        favoriteWavetables.clear();
        favoriteWavetables.addTokens(favsStr, "|", "");
    }
}

WavetableAudioProcessor::~WavetableAudioProcessor() {
    cancelPendingUpdate(); // ★ Ver2.5: 破棄中に handleAsyncUpdate が走らないようにする
}

juce::AudioProcessorValueTreeState::ParameterLayout WavetableAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterBool>("osc_on", "Osc On", true));
    params.push_back(std::make_unique<juce::AudioParameterInt>("osc_wave", "Waveform", -1, 13, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_level", "WT Level", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_pos", "Position", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_pitch", "WT Pitch", -24.0f, 24.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_pdecay_amt", "P.Decay", -24.0f, 24.0f, 0.0f));
    auto timeRange = juce::NormalisableRange<float>(1.0f, 2000.0f, 1.0f, 0.3f);
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_pdecay_time", "P.Time", timeRange, 100.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_fm", "FM Amt", 0.0f, 3.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterInt>("osc_fm_wave", "FM Wave", 0, 3, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_fm_ratio", "FM Ratio", 0.5f, 8.0f, 1.0f)); // ★FM比率(位相同期)

    // ★Config (新ソースのスムーズ/閾値)
    params.push_back(std::make_unique<juce::AudioParameterFloat>("cfg_vel_smooth", "Vel Smooth", 0.0f, 1.0f, 0.2f));
    params.push_back(std::make_unique<juce::AudioParameterInt>("cfg_velgate_n", "Vel>n Threshold", 1, 127, 120));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("cfg_velgate_smooth", "Vel>n Smooth", 0.0f, 1.0f, 0.2f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("cfg_trigran_smooth", "Trig.Ran Smooth", 0.0f, 1.0f, 0.2f));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("oversampling", "Oversampling", juce::StringArray{ "1x (Off)", "2x", "4x" }, 0));
    // ★ Ver2.0: 極性(Uni/Bip)は MATRIX のレーン毎設定へ移動したため、ソース側の極性パラメータは廃止
    // ★ Ver2.2: Morph モードを 14..18 (Odd/Even / Ring Lock / Harm Shift / Spec Gate / Spec Mirror) へ拡張
    params.push_back(std::make_unique<juce::AudioParameterInt>("osc_morph_a_mode", "Morph A", 0, 18, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_morph_a_amt", "Amount A", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_morph_a_shift", "Shift A", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterInt>("osc_morph_b_mode", "Morph B", 0, 18, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_morph_b_amt", "Amount B", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_morph_b_shift", "Shift B", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterInt>("osc_morph_c_mode", "Morph C", 0, 18, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_morph_c_amt", "Amount C", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_morph_c_shift", "Shift C", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterInt>("osc_uni", "Unison", 1, 12, 1));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_detune", "Detune", 0.0f, 1.0f, 0.2f));
    // ★ Ver2.0: SPECTRA8 ExcitationEngine 由来のデチューン分散モード
    params.push_back(std::make_unique<juce::AudioParameterInt>("osc_detune_mode", "Detune Mode", 0, 4, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_width", "Width", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("osc_drift", "Drift", 0.0f, 1.0f, 0.1f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("sub_on", "Sub On", true));
    params.push_back(std::make_unique<juce::AudioParameterInt>("sub_wave", "Sub Wave", 0, 3, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("sub_vol", "Sub Vol", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("sub_pitch", "Sub Pitch", -24.0f, 0.0f, -12.0f));
    // ★ Ver2.0: ON にするとサブはフィルター / COLOR / OTT / Soothe / FX をすべて迂回し、
    //   マスターゲイン直前で合流する。低域にリバーブやディレイを掛けたくないとき用。
    // ==========================================================================
    // ★ Ver2.3: ルーティングを「エフェクト毎に OSC / SUB へ送るか」へ全面変更
    //
    //   これまでの経緯:
    //     Ver2.0  SUB に "NO FX" を 1 個だけ用意（全部まとめて迂回するか否か）
    //     Ver2.2e SUB 側に個別バイパスを追加。ただし本線の ON に従属していて
    //             「OSC は AMP 無し / SUB だけ AMP」が作れなかった
    //     Ver2.2f 本線から切り離したら、今度は「カードは OFF なのに音は鳴る」
    //             という分かりにくい状態になった（ON の意味が壊れた）
    //
    //   Ver2.3 の考え方はシンプルに 2 階建て:
    //     1) そのエフェクトを動かすか  = 従来の ON / OFF（FX / DYN タブのカード）
    //     2) どのバスへ掛けるか        = OSC / SUB の 2 スイッチ（本パラメータ）
    //   ON が OFF なら、どちらのバスにも一切掛からない。カードの表示と音が必ず一致する。
    //
    //   これを成立させるため、SUB は常に独立したバスとして扱う（"NO FX" は廃止）。
    //   既定値は「OSC = 掛かる / SUB = 掛からない」で、従来の既定と同じ音になる。
    //   ただし DIST/SHAPER だけは Ver2.2c で SUB にも掛ける仕様にしたので両方 true。
    // ==========================================================================
    {
        struct RouteDef { const char* id; const char* nm; bool osc; bool sub; };
        static const RouteDef kRoutes[] = {
            { "dst", "Dist",   true, true  }, // DIST / SHAPER
            { "flt", "Filter", true, false }, // FILTER A/B
            { "ott", "OTT",    true, false },
            { "sth", "Soothe", true, false },
            { "cho", "Chorus", true, false },
            { "dly", "Delay",  true, false },
            { "rev", "Reverb", true, false },
            { "amp", "Amp",    true, false }
        };
        for (const auto& r : kRoutes)
        {
            params.push_back(std::make_unique<juce::AudioParameterBool>(
                juce::String("rt_") + r.id + "_osc", juce::String(r.nm) + " to Osc", r.osc));
            params.push_back(std::make_unique<juce::AudioParameterBool>(
                juce::String("rt_") + r.id + "_sub", juce::String(r.nm) + " to Sub", r.sub));
        }
    }
    params.push_back(std::make_unique<juce::AudioParameterFloat>("dist_drive", "Drive", 1.0f, 10.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("shp_amt", "Sine Shaper", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("shp_bit", "Bit Depth", 1.0f, 24.0f, 24.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("shp_rate", "DS Rate", 1.0f, 20.0f, 1.0f));
    // ★ Type: 0=LPF 1=HPF 2=BPF 3=Notch 4=Comb 5=Analog LPF 6=Vowel 7=Comb+ 8=Phaser 9=DiodeAcid 10=Sample&Hold 11=DriveSVF
    // ★ V1.1.3: Cutoff を真の対数スケーリング (20Hz * 1000^p) に変更。
    //   200Hz〜4000Hz の最もオイシイ帯域がノブ中央の広い範囲（約33%〜77%）にオクターブ等間隔で広がり、
    //   FilterCurve 横軸・モッドリング表示とも 1:1 で一致する（既存プリセットの Hz 値とも完全互換）。
    auto makeLogCutoffRange = []()
    {
        constexpr float minHz = 20.0f;
        constexpr float maxHz = 20000.0f;
        constexpr float ratio = maxHz / minHz; // 1000.0f
        const float invLogRatio = 1.0f / std::log(ratio);
        return juce::NormalisableRange<float>(
            minHz, maxHz,
            [](float /*start*/, float /*end*/, float proportion) noexcept -> float {
                const float p = juce::jlimit(0.0f, 1.0f, proportion);
                return minHz * std::pow(ratio, p);
            },
            [invLogRatio](float /*start*/, float /*end*/, float value) noexcept -> float {
                const float v = juce::jlimit(minHz, maxHz, value);
                return juce::jlimit(0.0f, 1.0f, std::log(v / minHz) * invLogRatio);
            },
            [](float start, float end, float value) noexcept -> float {
                return juce::jlimit(start, end, value);
            }
        );
    };
    const auto cutoffRange = makeLogCutoffRange();

    params.push_back(std::make_unique<juce::AudioParameterBool>("flt_a_on", "Flt A On", true));
    params.push_back(std::make_unique<juce::AudioParameterBool>("flt_b_on", "Flt B On", true));
    params.push_back(std::make_unique<juce::AudioParameterInt>("flt_a_type", "Flt A Type", 0, 11, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_a_cutoff", "Flt A Cutoff", cutoffRange, 20000.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_a_res", "Flt A Reso", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_a_formant", "Flt A Vowel", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_a_combmix", "Flt A Comb Mix", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("flt_a_slope", "Flt A 24dB", false));
    params.push_back(std::make_unique<juce::AudioParameterInt>("flt_b_type", "Flt B Type", 0, 11, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_b_cutoff", "Flt B Cutoff", cutoffRange, 20000.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_b_res", "Flt B Reso", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_b_formant", "Flt B Vowel", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_b_combmix", "Flt B Comb Mix", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("flt_b_slope", "Flt B 24dB", false));
    params.push_back(std::make_unique<juce::AudioParameterInt>("flt_routing", "Routing", 0, 1, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_mix", "Flt Mix", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_a_env_amt", "FltA Env Amt", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flt_b_env_amt", "FltB Env Amt", 0.0f, 1.0f, 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>("m_gain", "Gain", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("limit_on", "Limiter On", true));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("limit_ceil", "Ceiling", -24.0f, 0.0f, -1.0f));

    auto glideRange = juce::NormalisableRange<float>(0.0f, 1000.0f, 1.0f, 0.3f);
    params.push_back(std::make_unique<juce::AudioParameterFloat>("m_glide", "Glide", glideRange, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("m_legato", "Legato", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("m_pb_up",   "PB Range Up",   -36.0f, 36.0f, 12.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("m_pb_down", "PB Range Down", -36.0f, 36.0f, -12.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("m_vib", "Vibrato Depth", 0.0f, 2.0f, 0.5f));
    // ★ Ver2.0: レンジを ±24 半音へ拡張
    params.push_back(std::make_unique<juce::AudioParameterFloat>("m_pitch", "Master Pitch", -24.0f, 24.0f, 0.0f));

    // ★ Ver2.0: Master Pitch のスケール量子化 (LIFT-X の ScaleQuantizer を完全移植)
    params.push_back(std::make_unique<juce::AudioParameterBool>("scale_on", "Scale Quantize", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("scale_key", "Scale Key",
        juce::StringArray{ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    {
        juce::StringArray scaleNames;
        for (const auto& s : ScaleQuantizer::getScales()) scaleNames.add(s.name);
        params.push_back(std::make_unique<juce::AudioParameterChoice>("scale_type", "Scale Type",
            scaleNames, 2)); // デフォルト = Natural Minor
    }
    params.push_back(std::make_unique<juce::AudioParameterFloat>("m_velsens", "Vel Sens", 0.0f, 1.0f, 0.5f)); // ★Velocity感度

    // ★④ FX (Chorus / Delay / Reverb / Amp) ※デフォルトは全てOFF/Mix0で既存プリセットに影響しない
    params.push_back(std::make_unique<juce::AudioParameterBool>("fx_cho_on", "Chorus On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_cho_mix", "Chorus Mix", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_cho_depth", "Chorus Depth", 0.0f, 1.0f, 0.3f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_cho_speed", "Chorus Speed", 0.05f, 8.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_cho_width", "Chorus Width", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_cho_tone", "Chorus Tone", 0.0f, 1.0f, 0.5f));

    auto dlyTimeRange = juce::NormalisableRange<float>(0.01f, 2.0f, 0.0001f, 0.4f);
    params.push_back(std::make_unique<juce::AudioParameterBool>("fx_dly_on", "Delay On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_dly_time", "Delay Time", dlyTimeRange, 0.3f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_dly_fb", "Delay Feedback", 0.0f, 0.95f, 0.35f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_dly_mix", "Delay Mix", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_dly_damp", "Delay Damping", 0.0f, 1.0f, 0.3f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("fx_dly_pingpong", "Delay PingPong", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_dly_duck", "Delay Ducking", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterInt>("fx_dly_sync", "Delay Sync", 0, 10, 0));

    params.push_back(std::make_unique<juce::AudioParameterBool>("fx_rev_on", "Reverb On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_rev_mix", "Reverb Mix", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_rev_size", "Reverb Size", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_rev_width", "Reverb Width", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_rev_decay", "Reverb Decay", 0.0f, 1.0f, 0.4f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_rev_damp", "Reverb Damp", 0.0f, 1.0f, 0.3f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_rev_predelay", "Reverb PreDelay", 0.0f, 0.20f, 0.01f));

    // ★ Ver2.0 AMP (LiquidDream 由来のキャビネットシミュレーション)
    params.push_back(std::make_unique<juce::AudioParameterBool>("fx_amp_on", "Amp On", false));
    params.push_back(std::make_unique<juce::AudioParameterInt>("fx_amp_type", "Amp Type", 1, 3, 1)); // 1=Stack 2=Modern 3=Vintage
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_amp_drive", "Amp Drive", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_amp_mix", "Amp Mix", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_amp_tone", "Amp Tone", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fx_amp_presence", "Amp Presence", 0.0f, 1.0f, 0.5f));

    // ★ FXチェーン順（0=Chorus,1=Delay,2=Reverb,3=Amp）。カードの▲▼で入れ替え、プリセットにも保存。
    params.push_back(std::make_unique<juce::AudioParameterInt>("fx_ord_0", "FX Slot 1", 0, 3, 0));
    params.push_back(std::make_unique<juce::AudioParameterInt>("fx_ord_1", "FX Slot 2", 0, 3, 1));
    params.push_back(std::make_unique<juce::AudioParameterInt>("fx_ord_2", "FX Slot 3", 0, 3, 2));
    params.push_back(std::make_unique<juce::AudioParameterInt>("fx_ord_3", "FX Slot 4", 0, 3, 3));

    auto attRange = juce::NormalisableRange<float>(0.001f, 5.0f, 0.001f, 0.3f);
    params.push_back(std::make_unique<juce::AudioParameterFloat>("a_atk", "Amp Atk", attRange, 0.01f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("a_dec", "Amp Dec", attRange, 0.2f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("a_sus", "Amp Sus", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("a_rel", "Amp Rel", attRange, 0.3f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("f_a_atk", "Flt A Atk", attRange, 0.01f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("f_a_dec", "Flt A Dec", attRange, 0.2f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("f_a_sus", "Flt A Sus", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("f_a_rel", "Flt A Rel", attRange, 0.3f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("f_b_atk", "Flt B Atk", attRange, 0.01f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("f_b_dec", "Flt B Dec", attRange, 0.2f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("f_b_sus", "Flt B Sus", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("f_b_rel", "Flt B Rel", attRange, 0.3f));

    params.push_back(std::make_unique<juce::AudioParameterBool>("color_on", "Color On", false));
    // ★ Ver2.0 & Ver2.7: 0..20 (Colors 物理音響モデル 21種)
    params.push_back(std::make_unique<juce::AudioParameterInt>("color_type", "IR Type", 0, 20, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_tilt", "IR Tilt", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_spread", "IR Spread", 0.0f, 2.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_water", "IR Water", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_sizzle", "IR Sizzle", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_metal", "IR Metal", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_clean_up", "IR Clean Up", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_mix", "Color Mix", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_ir_vol", "IR Vol", -24.0f, 24.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_pre_hp", "Pre HPF", 20.0f, 2000.0f, 150.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_post_hp", "Post HPF", 20.0f, 2000.0f, 150.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_atk", "IR Attack", 2.0f, 100.0f, 5.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("color_dec", "IR Decay", 10.0f, 500.0f, 100.0f));

    // ★ Ver2.0: NextGenKick2 相当の 3 バンド OTT へ刷新
    //   COLOR とは独立して動作する（COLOR OFF でも使える）
    params.push_back(std::make_unique<juce::AudioParameterBool>("ott_on", "OTT On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("ott_depth", "OTT Depth", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("ott_time", "OTT Time", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("ott_up", "OTT Upward", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("ott_down", "OTT Downward", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("ott_gain", "OTT Out Gain", -12.0f, 24.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("ott_gate", "OTT Gate Floor", -70.0f, -20.0f, -45.0f));

    auto xLoRange = juce::NormalisableRange<float>(40.0f, 1000.0f, 1.0f, 0.4f);
    auto xHiRange = juce::NormalisableRange<float>(1000.0f, 15000.0f, 1.0f, 0.4f);
    params.push_back(std::make_unique<juce::AudioParameterFloat>("ott_xlo", "OTT X-Over Lo", xLoRange, 140.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("ott_xhi", "OTT X-Over Hi", xHiRange, 3800.0f));

    const char* bandId[3] = { "lo", "mid", "hi" };
    const char* bandNm[3] = { "Low", "Mid", "High" };
    const float defUp[3]  = { 0.60f, 0.40f, 0.15f };
    const float defDn[3]  = { 0.75f, 0.70f, 0.60f };
    for (int b = 0; b < 3; ++b) {
        params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::String("ott_up_") + bandId[b],
            juce::String("OTT ") + bandNm[b] + " Up", 0.0f, 1.0f, defUp[b]));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::String("ott_dn_") + bandId[b],
            juce::String("OTT ") + bandNm[b] + " Down", 0.0f, 1.0f, defDn[b]));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::String("ott_g_") + bandId[b],
            juce::String("OTT ") + bandNm[b] + " Gain", -24.0f, 24.0f, 0.0f));
    }

    // ★ Ver2.0: Soothe を実装（従来はパラメータのみで DSP 未実装だった）
    params.push_back(std::make_unique<juce::AudioParameterBool>("soothe_on", "Soothe On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("soothe_depth", "Soothe Depth", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("soothe_sel", "Soothe Selectivity", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("soothe_shp", "Soothe Sharpness", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("soothe_foc", "Soothe Focus", -1.0f, 1.0f, 0.0f));

    auto speedRange = juce::NormalisableRange<float>(1.0f, 100.0f, 0.1f, 0.3f);
    params.push_back(std::make_unique<juce::AudioParameterInt>("arp_wave", "Arp Wave", 0, 4, 2));
    // ★ Ver2.7: 0..9 (Up, Down, UpDown, Random, Spiral, Converge, Diverge, RandomWalk, Strum, Flourish)
    params.push_back(std::make_unique<juce::AudioParameterInt>("arp_mode", "Arp Mode", 0, 9, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("arp_speed", "Arp Speed", speedRange, 20.0f));
    params.push_back(std::make_unique<juce::AudioParameterInt>("arp_pitch", "Arp Pitch", 0, 6, 4));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("arp_level", "Arp Level", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("arp_strum", "Arp Strum", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("arp_flourish", "Arp Flourish", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("arp_cresc", "Arp Crescendo", -1.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("arp_range", "Arp Dynamic Range", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("arp_sync", "Arp Tempo Sync", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("arp_beat", "Arp Beat",
        juce::StringArray{ "1/32", "1/16T", "1/16", "1/16D", "1/8", "1/8D", "1/4", "1/2", "1/1" }, 2));

    for (int i = 1; i <= 3; ++i) {
        juce::String pfx = "mod" + juce::String(i) + "_";
        juce::String nm = "Mod" + juce::String(i) + " ";
        params.push_back(std::make_unique<juce::AudioParameterBool>(pfx + "on", nm + "On", true));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "atk", nm + "Atk", attRange, 0.01f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "dec", nm + "Dec", attRange, 0.2f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "sus", nm + "Sus", 0.0f, 1.0f, 0.5f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "rel", nm + "Rel", attRange, 0.3f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "amt", nm + "Amt", 0.0f, 1.0f, 1.0f));
        // ★ Ver2.2e: SPEED。A / D / R の時間をまとめて割る倍率（大きいほど速い）。
        //   対数レンジなので、どこを回しても 1 目盛りあたりの倍率が一定になる。
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "speed", nm + "Speed",
            juce::NormalisableRange<float>(0.25f, 8.0f,
                [](float lo, float hi, float v) { return lo * std::pow(hi / lo, v); },
                [](float lo, float hi, float x) { return std::log(juce::jmax(lo, x) / lo) / std::log(hi / lo); },
                [](float lo, float hi, float x) { return juce::jlimit(lo, hi, x); }),
            1.0f));
    }

    // ==========================================================================
    // ★ Ver2.2: LFO / MSEG の Rate を「完全な対数」レンジへ変更
    //
    //   旧: NormalisableRange(0.01, 50, 0.01, skew 0.3)
    //     ノブ位置に対する各ディケードの占有率が
    //       0.01-0.1Hz : 15.0%   0.1-1Hz : 15.8%   1-10Hz : 30.9%   10-50Hz : 38.3%
    //     と大きく偏っていて、低速側が窮屈・高速側が間延びしていた。
    //     さらにステップ 0.01Hz のせいで最低速側は 0.01Hz(周期100秒) の次が
    //     0.02Hz(周期50秒) と、周期が一気に半分に飛んでいた。
    //
    //   新: freq = start * (end/start)^v  の完全対数マッピング。
    //     どこを回しても「1 オクターブあたりのノブ移動量」が一定になる。
    //       0.01-0.1Hz : 27.0%   0.1-1Hz : 27.0%   1-10Hz : 27.0%   10-50Hz : 18.9%
    //     ステップも 0（連続）にして低速側の分解能を確保した。
    //
    //   ※ プリセット XML には実値(Hz)が保存されるため、既存プリセットの
    //      レートは変わらない。ホストのオートメーション曲線（正規化値）だけは
    //      対応位置が変わる点に注意。
    // ==========================================================================
    auto lfoHzRange = juce::NormalisableRange<float>(
        0.01f, 50.0f,
        [](float lo, float hi, float v) { return lo * std::pow(hi / lo, v); },
        [](float lo, float hi, float x) { return std::log(juce::jmax(lo, x) / lo) / std::log(hi / lo); },
        [](float lo, float hi, float x) { return juce::jlimit(lo, hi, x); });
    for (int i = 1; i <= 3; ++i) {
        juce::String pfx = "lfo" + juce::String(i) + "_";
        juce::String nm = "LFO" + juce::String(i) + " ";
        params.push_back(std::make_unique<juce::AudioParameterBool>(pfx + "on", nm + "On", true));
        params.push_back(std::make_unique<juce::AudioParameterInt>(pfx + "wave", nm + "Wave", 0, 4, 0));
        params.push_back(std::make_unique<juce::AudioParameterBool>(pfx + "sync", nm + "Sync", false));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "rate", nm + "Rate", lfoHzRange, 1.0f));
        // ★ Ver2.2b: 9..12 = 2/1 / 4/1 / 8/1 / 16/1 を追加（0..8 は据え置き＝プリセット互換）
        params.push_back(std::make_unique<juce::AudioParameterInt>(pfx + "beat", nm + "Beat", 0, 12, 2));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "amt", nm + "Amt", 0.0f, 1.0f, 1.0f));
        params.push_back(std::make_unique<juce::AudioParameterInt>(pfx + "trig", nm + "Trig", 0, 2, 0));

        // ★ Ver2.4: SMOOTH（出力のなめらかさ＝1ポールLPFの時定数）と
        //   DELAY（ノートオンから実際に掛かり始めるまでの時間）を追加。
        //   どちらも 0 のときは従来通りの挙動（変化なし）になる。
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "smooth", nm + "Smooth", 0.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "delay",
            juce::String("LFO") + juce::String(i) + " Delay",
            juce::NormalisableRange<float>(0.0f, 5.0f, 0.001f, 0.4f), 0.0f));
    }

    for (int i = 1; i <= 2; ++i) {
        juce::String pfx = "mseg" + juce::String(i) + "_";
        juce::String nm = "MSEG" + juce::String(i) + " ";
        params.push_back(std::make_unique<juce::AudioParameterBool>(pfx + "on", nm + "On", true));
        params.push_back(std::make_unique<juce::AudioParameterBool>(pfx + "sync", nm + "Sync", false));
        // ★ Ver2.2b: LOOP。ON で LFO と同じく周回し続ける（既定 ON = 従来の Free/Retrig と同じ挙動）
        params.push_back(std::make_unique<juce::AudioParameterBool>(pfx + "loop", nm + "Loop", true));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "rate", nm + "Rate", lfoHzRange, 1.0f));
        // ★ Ver2.2b: 9..12 = 2/1 / 4/1 / 8/1 / 16/1 を追加（0..8 は据え置き＝プリセット互換）
        params.push_back(std::make_unique<juce::AudioParameterInt>(pfx + "beat", nm + "Beat", 0, 12, 2));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "amt", nm + "Amt", 0.0f, 1.0f, 1.0f));
        params.push_back(std::make_unique<juce::AudioParameterInt>(pfx + "trig", nm + "Trig", 0, 2, 0));
        // ★ Ver2.4: DELAY（ノートオンから掛かり始めるまでの時間）
        params.push_back(std::make_unique<juce::AudioParameterFloat>(pfx + "delay",
            juce::String("MSEG") + juce::String(i) + " Delay",
            juce::NormalisableRange<float>(0.0f, 5.0f, 0.001f, 0.4f), 0.0f));
    }

    // ★ Ver2.0: 18 レーンへ拡張。極性(Uni/Bip)はレーン毎に独立。
    for (int i = 0; i < kNumMatrixSlots; ++i) {
        juce::String sIdx = juce::String(i);
        juce::String nm = "Slot " + juce::String(i + 1) + " ";
        params.push_back(std::make_unique<juce::AudioParameterInt>("matrix_src_" + sIdx, nm + "Src", 0, 11, 0));
        params.push_back(std::make_unique<juce::AudioParameterInt>("matrix_dest_" + sIdx, nm + "Dest", 0, 65, 0));
        params.push_back(std::make_unique<juce::AudioParameterFloat>("matrix_amt_" + sIdx, nm + "Amt", -1.0f, 1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterBool>("matrix_bip_" + sIdx, nm + "Bipolar", false));
    }

    params.push_back(std::make_unique<juce::AudioParameterInt>("max_voices", "Max Voices", 1, 24, 12));

    // ★ 表示専用: カラーテーマ（オーディオ処理には一切関与しない）
    params.push_back(std::make_unique<juce::AudioParameterInt>("colorTheme", "Color Theme", 0, 10, 0));

    // ==========================================================================
    // ★ 新設: 最強アルペジエイター (Advanced Arpeggiator)
    // ==========================================================================
    params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_on", "Main Arp On", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_latch", "Main Arp Latch", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_sync", "Main Arp Sync", true));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_pattern", "Main Arp Pattern", 0, 24, 0));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_beat", "Main Arp Beat", 0, 12, 9)); // 1/16 (確実なインデックス9)
    params.push_back(std::make_unique<juce::AudioParameterFloat>("main_arp_rate_free", "Main Arp Rate Free", 1.0f, 30.0f, 8.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("main_arp_gate", "Main Arp Gate", 0.1f, 1.0f, 0.8f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("main_arp_swing", "Main Arp Swing", 0.0f, 0.75f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_octaves", "Main Arp Octaves", 1, 4, 1));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_offset", "Main Arp Offset", -12, 12, 0));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_repeat", "Main Arp Repeat", 1, 4, 1));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("main_arp_accent", "Main Arp Accent", -1.0f, 1.0f, 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_euclid_on", "Main Arp Euclid On", false));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_euclid_steps", "Main Arp Euclid Steps", 1, 32, 16));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_euclid_hits", "Main Arp Euclid Hits", 1, 32, 4));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_euclid_offset", "Main Arp Euclid Offset", 0, 31, 0));
    params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_euclid_sync_rnd", "Main Arp Euclid Sync Rnd", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("main_arp_euclid_sync_rate", "Main Arp Euclid Sync Rate",
        juce::StringArray { "1/4", "1/2", "1/1", "2/1", "4/1", "8/1" }, 2));

    params.push_back(std::make_unique<juce::AudioParameterFloat>("main_arp_human_vel", "Main Arp Human Vel", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("main_arp_human_time", "Main Arp Human Time", 0.0f, 1.0f, 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_step_on", "Main Arp Step On", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_step_sync_rnd", "Main Arp Step Sync Rnd", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("main_arp_step_sync_rate", "Main Arp Step Sync Rate",
        juce::StringArray { "1/4", "1/2", "1/1", "2/1", "4/1", "8/1" }, 2));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_loop_start", "Main Arp Loop Start", 1, 16, 1));
    params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_loop_end", "Main Arp Loop End", 1, 16, 16));
    for (int i = 0; i < 16; ++i) {
        juce::String sIdx = juce::String(i);
        params.push_back(std::make_unique<juce::AudioParameterFloat>("main_arp_step_vel_" + sIdx, "Main Arp Step " + sIdx + " Vel", 0.0f, 1.0f, 1.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>("main_arp_step_gate_" + sIdx, "Main Arp Step " + sIdx + " Gate", 0.0f, 1.0f, 0.8f));
        params.push_back(std::make_unique<juce::AudioParameterInt>("main_arp_step_oct_" + sIdx, "Main Arp Step " + sIdx + " Oct", -2, 2, 0));
        params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_step_act_" + sIdx, "Main Arp Step " + sIdx + " Act", true));
        params.push_back(std::make_unique<juce::AudioParameterBool>("main_arp_step_tie_" + sIdx, "Main Arp Step " + sIdx + " Tie", false));
    }

    return { params.begin(), params.end() };
}

void WavetableAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml != nullptr) {
        // ★ Ver2.0: カラーテーマは「見た目の好み」であってプリセットの一部ではないため、
        //   保存対象から除外する。プリセットを切り替えてもテーマが変わらない。
        for (auto* child : xml->getChildIterator()) {
            if (child->hasTagName("PARAM") && child->getStringAttribute("id") == "colorTheme") {
                xml->removeChildElement(child, true);
                break;
            }
        }

        xml->setAttribute("CustomWavePath", currentCustomWavetablePath);
        xml->setAttribute("ColorChord", serializeChord(colorEngine.getLearnedNotes()));
        xml->setAttribute("mseg0_data", serializeMsegState(msegStates[0]));
        xml->setAttribute("mseg1_data", serializeMsegState(msegStates[1]));

        xml->setAttribute("editorWidth", savedEditorWidth);
        xml->setAttribute("editorHeight", savedEditorHeight);

        // ★ 変更：プリセットの「名前」を保存する
        xml->setAttribute("SelectedPresetName", lastSelectedPresetName);

        copyXmlToBinary(*xml, destData);
    }
}

void WavetableAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState;
    if (sizeInBytes > 5 && (std::strncmp((const char*)data, "<?xml", 5) == 0 || std::strncmp((const char*)data, "<PARAMS", 7) == 0)) {
        xmlState = juce::XmlDocument::parse(juce::String::createStringFromData(data, sizeInBytes));
    } else {
        xmlState = std::unique_ptr<juce::XmlElement>(getXmlFromBinary(data, sizeInBytes));
    }

    if (xmlState != nullptr) {
        if (xmlState->hasTagName(apvts.state.getType())) {
            // ★ Ver2.0: カラーテーマはプリセットに含めない。
            //   古いプリセットに残っていても無視し、現在の見た目を維持する。
            const float keepTheme = pColorTheme != nullptr ? pColorTheme->load() : 0.0f;

            apvts.replaceState(juce::ValueTree::fromXml(*xmlState));

            if (auto* themeParam = apvts.getParameter("colorTheme")) {
                const auto& r = themeParam->getNormalisableRange();
                themeParam->setValueNotifyingHost(r.convertTo0to1(keepTheme));
            }
        }

        juce::String customPath = xmlState->getStringAttribute("CustomWavePath", "");
        if (customPath.isNotEmpty()) {
            // ==================================================================
            // ★ Ver2.6 バグ修正: カスタム波形を使うプリセットは osc_wave を -1 に正規化する
            //
            //   ウェーブテーブル・ブラウザでカスタム波形を選んでも osc_wave は
            //   変わらない仕様のため、古いプリセットには「最後に選んだファクトリー
            //   番号」が残っている。そのまま再生すると processBlock が
            //   「osc_wave が変わった」と誤認してファクトリー波形を読み込み、
            //   せっかく復元したカスタム波形を壊してしまう。
            //   ここで -1（＝カスタム使用中）へ揃えておけば、新旧どちらの
            //   プリセットでも正しく復元される。
            // ==================================================================
            bool ok = false;
            if (customPath.startsWith("embedded://")) {
                loadEmbeddedWavetable(customPath.substring(11));
                ok = true;
            } else {
                juce::String fn = juce::File(customPath).getFileName();
                if (fn.containsIgnoreCase("Simple Formant"))    { loadEmbeddedWavetable("ESW_Digital_Simple_Formant.wav"); ok = true; }
                else if (fn.containsIgnoreCase("Roar"))         { loadEmbeddedWavetable("ESW_Growl_Roar.wav"); ok = true; }
                else if (fn.containsIgnoreCase("FM 13"))        { loadEmbeddedWavetable("FM_13.wav"); ok = true; }
                else if (fn.containsIgnoreCase("D Saw"))        { loadEmbeddedWavetable("ESW_D_Saw.wav"); ok = true; }
                else if (fn.containsIgnoreCase("Organ 01"))     { loadEmbeddedWavetable("ESW_Real_Organ_01.wav"); ok = true; }
                else if (fn.containsIgnoreCase("Deep_Saw"))     { loadEmbeddedWavetable("Deep_Saw.wav"); ok = true; }
                else if (fn.containsIgnoreCase("Digital_Bell")) { loadEmbeddedWavetable("Digital_Bell_03.wav"); ok = true; }
                else if (fn.containsIgnoreCase("Advanced"))     { loadEmbeddedWavetable("ESW_FM_Advanced.wav"); ok = true; }
                else if (fn.containsIgnoreCase("bs_formula") || fn.containsIgnoreCase("Mechanic")) { loadEmbeddedWavetable("Mechanic_Pluck.wav"); ok = true; }
                else if (juce::File(customPath).existsAsFile()) {
                    loadCustomWavetable(juce::File(customPath));
                    ok = true;
                }
            }

            if (ok) {
                if (auto* wp = apvts.getParameter("osc_wave"))
                    wp->setValueNotifyingHost(wp->getNormalisableRange().convertTo0to1(-1.0f));
            }
            else {
                // ★ Ver2.6: 参照先のファイルが見つからなかった場合。
                //   カスタム指定を諦め、プリセットに入っている osc_wave の番号で
                //   ファクトリー波形へフォールバックする（無音や前の波形の残留を防ぐ）。
                currentCustomWavetablePath = "";
                customWavetableLoaded.store(false);
                loadedWaveIdx.store(-1000, std::memory_order_release);
            }
        }

        juce::String ms0 = xmlState->getStringAttribute("mseg0_data", "");
        if (ms0.isNotEmpty()) {
            msegStates[0] = deserializeMsegState(ms0);
        }
        juce::String ms1 = xmlState->getStringAttribute("mseg1_data", "");
        if (ms1.isNotEmpty()) {
            msegStates[1] = deserializeMsegState(ms1);
        }
        // ★ Phase 4: スレッドセーフ転送スロット経由で Audio 側へ安全に反映
        commitMsegState(0, msegStates[0]);
        commitMsegState(1, msegStates[1]);

        juce::String chordStr = xmlState->getStringAttribute("ColorChord", "");
        if (chordStr.isNotEmpty()) {
            colorEngine.setLearnedNotes(deserializeChord(chordStr));
            colorEngine.setLearnState(ColorIREngine::LearnState::Active);

            float atk = pColorAtk->load(std::memory_order_relaxed);
            float dec = pColorDec->load(std::memory_order_relaxed);
            int type = (int)pColorType->load(std::memory_order_relaxed);

            // ★ Ver2.0 & Ver2.7: 生成前に音色整形・物理パラメータを反映
            colorEngine.setToneShaping(pColorTilt->load(std::memory_order_relaxed),
                                       pColorSpread->load(std::memory_order_relaxed));
            colorEngine.setPhysicalAcoustics(pColorWater ? pColorWater->load(std::memory_order_relaxed) : 0.0f,
                                             pColorSizzle ? pColorSizzle->load(std::memory_order_relaxed) : 0.0f,
                                             pColorMetal ? pColorMetal->load(std::memory_order_relaxed) : 0.0f,
                                             pColorCleanUp ? pColorCleanUp->load(std::memory_order_relaxed) : 0.0f);
            colorEngine.finishLearningAndGenerate(atk, dec, type, isNonRealtime());
        }
        else {
            colorEngine.setLearnedNotes({});
            colorEngine.setLearnState(ColorIREngine::LearnState::Idle);
        }

        // ★ 変更：プリセットの「名前」を復元する
        lastSelectedPresetName = xmlState->getStringAttribute("SelectedPresetName", "Init");

        // ★ GUI スケーリングサイズ復元
        if (xmlState->hasAttribute("editorWidth"))
            savedEditorWidth = xmlState->getIntAttribute("editorWidth", 1180);
        if (xmlState->hasAttribute("editorHeight"))
            savedEditorHeight = xmlState->getIntAttribute("editorHeight", 800);

        presetLoadedFlag.store(true);
    }
}

// ==============================================================================
// ★ Ver2.5 (G1): メッセージスレッドで実際のウェーブテーブル生成を行う。
//   processBlock からは triggerAsyncUpdate() が呼ばれるだけ（RT 安全）。
// ==============================================================================
void WavetableAudioProcessor::handleAsyncUpdate()
{
    // ★ Phase 4: オーバーサンプリング切替に伴うレイテンシ変更をメッセージスレッドから安全にホスト通知
    const int newLatency = pendingLatencySamples.exchange(-1, std::memory_order_acq_rel);
    if (newLatency >= 0) {
        setLatencySamples(newLatency);
    }

    // ★ ARP Pro: Euclid SyncRND をウィンドウ閉鎖中でも確実に APVTS へ反映（世代番号でレース完全防止）
    {
        const uint32_t reqGen = euclidRndRequestedGenAtomic.load(std::memory_order_acquire);
        const int newOffset = pendingRandomEuclidOffset.exchange(-1, std::memory_order_acq_rel);
        if (newOffset >= 0) {
            if (auto* param = apvts.getParameter("main_arp_euclid_offset"))
                param->setValueNotifyingHost(param->convertTo0to1((float)newOffset));
            euclidRndAppliedGen.store(reqGen, std::memory_order_release);
        }
    }

    // ★ ARP Pro: Step Seq SyncRND を SpinLock + 世代番号でティアリングゼロかつウィンドウ閉鎖中でも APVTS へ反映
    if (pendingStepSeqRndFlag.exchange(false, std::memory_order_acq_rel))
    {
        StepSeqRndPattern pat;
        uint32_t reqGen = 0;
        {
            const juce::SpinLock::ScopedLockType lock(stepSeqRndLock);
            pat = pendingStepSeqPattern;
            reqGen = stepSeqRndRequestedGenAtomic.load(std::memory_order_acquire);
        }

        if (auto* p = apvts.getParameter("main_arp_loop_start"))
            p->setValueNotifyingHost(p->convertTo0to1((float)pat.loopStart));
        if (auto* p = apvts.getParameter("main_arp_loop_end"))
            p->setValueNotifyingHost(p->convertTo0to1((float)pat.loopEnd));
        for (int i = 0; i < 16; ++i)
        {
            const juce::String sIdx(i);
            if (auto* p = apvts.getParameter("main_arp_step_vel_" + sIdx))
                p->setValueNotifyingHost(p->convertTo0to1(pat.vel[(size_t)i]));
            if (auto* p = apvts.getParameter("main_arp_step_gate_" + sIdx))
                p->setValueNotifyingHost(p->convertTo0to1(pat.dur[(size_t)i]));
            if (auto* p = apvts.getParameter("main_arp_step_oct_" + sIdx))
                p->setValueNotifyingHost(p->convertTo0to1((float)pat.oct[(size_t)i]));
            if (auto* p = apvts.getParameter("main_arp_step_act_" + sIdx))
                p->setValueNotifyingHost(pat.act[(size_t)i] ? 1.0f : 0.0f);
        }
        stepSeqRndAppliedGen.store(reqGen, std::memory_order_release);
    }

    const int idx = pendingWavetableIndex.exchange(-1000, std::memory_order_acquire);
    if (idx == -1000) return;

    // ★ Ver2.6: 予約してから実際にここへ来るまでの間に
    //   「カスタム波形を使うプリセット」が読み込まれている可能性がある。
    //   その場合 osc_wave は -1 になっているので、上書きせずに引き返す。
    const int now = (int)pWave->load(std::memory_order_relaxed);
    if (now != idx) return;
    if (loadedWaveIdx.load(std::memory_order_relaxed) == idx) return; // すでに読み込み済み

    currentCustomWavetablePath = "";
    customWavetableLoaded.store(false);
    voiceManager.loadFactoryWavetable(juce::jlimit(0, 13, idx));
    loadedWaveIdx.store(idx, std::memory_order_release);
    forceScopeUpdate.store(true);
}

// ==============================================================================
// ★ Ver2.5 (E2): MSEG 形状の簡易チェックサム。
//   実際に使っている点だけを見るので、通常 2〜8 点 = 数十バイトの読み出しで済む。
//   これで「毎ブロック 24.5KB のコピー」を「変わったときだけ」に減らせる。
// ==============================================================================
uint32_t WavetableAudioProcessor::computeMsegHash() const noexcept
{
    uint32_t h = 2166136261u; // FNV-1a
    auto mix = [&h](uint32_t v) { h ^= v; h *= 16777619u; };

    for (int m = 0; m < 2; ++m) {
        const auto& st = msegStates[m];
        const int n = juce::jlimit(0, (int)MAX_MSEG_POINTS, st.numPoints);
        mix((uint32_t)n);
        for (int i = 0; i < n; ++i) {
            const auto& pt = st.points[(size_t)i];
            uint32_t bits;
            std::memcpy(&bits, &pt.x, sizeof(bits));     mix(bits);
            std::memcpy(&bits, &pt.y, sizeof(bits));     mix(bits);
            std::memcpy(&bits, &pt.curve, sizeof(bits)); mix(bits);
        }
    }
    return h;
}

void WavetableAudioProcessor::loadCustomWavetable(const juce::File& file) {
    if (file.getParentDirectory().getFileName() == "embedded_wavetables") {
        loadEmbeddedWavetable(file.getFileName());
        return;
    }
    currentCustomWavetablePath = file.getFullPathName();
    customWavetableLoaded.store(true);
    voiceManager.loadCustomWavetable(file);
    loadedWaveIdx.store(-1, std::memory_order_release); // ★ Ver2.6: カスタム波形中
    pendingWavetableIndex.store(-1000, std::memory_order_release); // 予約が残っていたら取り消す
    forceScopeUpdate.store(true);
}

void WavetableAudioProcessor::loadEmbeddedWavetable(const juce::String& name) {
    currentCustomWavetablePath = "embedded://" + name;
    customWavetableLoaded.store(true);

    const void* resData = nullptr;
    int resSize = 0;

    if (name == "Circle_VPS.wav") { resData = BinaryData::Circle_VPS_wav; resSize = BinaryData::Circle_VPS_wavSize; }
    else if (name == "Shaper_Wave6.wav") { resData = BinaryData::Shaper_Wave6_wav; resSize = BinaryData::Shaper_Wave6_wavSize; }
    else if (name == "Growl_We_Wow.wav") { resData = BinaryData::Growl_We_Wow_wav; resSize = BinaryData::Growl_We_Wow_wavSize; }
    else if (name == "Vocal_AhWoYeYo.wav") { resData = BinaryData::Vocal_AhWoYeYo_wav; resSize = BinaryData::Vocal_AhWoYeYo_wavSize; }
    else if (name == "Vocal_Ahhh_01.wav") { resData = BinaryData::Vocal_Ahhh_01_wav; resSize = BinaryData::Vocal_Ahhh_01_wavSize; }
    else if (name == "Vocal_Ayee_Ahh_02.wav") { resData = BinaryData::Vocal_Ayee_Ahh_02_wav; resSize = BinaryData::Vocal_Ayee_Ahh_02_wavSize; }
    else if (name == "Growl_11.wav") { resData = BinaryData::Growl_11_wav; resSize = BinaryData::Growl_11_wavSize; }
    else if (name == "Square_Saw_I.wav") { resData = BinaryData::Square_Saw_I_wav; resSize = BinaryData::Square_Saw_I_wavSize; }
    else if (name == "Dist_Tube.wav") { resData = BinaryData::Dist_Tube_wav; resSize = BinaryData::Dist_Tube_wavSize; }
    else if (name == "Digital_Bell_03.wav") { resData = BinaryData::Digital_Bell_03_wav; resSize = BinaryData::Digital_Bell_03_wavSize; }
    else if (name == "Electric_Guitar.wav") { resData = BinaryData::Electric_Guitar_wav; resSize = BinaryData::Electric_Guitar_wavSize; }
    else if (name == "Deep_Saw.wav") { resData = BinaryData::Deep_Saw_wav; resSize = BinaryData::Deep_Saw_wavSize; }
    else if (name == "Saw_Collection.wav") { resData = BinaryData::Saw_Collection_wav; resSize = BinaryData::Saw_Collection_wavSize; }
    else if (name == "ESW_Digital_Simple_Formant.wav") { resData = BinaryData::ESW_Digital_Simple_Formant_wav; resSize = BinaryData::ESW_Digital_Simple_Formant_wavSize; }
    else if (name == "ESW_Growl_Roar.wav") { resData = BinaryData::ESW_Growl_Roar_wav; resSize = BinaryData::ESW_Growl_Roar_wavSize; }
    else if (name == "FM_13.wav") { resData = BinaryData::FM_13_wav; resSize = BinaryData::FM_13_wavSize; }
    else if (name == "ESW_D_Saw.wav") { resData = BinaryData::ESW_D_Saw_wav; resSize = BinaryData::ESW_D_Saw_wavSize; }
    else if (name == "ESW_Real_Organ_01.wav") { resData = BinaryData::ESW_Real_Organ_01_wav; resSize = BinaryData::ESW_Real_Organ_01_wavSize; }
    else if (name == "ESW_FM_Advanced.wav") { resData = BinaryData::ESW_FM_Advanced_wav; resSize = BinaryData::ESW_FM_Advanced_wavSize; }
    else if (name == "Mechanic_Pluck.wav") { resData = BinaryData::Mechanic_Pluck_wav; resSize = BinaryData::Mechanic_Pluck_wavSize; }

    if (resData != nullptr && resSize > 0) {
        voiceManager.loadEmbeddedWavetable(resData, resSize);
    }
    loadedWaveIdx.store(-1, std::memory_order_release); // ★ Ver2.6: カスタム波形中
    pendingWavetableIndex.store(-1000, std::memory_order_release);
    forceScopeUpdate.store(true);
}

void WavetableAudioProcessor::loadFactoryWavetable(int index) {
    currentCustomWavetablePath = "";
    customWavetableLoaded.store(false);
    const int safe = (index >= 0 && index < 14) ? index : 0;
    voiceManager.loadFactoryWavetable(safe);
    loadedWaveIdx.store(safe, std::memory_order_release);      // ★ Ver2.6
    pendingWavetableIndex.store(-1000, std::memory_order_release);
    forceScopeUpdate.store(true);
}

void WavetableAudioProcessor::setUserFolders(const juce::StringArray& folders) {
    userWavetableFolders = folders;

    juce::PropertiesFile::Options options;
    options.applicationName = "Wavetable1.1.0";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    options.folderName = "OtodeskWavetable";

    juce::PropertiesFile propertiesFile(options);
    propertiesFile.setValue("UserFolders", folders.joinIntoString("|"));
    propertiesFile.saveIfNeeded();
}

void WavetableAudioProcessor::setFavorites(const juce::StringArray& favs) {
    favoriteWavetables = favs;

    juce::PropertiesFile::Options options;
    options.applicationName = "Wavetable1.1.0";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    options.folderName = "OtodeskWavetable";

    juce::PropertiesFile propertiesFile(options);
    propertiesFile.setValue("FavoriteWavetables", favs.joinIntoString("|"));
    propertiesFile.saveIfNeeded();
}

void WavetableAudioProcessor::performPanicReset() noexcept
{
    arpeggiator.reset();
    if (midiNotesMutex.try_lock()) {
        activeMidiNotes.clear();
        midiNotesMutex.unlock();
    }
    arpNotesScratch.clear();

    previewNoteRequest.store(-1, std::memory_order_relaxed);
    previewActiveNote.store(-1, std::memory_order_relaxed);
    previewSamplesRemaining.store(0, std::memory_order_relaxed);
    BassSynthVoice::setPreviewPositionOverride(-1.0f);

    pitchBendSemitones.store(0.0f, std::memory_order_relaxed);

    voiceManager.panicReset();

    if (oversampler2x) oversampler2x->reset();
    if (oversampler4x) oversampler4x->reset();

    colorEngine.reset();

    fxChorus.reset();
    fxDelay.reset();
    fxReverb.reset();
    fxAmp.reset();

    subChorus.reset();
    subDelay.reset();
    subReverb.reset();
    subAmp.reset();
    subOtt.reset();
    subSoothe.reset();
    subBusBuffer.clear();

    masterLimiter.reset();
    meterPeakL.store(0.0f, std::memory_order_relaxed);
    meterPeakR.store(0.0f, std::memory_order_relaxed);
    meterMinGain.store(1.0f, std::memory_order_relaxed);

    outputScopeData.fill(0.0f);
    tempScopeBuffer.fill(0.0f);
    scopeWriteIndex = 0;
}

void WavetableAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    baseSampleRate = sampleRate;
    baseBlockSize = samplesPerBlock;

    // ★ Phase 3: オーバーサンプラー初期化 (4チャンネル: 0..1 Main, 2..3 Sub)
    oversampler2x = std::make_unique<juce::dsp::Oversampling<float>>(
        4, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    oversampler4x = std::make_unique<juce::dsp::Oversampling<float>>(
        4, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);

    oversampler2x->initProcessing((size_t)samplesPerBlock);
    oversampler4x->initProcessing((size_t)samplesPerBlock);

    // 最大倍率(4x)のバッファサイズでボイスの内部バッファを事前確保
    voiceManager.prepare(sampleRate * 4.0, samplesPerBlock * 4);

    int osMode = pOversampling ? juce::jlimit(0, 2, (int)pOversampling->load()) : 0;
    currentOversamplingMode = osMode;
    int factor = (osMode == 2 ? 4 : (osMode == 1 ? 2 : 1));
    voiceManager.setSampleRateNoAlloc(sampleRate * (double)factor);

    // ★ Phase 4: 2x / 4x オーバーサンプリングの IIR レイテンシをホストへ厳密通知
    const int osLatency = (osMode == 2 && oversampler4x) ? (int)std::lround(oversampler4x->getLatencyInSamples())
                        : (osMode == 1 && oversampler2x) ? (int)std::lround(oversampler2x->getLatencyInSamples())
                        : 0;
    setLatencySamples(osLatency);

    displayOscillator.prepare(sampleRate);
    displaySpectralMorph.prepare(sampleRate, samplesPerBlock);

    // ★ Ver2.2: グローバル LFO / MSEG クロック。
    //   実体はここが所有し、全ボイスへ「参照だけ」を渡す（所有権は移らない）。
    for (auto& l : globalLfos)  l.setSampleRate(sampleRate);
    for (auto& m : globalMsegs) m.setSampleRate(sampleRate);
    voiceManager.setGlobalModClocks(globalLfos.data(), globalMsegs.data());
    colorEngine.prepare(sampleRate, samplesPerBlock);
    masterLimiter.prepare(sampleRate);
    arpeggiator.prepare(sampleRate);

    // ★④ FX 準備
    fxChorus.prepare(sampleRate);
    fxDelay.prepare(sampleRate);
    fxReverb.prepare(sampleRate);
    fxAmp.prepare(sampleRate); // ★Ver2.0

    // ★ Ver2.2e: SUB 専用バス用のエフェクト
    subChorus.prepare(sampleRate);
    subDelay.prepare(sampleRate);
    subReverb.prepare(sampleRate);
    subAmp.prepare(sampleRate);
    {
        juce::dsp::ProcessSpec spec;
        spec.sampleRate = sampleRate;
        spec.maximumBlockSize = (juce::uint32)juce::jmax(1, samplesPerBlock);
        spec.numChannels = 2;
        subOtt.prepare(spec);
    }
    subSoothe.prepare(sampleRate);

    double st = 0.02;
    smoothedGain.reset(sampleRate, st);

    // ★ Ver2.0: オーディオスレッドでのヒープ確保を避けるため事前に確保しておく
    arpEnvScratch.assign((size_t)juce::jmax(1, samplesPerBlock), 1.0f);
    arpNotesScratch.reserve(128);
    subBusBuffer.setSize(2, juce::jmax(1, samplesPerBlock), false, true, true);
    subBusBuffer.clear();

    // ★ Ver2.0: FX / マスター系にスムージングを追加（ジッパーノイズ対策）
    for (auto* s : { &smChoMix, &smChoDepth, &smChoSpeed, &smChoWidth, &smChoTone,
                     &smDlyFb, &smDlyMix, &smDlyDamp, &smDlyDuck,
                     &smRevMix, &smRevSize, &smRevWidth, &smRevDecay, &smRevDamp, &smRevPreDelay,
                     &smAmpDrive, &smAmpMix, &smAmpTone, &smAmpPresence,
                     &smLimitCeil, &smColorMix, &smColorIrVol, &smColorPreHp, &smColorPostHp })
        s->reset(sampleRate, 0.02);

    // Delay Time は急変でピッチが飛ぶため、より長い時定数で滑らかにする
    smDlyTime.reset(sampleRate, 0.15);

    smChoMix.setCurrentAndTargetValue(pChoMix->load());
    smChoDepth.setCurrentAndTargetValue(pChoDepth->load());
    smChoSpeed.setCurrentAndTargetValue(pChoSpeed->load());
    if (pChoWidth) smChoWidth.setCurrentAndTargetValue(pChoWidth->load());
    if (pChoTone)  smChoTone.setCurrentAndTargetValue(pChoTone->load());
    smDlyTime.setCurrentAndTargetValue(pDlyTime->load());
    smDlyFb.setCurrentAndTargetValue(pDlyFb->load());
    smDlyMix.setCurrentAndTargetValue(pDlyMix->load());
    smDlyDamp.setCurrentAndTargetValue(pDlyDamp->load());
    if (pDlyDuck)  smDlyDuck.setCurrentAndTargetValue(pDlyDuck->load());
    smRevMix.setCurrentAndTargetValue(pRevMix->load());
    smRevSize.setCurrentAndTargetValue(pRevSize->load());
    smRevWidth.setCurrentAndTargetValue(pRevWidth->load());
    smRevDecay.setCurrentAndTargetValue(pRevDecay->load());
    if (pRevDamp)     smRevDamp.setCurrentAndTargetValue(pRevDamp->load());
    if (pRevPreDelay) smRevPreDelay.setCurrentAndTargetValue(pRevPreDelay->load());
    smAmpDrive.setCurrentAndTargetValue(pAmpDrive->load());
    smAmpMix.setCurrentAndTargetValue(pAmpMix->load());
    if (pAmpTone)     smAmpTone.setCurrentAndTargetValue(pAmpTone->load());
    if (pAmpPresence) smAmpPresence.setCurrentAndTargetValue(pAmpPresence->load());
    smLimitCeil.setCurrentAndTargetValue(pLimitCeil->load());
    smColorMix.setCurrentAndTargetValue(pColorMix->load());
    smColorIrVol.setCurrentAndTargetValue(pColorIrVol->load());
    smColorPreHp.setCurrentAndTargetValue(pColorPreHp->load());
    smColorPostHp.setCurrentAndTargetValue(pColorPostHp->load());

    lastOscFreq = -1.0f;
    lastModeA = -1; lastModeB = -1; lastModeC = -1;
}

// ==============================================================================
// ★ Ver2.2: グローバル LFO / MSEG クロックをブロック分だけ進める。
//   ノートが 1 つも鳴っていなくても processBlock は毎回呼ばれるので、
//   Free モードの位相はここで確実に進み続ける。
// ==============================================================================
//   ※ オーディオスレッドから毎ブロック呼ばれるので、juce::String の生成や
//     apvts.getRawParameterValue()（文字列検索）は使わず、
//     コンストラクタでキャッシュ済みの atomic ポインタだけを読む。
void WavetableAudioProcessor::advanceGlobalModClocks(int numSamples, double bpm)
{
    for (int m = 0; m < 3; ++m)
    {
        const size_t s = (size_t)m;
        globalLfos[s].setParameters(
            (int)pLfoWave[s]->load(std::memory_order_relaxed),
            pLfoSync[s]->load(std::memory_order_relaxed) > 0.5f,
            pLfoRate[s]->load(std::memory_order_relaxed),
            (int)pLfoBeat[s]->load(std::memory_order_relaxed),
            pLfoAmt[s]->load(std::memory_order_relaxed),
            0, // クロックは常に Free として回す
            pLfoSmooth[s]->load(std::memory_order_relaxed),
            0.0f); // ★ Ver2.4: アイドル表示にノート起点の DELAY は無い
        globalLfos[s].advanceBlock(numSamples, bpm);
    }

    for (int m = 0; m < 2; ++m)
    {
        const size_t s = (size_t)m;
        globalMsegs[s].setParameters(
            pMsegSync[s]->load(std::memory_order_relaxed) > 0.5f,
            pMsegRate[s]->load(std::memory_order_relaxed),
            (int)pMsegBeat[s]->load(std::memory_order_relaxed),
            pMsegAmt[s]->load(std::memory_order_relaxed),
            0, true, // グローバル・クロックは常に周回させる
            0.0f);   // ★ Ver2.4: アイドル表示にノート起点の DELAY は無い
        // ★ Ver2.5 (E2): 形状の受け渡しは processBlock 側で「変わったときだけ」行う
        //   （従来はここで毎ブロック 384B x 2 をコピーしていた）
        globalMsegs[s].advanceBlock(numSamples, bpm);
    }
}

// ==============================================================================
// ★ Ver2.2: 発音していないときの GUI ライブ表示用の変調量を作る。
//   ボイス側 (BassSynthVoice::renderNextBlock) のマトリクス合成と同じ規則で、
//   ソースは LFO / MSEG のみ（Env と Velocity はノートが無いので 0）。
// ==============================================================================
void WavetableAudioProcessor::publishIdleModsForDisplay()
{
    // ★ Ver2.2c: グローバル・クロックを見せてよいのは TRIG = Free のときだけ。
    //   Retrig / OneShot はノートが無ければ実際には走っていないので、
    //   ここで動かすと「OneShot なのに表示だけ回り続ける」ことになる。
    //   Free 以外は 0（＝変調なし）を返し、位相もトリガー時の位置を保持させる。
    float src[BassSynthVoice::kNumSources] = { 0.0f };
    for (int m = 0; m < 3; ++m)
        if ((int)pLfoTrig[(size_t)m]->load(std::memory_order_relaxed) == 0)
            src[4 + m] = globalLfos[(size_t)m].getCurrentValue();
    for (int m = 0; m < 2; ++m)
        if ((int)pMsegTrig[(size_t)m]->load(std::memory_order_relaxed) == 0)
            src[7 + m] = globalMsegs[(size_t)m].getCurrentValue();

    float dm[BassSynthVoice::kNumDests] = { 0.0f };

    for (int lane = 0; lane < kNumMatrixSlots; ++lane)
    {
        const size_t L = (size_t)lane;
        const int srcIdx  = (int)pMatrixSrc[L]->load(std::memory_order_relaxed);
        const int destIdx = (int)pMatrixDest[L]->load(std::memory_order_relaxed);
        if (srcIdx <= 0 || srcIdx >= BassSynthVoice::kNumSources) continue;
        if (destIdx <= 0 || destIdx >= BassSynthVoice::kNumDests) continue;

        const float amt = pMatrixAmt[L]->load(std::memory_order_relaxed);
        const bool  bip = pMatrixBip[L]->load(std::memory_order_relaxed) > 0.5f;

        float v = src[srcIdx];

        // ボイス側と同じ極性変換
        if (bip) {
            if (!BassSynthVoice::kSrcIsNativelyBipolar[srcIdx])
                if (!(srcIdx == 10 && v <= 0.0f)) v = v * 2.0f - 1.0f;
        }
        else {
            if (BassSynthVoice::kSrcIsNativelyBipolar[srcIdx]) v = (v + 1.0f) * 0.5f;
        }

        dm[destIdx] += v * amt;
    }

    voiceManager.setIdleDestMods(dm);

    // ★ Ver2.2b/c: カーブ表示の再生位置。
    //   Free だけグローバル・クロックに追従させ、Retrig / OneShot は
    //   「最後にトリガーされたときの位置」で止める（負の値 = 更新しない合図）。
    float lp[3], mp[2];
    for (int m = 0; m < 3; ++m)
        lp[m] = ((int)pLfoTrig[(size_t)m]->load(std::memory_order_relaxed) == 0)
                ? (float)globalLfos[(size_t)m].getPhase() : -1.0f;
    for (int m = 0; m < 2; ++m)
        mp[m] = ((int)pMsegTrig[(size_t)m]->load(std::memory_order_relaxed) == 0)
                ? (float)globalMsegs[(size_t)m].getPhase() : -1.0f;
    voiceManager.setIdleModPhases(lp, mp);
}

// ==============================================================================
// ★ Ver2.2e: SUB 専用バスへ「個別に選ばれた」効果だけを掛ける
//
//   SUB の NO FX が ON のとき、サブはマスターのチェーンを迂回して
//   ゲイン直前で合流する。そこへ「これだけは掛けたい」効果を戻すための処理。
//   本線のインスタンスは状態（ディレイライン等）を持つので共有できず、
//   専用インスタンスで独立に処理する。
//
//   バイパス（既定）のものは一切呼ばれないので、使わなければ CPU コストはゼロ。
//   FX の並び順は本線と同じ fx_ord_* に従う。
// ==============================================================================
void WavetableAudioProcessor::processSubBusFx(juce::AudioBuffer<float>& subBuf, int numSamples, double bpm, const LiveFxParams& fx)
{
    const bool useCho = pChoOn->load(std::memory_order_relaxed)    > 0.5f && routeSub(RtChorus);
    const bool useDly = pDlyOn->load(std::memory_order_relaxed)    > 0.5f && routeSub(RtDelay);
    const bool useRev = pRevOn->load(std::memory_order_relaxed)    > 0.5f && routeSub(RtReverb);
    const bool useAmp = pAmpOn->load(std::memory_order_relaxed)    > 0.5f && routeSub(RtAmp);
    const bool useOtt = pOttOn->load(std::memory_order_relaxed)    > 0.5f && routeSub(RtOtt);
    const bool useSth = pSootheOn->load(std::memory_order_relaxed) > 0.5f && routeSub(RtSoothe);

    if (!useDly) subDelay.notifyBypassed();
    if (!useCho && !useDly && !useRev && !useAmp && !useOtt && !useSth) return;

    auto* sl = subBuf.getWritePointer(0);
    auto* sr = subBuf.getWritePointer(1);

    // ★ Phase 4: SUB バスでも本線と同じ ModMatrix 変調済み・平滑化済みパラメータを適用
    if (useOtt)
    {
        OttMultiband::Params op;
        op.depth       = fx.ottDepth;
        op.time        = pOttTime->load(std::memory_order_relaxed);
        op.masterUp    = pOttUp->load(std::memory_order_relaxed);
        op.masterDown  = pOttDown->load(std::memory_order_relaxed);
        op.outGainDb   = pOttGain->load(std::memory_order_relaxed);
        op.gateFloorDb = pOttGate->load(std::memory_order_relaxed);
        op.xoverLo     = pOttXLo->load(std::memory_order_relaxed);
        op.xoverHi     = pOttXHi->load(std::memory_order_relaxed);
        for (int b = 0; b < 3; ++b) {
            op.bandUp[b]     = pOttBandUp[(size_t)b]->load(std::memory_order_relaxed);
            op.bandDown[b]   = pOttBandDn[(size_t)b]->load(std::memory_order_relaxed);
            op.bandGainDb[b] = pOttBandGain[(size_t)b]->load(std::memory_order_relaxed);
        }
        subOtt.setParameters(op);
        subOtt.process(subBuf);
    }
    if (useSth) {
        subSoothe.setParameters(fx.sootheDepth,
                                pSootheSelectivity->load(std::memory_order_relaxed),
                                pSootheSharpness->load(std::memory_order_relaxed),
                                fx.sootheFocus);
        subSoothe.process(subBuf);
    }

    auto runSubFx = [&](int e)
    {
        if (e == 0 && useCho) {
            subChorus.setParameters(fx.choMix, fx.choDepth, fx.choSpeed, fx.choWidth, fx.choTone);
            subChorus.processBlock(sl, sr, numSamples);
        }
        else if (e == 1 && useDly) {
            subDelay.setParameters(fx.dlyTime, fx.dlyFb, fx.dlyMix, fx.dlyDamp, fx.dlyPing,
                                   fx.dlyDuck, fx.dlySync, (float)bpm);
            subDelay.processBlock(sl, sr, numSamples);
        }
        else if (e == 2 && useRev) {
            subReverb.setParameters(fx.revMix, fx.revSize, fx.revWidth, fx.revDecay, fx.revDamp, fx.revPre);
            subReverb.processBlock(sl, sr, numSamples);
        }
        else if (e == 3 && useAmp) {
            subAmp.setParameters(fx.ampType, fx.ampDrive, fx.ampMix, fx.ampTone, fx.ampPres);
            subAmp.processBlock(sl, sr, numSamples);
        }
    };

    bool done[kNumFxSlots] = {};
    for (int s = 0; s < kNumFxSlots; ++s) {
        const int e = juce::jlimit(0, kNumFxSlots - 1, (int)pFxOrd[s]->load(std::memory_order_relaxed));
        if (!done[e]) { runSubFx(e); done[e] = true; }
    }
    for (int e = 0; e < kNumFxSlots; ++e) if (!done[e]) runSubFx(e);
}

void WavetableAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals; buffer.clear(); if (buffer.getNumChannels() < 2) return;

    // ★ Panic ボタン要求の即時処理 (ロックフリー・オーディオスレッドで全DSP状態を完全クリア)
    if (panicRequested.exchange(false, std::memory_order_acq_rel))
    {
        performPanicReset();
        midiMessages.clear();
        return;
    }

    double currentBpm = 120.0;
    double currentPpq = 0.0;
    bool isHostPlaying = false;
    if (auto* playHead = getPlayHead()) {
        if (auto posInfo = playHead->getPosition()) {
            if (posInfo->getBpm().hasValue()) currentBpm = *posInfo->getBpm();
            if (posInfo->getPpqPosition().hasValue()) currentPpq = *posInfo->getPpqPosition();
            isHostPlaying = posInfo->getIsPlaying();
        }
    }

    smoothedGain.setTargetValue(pGain->load(std::memory_order_relaxed));

    // 最大発音数とスレッドセーフ MSEG 状態の更新
    voiceManager.setMaxVoices((int)pMaxVoices->load(std::memory_order_relaxed));
    // ★ Phase 4: GUI 所有の msegStates に直接触れず、SpinLock tryLock でティアリングゼロ転送
    {
        const uint32_t gen = msegGeneration.load(std::memory_order_acquire);
        if (gen != lastMsegGen) {
            const juce::SpinLock::ScopedTryLockType lock(msegTransferLock);
            if (lock.isLocked()) {
                const MsegState s0 = msegAudioPending[0];
                const MsegState s1 = msegAudioPending[1];
                lastMsegGen = gen;
                voiceManager.updateMsegStates(s0, s1);
                globalMsegs[0].pushNewState(s0);
                globalMsegs[1].pushNewState(s1);
            }
        }
    }

    // ==========================================================================
    // ★ Ver2.6 バグ修正: カスタム波形がファクトリー波形で上書きされないようにする
    //
    //   osc_wave == -1 は「カスタム / 埋め込み波形を使っている」印なので、
    //   このときは何も読み直さない。
    //   0..9 のときも「すでにその番号を読み込み済み」なら何もしない。
    //   （従来は lastWaveIdxProcessor と比べていたため、プリセットに残っていた
    //     古い osc_wave の値でカスタム波形が壊されることがあった）
    // ==========================================================================
    {
        const int waveIdx = (int)pWave->load(std::memory_order_relaxed);
        if (waveIdx >= 0 && waveIdx < 14
            && waveIdx != loadedWaveIdx.load(std::memory_order_relaxed)
            && waveIdx != pendingWavetableIndex.load(std::memory_order_relaxed))
        {
            // ★ Ver2.5 (G1): ここでは「どれを読むか」を予約するだけ。
            //   実際の生成（数MBの確保 + FFT）はメッセージスレッドで行う。
            pendingWavetableIndex.store(waveIdx, std::memory_order_release);
            triggerAsyncUpdate();
        }
    }

    // ★ 追加: Formulaジェネレーターの「Play Preview」ボタンからのノート要求を処理する。
    //   メッセージスレッドから previewNoteRequest 経由でロックフリーに渡され、
    //   ここでボイスに noteOn し、指定時間が経過したら noteOff する。
    {
        double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;

        int reqNote = previewNoteRequest.exchange(-1, std::memory_order_acq_rel);
        if (reqNote >= 0)
        {
            int prevNote = previewActiveNote.load(std::memory_order_relaxed);
            if (prevNote >= 0)
                voiceManager.noteOff(prevNote, false);

            voiceManager.noteOn(reqNote, previewVelocity.load(std::memory_order_relaxed), false);
            previewActiveNote.store(reqNote, std::memory_order_release);
            int totalSamples = (int)(sr * (double)previewDurationMs.load(std::memory_order_relaxed) / 1000.0);
            previewTotalSamples.store(totalSamples, std::memory_order_relaxed);
            previewSamplesRemaining.store(totalSamples, std::memory_order_release);
        }

        int active = previewActiveNote.load(std::memory_order_relaxed);
        if (active >= 0)
        {
            // ★ Web版の "Auto-Wobble" 相当: プレビュー中は WT Position (Y) を
            //   サイン波でゆっくり掃引し、生成した数式がフレーム間でどう
            //   変化するかを耳で確認できるようにする。ノブ/モッドマトリクスは
            //   プレビュー終了まで一時的に無視する（BassSynthVoice 側で分岐）。
            int total = juce::jmax(1, previewTotalSamples.load(std::memory_order_relaxed));
            int remainingBefore = previewSamplesRemaining.load(std::memory_order_relaxed);
            double elapsedSec = (double)(total - remainingBefore) / sr;
            constexpr double sweepRateHz = 0.45;
            float sweepPos = 0.5f + 0.5f * (float)std::sin(2.0 * juce::MathConstants<double>::pi * sweepRateHz * elapsedSec);
            BassSynthVoice::setPreviewPositionOverride(sweepPos);

            int remaining = previewSamplesRemaining.fetch_sub(buffer.getNumSamples(), std::memory_order_acq_rel)
                             - buffer.getNumSamples();
            if (remaining <= 0)
            {
                voiceManager.noteOff(active, false);
                previewActiveNote.store(-1, std::memory_order_release);
                BassSynthVoice::setPreviewPositionOverride(-1.0f);
            }
        }
    }

    // ==========================================================================
    // ★ 最強アルペジエイター: MIDIメッセージのインターセプト
    // ==========================================================================
    if (pMainArpOn != nullptr)
    {
        Arpeggiator::Params arpParams;
        arpParams.enable = pMainArpOn->load(std::memory_order_relaxed) > 0.5f;
        arpParams.latch = pMainArpLatch ? (pMainArpLatch->load(std::memory_order_relaxed) > 0.5f) : false;
        arpParams.sync = pMainArpSync ? (pMainArpSync->load(std::memory_order_relaxed) > 0.5f) : true;
        arpParams.pattern = pMainArpPattern ? juce::jlimit(0, 24, (int)pMainArpPattern->load(std::memory_order_relaxed)) : 0;
        arpParams.rateSync = pMainArpBeat ? juce::jlimit(0, 12, (int)pMainArpBeat->load(std::memory_order_relaxed)) : 9;
        const float modArpGate = voiceManager.getLiveDestMod(30);
        const float modArpSwing = voiceManager.getLiveDestMod(31);
        const float modArpHits = voiceManager.getLiveDestMod(32);
        const float modArpRate = voiceManager.getLiveDestMod(33);

        arpParams.rateFreeHz = pMainArpRateFree ? juce::jlimit(1.0f, 30.0f, pMainArpRateFree->load(std::memory_order_relaxed) + modArpRate * 15.0f) : 8.0f;
        arpParams.octaves = pMainArpOctaves ? juce::jlimit(1, 4, (int)pMainArpOctaves->load(std::memory_order_relaxed)) : 1;
        arpParams.offset = pMainArpOffset ? juce::jlimit(-12, 12, (int)pMainArpOffset->load(std::memory_order_relaxed)) : 0;
        arpParams.repeat = pMainArpRepeat ? juce::jlimit(1, 4, (int)pMainArpRepeat->load(std::memory_order_relaxed)) : 1;
        arpParams.accent = pMainArpAccent ? pMainArpAccent->load(std::memory_order_relaxed) : 0.0f;
        arpParams.swing = pMainArpSwing ? juce::jlimit(0.0f, 0.75f, pMainArpSwing->load(std::memory_order_relaxed) + modArpSwing) : 0.0f;
        arpParams.gatePct = pMainArpGate ? juce::jlimit(0.05f, 1.0f, pMainArpGate->load(std::memory_order_relaxed) + modArpGate) : 0.8f;
        arpParams.scaleEnable = pScaleOn ? (pScaleOn->load(std::memory_order_relaxed) > 0.5f) : false;
        arpParams.key = pScaleKey ? juce::jlimit(0, 11, (int)pScaleKey->load(std::memory_order_relaxed)) : 0;
        arpParams.scale = pScaleType ? juce::jlimit(0, 81, (int)pScaleType->load(std::memory_order_relaxed)) : 0;
        arpParams.bpm = currentBpm;
        arpParams.ppqPosition = currentPpq;
        arpParams.isPlaying = isHostPlaying;

        arpParams.euclidEnable = pMainArpEuclidOn ? (pMainArpEuclidOn->load(std::memory_order_relaxed) > 0.5f) : false;
        arpParams.euclidSteps = pMainArpEuclidSteps ? juce::jlimit(1, 32, (int)pMainArpEuclidSteps->load(std::memory_order_relaxed)) : 16;
        arpParams.euclidHits = pMainArpEuclidHits ? juce::jlimit(1, 32, (int)std::round(pMainArpEuclidHits->load(std::memory_order_relaxed) + modArpHits * 16.0f)) : 4;
        const bool euclidWaitingApvts = (euclidRndAppliedGen.load(std::memory_order_acquire) != euclidRndRequestedGen);
        arpParams.euclidOffset = euclidWaitingApvts
            ? juce::jlimit(0, 31, activeEuclidRndOffset)
            : (pMainArpEuclidOffset ? juce::jlimit(0, 31, (int)pMainArpEuclidOffset->load(std::memory_order_relaxed)) : 0);

        // ★ ARP Pro: Euclid SyncRnd (世代番号 + AsyncUpdate でウィンドウ閉鎖中でも巻き戻り・チャタリングゼロ)
        bool euclidSyncRndOn = pMainArpEuclidSyncRnd ? (pMainArpEuclidSyncRnd->load(std::memory_order_relaxed) > 0.5f) : false;
        if (euclidSyncRndOn && arpParams.enable && arpParams.euclidEnable)
        {
            int rateIdx = pMainArpEuclidSyncRate ? juce::jlimit(0, 5, (int)pMainArpEuclidSyncRate->load(std::memory_order_relaxed)) : 2;
            static constexpr double kPeriodBeats[6] = { 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
            double periodBeats = kPeriodBeats[rateIdx];

            bool triggerRandom = false;
            if (isHostPlaying)
            {
                int64_t curCycle = static_cast<int64_t>(std::floor(currentPpq / periodBeats));
                if (lastEuclidSyncCycle < 0)
                {
                    lastEuclidSyncCycle = curCycle;
                }
                else if (curCycle != lastEuclidSyncCycle)
                {
                    lastEuclidSyncCycle = curCycle;
                    triggerRandom = true;
                }
            }
            else
            {
                double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
                double beatsInBlock = ((double)buffer.getNumSamples() / sr) * (currentBpm / 60.0);
                freeEuclidBeatAccum += beatsInBlock;
                if (freeEuclidBeatAccum >= periodBeats)
                {
                    while (freeEuclidBeatAccum >= periodBeats)
                        freeEuclidBeatAccum -= periodBeats;
                    triggerRandom = true;
                }
            }

            if (triggerRandom && arpParams.euclidSteps > 1)
            {
                int curOffset = arpParams.euclidOffset;
                int newRnd = arpSyncRng.nextInt(arpParams.euclidSteps);
                if (newRnd == curOffset)
                    newRnd = (newRnd + 1) % arpParams.euclidSteps;
                activeEuclidRndOffset = newRnd;
                arpParams.euclidOffset = newRnd;
                const uint32_t nextGen = ++euclidRndRequestedGen;
                euclidRndRequestedGenAtomic.store(nextGen, std::memory_order_release);
                pendingRandomEuclidOffset.store(newRnd, std::memory_order_release);
                triggerAsyncUpdate();
            }
        }
        else
        {
            lastEuclidSyncCycle = -1;
            freeEuclidBeatAccum = 0.0;
        }

        arpParams.humanizeVel = pMainArpHumanVel ? pMainArpHumanVel->load(std::memory_order_relaxed) : 0.0f;
        arpParams.humanizeTime = pMainArpHumanTime ? pMainArpHumanTime->load(std::memory_order_relaxed) : 0.0f;

        arpParams.stepSeqEnable = pMainArpStepOn ? (pMainArpStepOn->load(std::memory_order_relaxed) > 0.5f) : false;
        bool stepSyncRndOn = pMainArpStepSyncRnd ? (pMainArpStepSyncRnd->load(std::memory_order_relaxed) > 0.5f) : false;

        // ★ APVTS への反映待ちの極小期間のみ即時キャッシュを参照し、反映完了後は手動編集を 100% 即座に受け付ける
        const bool stepWaitingApvts = stepSyncRndOn
            && (stepSeqRndAppliedGen.load(std::memory_order_acquire) != stepSeqRndRequestedGen);

        int lStart = pMainArpLoopStart ? juce::jlimit(0, 15, (int)pMainArpLoopStart->load(std::memory_order_relaxed) - 1) : 0;
        int lEnd   = pMainArpLoopEnd   ? juce::jlimit(0, 15, (int)pMainArpLoopEnd->load(std::memory_order_relaxed) - 1)   : 15;
        if (stepWaitingApvts)
        {
            lStart = activeStepSeqPattern.loopStart - 1;
            lEnd   = activeStepSeqPattern.loopEnd - 1;
        }

        arpParams.loopStart = lStart;
        arpParams.loopEnd   = lEnd;
        for (int i = 0; i < 16; ++i)
        {
            auto& sc = arpParams.steps[(size_t)i];
            if (stepWaitingApvts)
            {
                sc.active       = activeStepSeqPattern.act[(size_t)i];
                sc.velocity     = activeStepSeqPattern.vel[(size_t)i];
                sc.gateScale    = activeStepSeqPattern.dur[(size_t)i];
                sc.octaveOffset = activeStepSeqPattern.oct[(size_t)i];
            }
            else
            {
                sc.active       = pMainArpStepAct[(size_t)i] ? (pMainArpStepAct[(size_t)i]->load(std::memory_order_relaxed) > 0.5f) : true;
                sc.velocity     = pMainArpStepVel[(size_t)i] ? pMainArpStepVel[(size_t)i]->load(std::memory_order_relaxed) : 1.0f;
                sc.gateScale    = pMainArpStepGate[(size_t)i] ? pMainArpStepGate[(size_t)i]->load(std::memory_order_relaxed) : 0.8f;
                sc.octaveOffset = pMainArpStepOct[(size_t)i] ? juce::jlimit(-2, 2, (int)pMainArpStepOct[(size_t)i]->load(std::memory_order_relaxed)) : 0;
            }
            sc.tie = pMainArpStepTie[(size_t)i] ? (pMainArpStepTie[(size_t)i]->load(std::memory_order_relaxed) > 0.5f) : false;
            sc.ratchet = 1;
        }

        // ★ ARP Pro: 16-Step Sequencer SyncRND (SpinLock + 世代番号 + AsyncUpdate + StepSeqのみ独立リセット)
        if (stepSyncRndOn && arpParams.enable && arpParams.stepSeqEnable)
        {
            int rateIdx = pMainArpStepSyncRate ? juce::jlimit(0, 5, (int)pMainArpStepSyncRate->load(std::memory_order_relaxed)) : 2;
            static constexpr double kStepPeriodBeats[6] = { 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
            double periodBeats = kStepPeriodBeats[rateIdx];

            bool triggerRandom = false;
            if (isHostPlaying)
            {
                int64_t curCycle = static_cast<int64_t>(std::floor(currentPpq / periodBeats));
                if (lastStepSyncCycle < 0)
                {
                    lastStepSyncCycle = curCycle;
                }
                else if (curCycle != lastStepSyncCycle)
                {
                    lastStepSyncCycle = curCycle;
                    triggerRandom = true;
                }
            }
            else
            {
                double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
                double beatsInBlock = ((double)buffer.getNumSamples() / sr) * (currentBpm / 60.0);
                freeStepBeatAccum += beatsInBlock;
                if (freeStepBeatAccum >= periodBeats)
                {
                    while (freeStepBeatAccum >= periodBeats)
                        freeStepBeatAccum -= periodBeats;
                    triggerRandom = true;
                }
            }

            if (triggerRandom)
            {
                StepSeqRndPattern pat;

                // 音楽的ループ範囲 (Startは左端 1 固定、Endのみランダマイズ: 4, 5, 6, 8, 12, 16)
                static const int kCommonLoopEnds[] = { 4, 5, 6, 8, 8, 12, 16, 16 };
                pat.loopStart = 1;
                pat.loopEnd   = kCommonLoopEnds[arpSyncRng.nextInt(8)];

                for (int i = 0; i < 16; ++i)
                {
                    // 1ステップ目・ループ開始点は必ずON、他は75%でON (全休符防止)
                    pat.act[(size_t)i] = (i == 0 || i == pat.loopStart - 1) ? true : (arpSyncRng.nextFloat() < 0.75f);

                    // Velocity: アクセント拍は高め、ダイナミクスを付与
                    if (i % 4 == 0)
                        pat.vel[(size_t)i] = 0.85f + arpSyncRng.nextFloat() * 0.15f;
                    else
                        pat.vel[(size_t)i] = 0.45f + arpSyncRng.nextFloat() * 0.50f;

                    // Duration: 0.30..0.95
                    pat.dur[(size_t)i] = 0.30f + arpSyncRng.nextFloat() * 0.65f;

                    // Octave: 0 (60%), +1 (20%), -1 (12%), +2/-2 (8%)
                    float octRnd = arpSyncRng.nextFloat();
                    int octVal = 0;
                    if (octRnd < 0.60f)      octVal = 0;
                    else if (octRnd < 0.80f) octVal = 1;
                    else if (octRnd < 0.92f) octVal = -1;
                    else if (octRnd < 0.96f) octVal = 2;
                    else                     octVal = -2;
                    pat.oct[(size_t)i] = octVal;
                }

                activeStepSeqPattern = pat;
                const uint32_t nextGen = ++stepSeqRndRequestedGen;
                {
                    const juce::SpinLock::ScopedTryLockType lock(stepSeqRndLock);
                    if (lock.isLocked())
                    {
                        pendingStepSeqPattern = pat;
                        stepSeqRndRequestedGenAtomic.store(nextGen, std::memory_order_release);
                        pendingStepSeqRndFlag.store(true, std::memory_order_release);
                        triggerAsyncUpdate();
                    }
                }

                // 即座に当ブロックの arpParams にも反映
                arpParams.loopStart = pat.loopStart - 1;
                arpParams.loopEnd   = pat.loopEnd - 1;
                for (int i = 0; i < 16; ++i)
                {
                    auto& sc = arpParams.steps[(size_t)i];
                    sc.active = pat.act[(size_t)i];
                    sc.velocity = pat.vel[(size_t)i];
                    sc.gateScale = pat.dur[(size_t)i];
                    sc.octaveOffset = pat.oct[(size_t)i];
                }

                // ★ ポリメトリック独立維持: Step Seq 側のみ先頭へ戻し、Euclid リズム周期は止めずに継続
                arpeggiator.resetStepSeqOnly();
            }
            else if (stepWaitingApvts && !pendingStepSeqRndFlag.load(std::memory_order_acquire))
            {
                // 万一前回 tryLock 競合で通知漏れした場合の自動リトライ（RT完全安全）
                const juce::SpinLock::ScopedTryLockType lock(stepSeqRndLock);
                if (lock.isLocked())
                {
                    pendingStepSeqPattern = activeStepSeqPattern;
                    stepSeqRndRequestedGenAtomic.store(stepSeqRndRequestedGen, std::memory_order_release);
                    pendingStepSeqRndFlag.store(true, std::memory_order_release);
                    triggerAsyncUpdate();
                }
            }
        }
        else
        {
            lastStepSyncCycle = -1;
            freeStepBeatAccum = 0.0;
        }

        arpeggiator.process(midiMessages, buffer.getNumSamples(), arpParams);
    }

    const int numSamples = buffer.getNumSamples();

    // ★ Ver2.0: SUB BYPASS FX 用のバス。ここに出たサブは
    //   COLOR / OTT / Soothe / FX チェーンをすべて迂回し、マスターゲイン直前で合流する。
    if (subBusBuffer.getNumSamples() < numSamples)
        subBusBuffer.setSize(2, numSamples, false, false, true);
    subBusBuffer.clear(0, numSamples);

    // ★ Ver2.2: 発音していないときに GUI へ見せる変調量を先に用意しておく。
    publishIdleModsForDisplay();

    // ★ Phase 4: RT安全なオーバーサンプリング設定の動的追従（ヒープ確保ゼロ＋レイテンシをホスト通知）
    const int targetOsMode = pOversampling ? juce::jlimit(0, 2, (int)pOversampling->load(std::memory_order_relaxed)) : 0;
    if (targetOsMode != currentOversamplingMode)
    {
        currentOversamplingMode = targetOsMode;
        const int factor = (currentOversamplingMode == 2 ? 4 : (currentOversamplingMode == 1 ? 2 : 1));
        voiceManager.setSampleRateNoAlloc(baseSampleRate * (double)factor);
        if (oversampler2x) oversampler2x->reset();
        if (oversampler4x) oversampler4x->reset();

        const int osLatency = (currentOversamplingMode == 2 && oversampler4x) ? (int)std::lround(oversampler4x->getLatencyInSamples())
                            : (currentOversamplingMode == 1 && oversampler2x) ? (int)std::lround(oversampler2x->getLatencyInSamples())
                            : 0;
        pendingLatencySamples.store(osLatency, std::memory_order_release);
        triggerAsyncUpdate();
    }

    auto handleMidiMessage = [&](const juce::MidiMessage& msg)
    {
        if (msg.isNoteOn()) {
            if (colorEngine.getLearnState() == ColorIREngine::LearnState::Learning) colorEngine.addNote(msg.getNoteNumber());
            {
                std::lock_guard<std::mutex> lock(midiNotesMutex);
                if (std::find(activeMidiNotes.begin(), activeMidiNotes.end(), msg.getNoteNumber()) == activeMidiNotes.end()) {
                    activeMidiNotes.push_back(msg.getNoteNumber());
                }
            }
            voiceManager.noteOn(msg.getNoteNumber(), msg.getVelocity() / 127.0f, pLegato->load(std::memory_order_relaxed) > 0.5f);
        }
        else if (msg.isNoteOff()) {
            {
                std::lock_guard<std::mutex> lock(midiNotesMutex);
                activeMidiNotes.erase(std::remove(activeMidiNotes.begin(), activeMidiNotes.end(), msg.getNoteNumber()), activeMidiNotes.end());
            }
            voiceManager.noteOff(msg.getNoteNumber(), pLegato->load(std::memory_order_relaxed) > 0.5f);
        }
        else if (msg.isPitchWheel()) {
            const int wheelVal = msg.getPitchWheelValue();
            const float upRange   = (pPbUp != nullptr)   ? pPbUp->load(std::memory_order_relaxed)   : 12.0f;
            const float downRange = (pPbDown != nullptr) ? pPbDown->load(std::memory_order_relaxed) : -12.0f;

            float pbSt = 0.0f;
            if (wheelVal >= 8192) {
                const float t = (wheelVal - 8192) / 8191.0f;
                pbSt = t * upRange;
            }
            else {
                const float t = (8192 - wheelVal) / 8192.0f;
                pbSt = t * downRange;
            }
            pitchBendSemitones.store(pbSt, std::memory_order_relaxed);
        }
        else if (msg.isController()) {
            if (msg.getControllerNumber() == 1) {
                modWheelNorm.store(msg.getControllerValue() / 127.0f, std::memory_order_relaxed);
            }
            else if (msg.isAllSoundOff()) {
                performPanicReset();
            }
            else if (msg.isAllNotesOff()) {
                if (midiNotesMutex.try_lock()) {
                    activeMidiNotes.clear();
                    midiNotesMutex.unlock();
                }
                voiceManager.allNotesOff();
            }
        }
        else if (msg.isAllSoundOff()) {
            performPanicReset();
        }
        else if (msg.isAllNotesOff()) {
            if (midiNotesMutex.try_lock()) {
                activeMidiNotes.clear();
                midiNotesMutex.unlock();
            }
            voiceManager.allNotesOff();
        }
    };

    auto renderVoiceSlice = [&](int startSample, int sliceSamples)
    {
        if (sliceSamples <= 0) return;

        float* chPtrs[4] = {
            buffer.getWritePointer(0) + startSample,
            buffer.getWritePointer(1) + startSample,
            subBusBuffer.getWritePointer(0) + startSample,
            subBusBuffer.getWritePointer(1) + startSample
        };

        if (currentOversamplingMode > 0)
        {
            auto* oversampler = (currentOversamplingMode == 2) ? oversampler4x.get() : oversampler2x.get();
            if (oversampler != nullptr)
            {
                juce::dsp::AudioBlock<float> inBlock(chPtrs, 4, (size_t)sliceSamples);
                auto osBlock = oversampler->processSamplesUp(inBlock);

                float* osMainPtrs[2] = { osBlock.getChannelPointer(0), osBlock.getChannelPointer(1) };
                float* osSubPtrs[2]  = { osBlock.getChannelPointer(2), osBlock.getChannelPointer(3) };

                juce::AudioBuffer<float> osMainBuffer(osMainPtrs, 2, (int)osBlock.getNumSamples());
                juce::AudioBuffer<float> osSubBuffer(osSubPtrs, 2, (int)osBlock.getNumSamples());

                osMainBuffer.clear();
                osSubBuffer.clear();

                voiceManager.renderNextBlock(osMainBuffer, osSubBuffer, currentBpm);
                oversampler->processSamplesDown(inBlock);
            }
            else
            {
                juce::AudioBuffer<float> mainSlice(chPtrs, 2, sliceSamples);
                juce::AudioBuffer<float> subSlice(chPtrs + 2, 2, sliceSamples);
                voiceManager.renderNextBlock(mainSlice, subSlice, currentBpm);
            }
        }
        else
        {
            juce::AudioBuffer<float> mainSlice(chPtrs, 2, sliceSamples);
            juce::AudioBuffer<float> subSlice(chPtrs + 2, 2, sliceSamples);
            voiceManager.renderNextBlock(mainSlice, subSlice, currentBpm);
        }

        // ★ グローバル・クロックもスライス長だけ正確に進める
        advanceGlobalModClocks(sliceSamples, currentBpm);
    };

    // ★ Phase 4: サンプル精度 MIDI 処理（タイムスタンプ毎にゼロ確保サブブロック分割レンダリング）
    int currentSample = 0;
    for (const auto metadata : midiMessages)
    {
        const int eventSample = juce::jlimit(currentSample, numSamples, metadata.samplePosition);
        if (eventSample > currentSample)
        {
            renderVoiceSlice(currentSample, eventSample - currentSample);
            currentSample = eventSample;
        }
        handleMidiMessage(metadata.getMessage());
    }
    if (currentSample < numSamples)
    {
        renderVoiceSlice(currentSample, numSamples - currentSample);
    }

    auto* left = buffer.getWritePointer(0); auto* right = buffer.getWritePointer(1);

    // ★ Ver2.0: ブロック単位のスムージング更新（ノブ急変時のジッパーノイズ対策）
    //   skip(numSamples) で「このブロック終端の値」を取得し、それを各 FX に渡す。
    //   FX 自体はブロック処理なので、ブロック粒度で段階的に近づける。
    auto advance = [numSamples](juce::SmoothedValue<float>& s, float target) {
        s.setTargetValue(target);
        return s.skip(numSamples);
    };

    // グローバルエフェクト
    // ★ COLOR: Mix (dest 19) / IR Vol (dest 64) / Arp Level (dest 65) を配線
    //   ColorIREngine / SparkleArp 自身が毎サンプル平滑化 (8ms / 10ms) を持つため生の目標値を直接渡す
    const float liveColorMix   = juce::jlimit(0.0f, 1.0f, pColorMix->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(19));
    const float liveColorIrVol = juce::jlimit(-24.0f, 24.0f, pColorIrVol->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(64) * 48.0f);
    const float liveArpLevel   = juce::jlimit(0.0f, 1.0f, pArpLevel->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(65));

    if (pColorOn->load() > 0.5f) {
        colorEngine.setToneShaping(pColorTilt ? pColorTilt->load(std::memory_order_relaxed) : 0.0f,
                                   pColorSpread ? pColorSpread->load(std::memory_order_relaxed) : 1.0f);
        colorEngine.setParameters(advance(smColorPreHp, pColorPreHp->load()),
                                  advance(smColorPostHp, pColorPostHp->load()),
                                  liveColorMix,
                                  liveColorIrVol);
        colorEngine.setPhysicalAcoustics(pColorWater ? pColorWater->load() : 0.0f,
                                         pColorSizzle ? pColorSizzle->load() : 0.0f,
                                         pColorMetal ? pColorMetal->load() : 0.0f,
                                         pColorCleanUp ? pColorCleanUp->load() : 0.0f);
        colorEngine.processIR(buffer);

        colorEngine.setBpm(currentBpm);
        colorEngine.setArpParameters((int)pArpWave->load(), (int)pArpMode->load(), pArpSpeed->load(), (int)pArpPitch->load(), liveArpLevel);
        colorEngine.setArpExtraControls(pArpStrum ? pArpStrum->load() : 0.0f,
                                        pArpFlourish ? pArpFlourish->load() : 0.0f,
                                        pArpSync ? (pArpSync->load() > 0.5f) : false,
                                        pArpBeat ? (int)pArpBeat->load() : 2);
        colorEngine.setSparkleCrescendo(pArpCresc ? pArpCresc->load() : 0.0f,
                                        pArpRange ? pArpRange->load() : 0.5f);

        // ★ ヒープ確保を排除: 事前確保済みバッファを再利用（try_lock でロック待ちも回避）
        if (midiNotesMutex.try_lock()) {
            arpNotesScratch.assign(activeMidiNotes.begin(), activeMidiNotes.end());
            midiNotesMutex.unlock();
        }
        if ((int)arpEnvScratch.size() < numSamples) arpEnvScratch.assign((size_t)numSamples, 1.0f);
        colorEngine.processArp(buffer, arpNotesScratch, arpEnvScratch.data());
    }
    else {
        // OFF 中もスムーザーをターゲットへ追従させ、ON にした瞬間の飛びを防ぐ
        smColorPreHp.setCurrentAndTargetValue(pColorPreHp->load());
        smColorPostHp.setCurrentAndTargetValue(pColorPostHp->load());
        smColorMix.setCurrentAndTargetValue(liveColorMix);
        smColorIrVol.setCurrentAndTargetValue(liveColorIrVol);
    }

    // ★ Ver2.0 + Phase 4: OTT / Soothe（内部で毎サンプル平滑化済み、SUB バスとも変調値を共有）
    const float liveOttDepth = juce::jlimit(0.0f, 1.0f, pOttDepth->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(43));
    const float liveSthDepth = juce::jlimit(0.0f, 1.0f, pSootheDepth->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(44));
    const float liveSthFocus = juce::jlimit(-1.0f, 1.0f, pSootheFocus->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(63) * 2.0f);
    {
        const bool ottOn = pOttOn->load(std::memory_order_relaxed) > 0.5f;
        const bool sootheOn = pSootheOn->load(std::memory_order_relaxed) > 0.5f;

        if (ottOn)
        {
            OttMultiband::Params op;
            op.depth       = liveOttDepth;
            op.time        = pOttTime->load(std::memory_order_relaxed);
            op.masterUp    = pOttUp->load(std::memory_order_relaxed);
            op.masterDown  = pOttDown->load(std::memory_order_relaxed);
            op.outGainDb   = pOttGain->load(std::memory_order_relaxed);
            op.gateFloorDb = pOttGate->load(std::memory_order_relaxed);
            op.xoverLo     = pOttXLo->load(std::memory_order_relaxed);
            op.xoverHi     = pOttXHi->load(std::memory_order_relaxed);
            for (int b = 0; b < 3; ++b) {
                op.bandUp[b]     = pOttBandUp[(size_t)b]->load(std::memory_order_relaxed);
                op.bandDown[b]   = pOttBandDn[(size_t)b]->load(std::memory_order_relaxed);
                op.bandGainDb[b] = pOttBandGain[(size_t)b]->load(std::memory_order_relaxed);
            }
            colorEngine.setOttParameters(op);
        }

        // Soothe は OFF のとき depth=0 を渡して滑らかに停止させる
        colorEngine.setSootheParameters(sootheOn ? liveSthDepth : 0.0f,
                                        pSootheSelectivity->load(std::memory_order_relaxed),
                                        pSootheSharpness->load(std::memory_order_relaxed),
                                        liveSthFocus);

        const bool ottMain = ottOn && routeOsc(RtOtt);
        const bool sthMain = sootheOn && routeOsc(RtSoothe);
        if (ottMain || sthMain)
        {
            if (!sthMain)
                colorEngine.setSootheParameters(0.0f, pSootheSelectivity->load(std::memory_order_relaxed),
                                                pSootheSharpness->load(std::memory_order_relaxed), liveSthFocus);
            colorEngine.processDynamics(buffer, ottMain);
        }
    }

    // ★ Phase 4: 各 FX モジュール自身が毎サンプル平滑化を持つため、生の目標値＋ModMatrix変調値を直接渡す
    //   （大バッファ 512/1024 サンプル時のブロック単位階段ジッパーおよび二重ラグを根絶、SUBバスへも完全同期）
    LiveFxParams liveFx;
    liveFx.ottDepth    = liveOttDepth;
    liveFx.sootheDepth = liveSthDepth;
    liveFx.sootheFocus = liveSthFocus;

    liveFx.choMix   = juce::jlimit(0.0f, 1.0f, pChoMix->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(34));
    liveFx.choDepth = juce::jlimit(0.0f, 1.0f, pChoDepth->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(35));
    liveFx.choSpeed = juce::jlimit(0.05f, 8.0f, pChoSpeed->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(59) * 7.95f);
    liveFx.choWidth = pChoWidth ? pChoWidth->load(std::memory_order_relaxed) : 1.0f;
    liveFx.choTone  = pChoTone  ? pChoTone->load(std::memory_order_relaxed)  : 0.5f;

    {
        // DLY: Time (dest 54) は skew 0.4 の正規化空間で変調し GUI リングと完全一致
        const float baseDlyTime = pDlyTime->load(std::memory_order_relaxed);
        const float modDlyTime  = voiceManager.getLiveDestMod(54);
        if (std::abs(modDlyTime) > 1.0e-6f) {
            static const juce::NormalisableRange<float> kDlyTimeRange(0.01f, 2.0f, 0.0001f, 0.4f);
            const float norm = kDlyTimeRange.convertTo0to1(juce::jlimit(0.01f, 2.0f, baseDlyTime));
            liveFx.dlyTime = kDlyTimeRange.convertFrom0to1(juce::jlimit(0.0f, 1.0f, norm + modDlyTime));
        } else {
            liveFx.dlyTime = baseDlyTime;
        }
    }
    liveFx.dlyFb    = juce::jlimit(0.0f, 0.95f, pDlyFb->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(37));
    liveFx.dlyMix   = juce::jlimit(0.0f, 1.0f,  pDlyMix->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(36));
    liveFx.dlyDamp  = pDlyDamp->load(std::memory_order_relaxed);
    liveFx.dlyDuck  = pDlyDuck ? pDlyDuck->load(std::memory_order_relaxed) : 0.5f;
    liveFx.dlySync  = pDlySync ? (int)pDlySync->load(std::memory_order_relaxed) : 0;
    liveFx.dlyPing  = pDlyPing->load(std::memory_order_relaxed) > 0.5f;

    liveFx.revMix   = juce::jlimit(0.0f, 1.0f, pRevMix->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(38));
    liveFx.revSize  = juce::jlimit(0.0f, 1.0f, pRevSize->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(39));
    liveFx.revWidth = pRevWidth->load(std::memory_order_relaxed);
    liveFx.revDecay = juce::jlimit(0.0f, 1.0f, pRevDecay->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(40));
    liveFx.revDamp  = juce::jlimit(0.0f, 1.0f, (pRevDamp ? pRevDamp->load(std::memory_order_relaxed) : 0.3f) + voiceManager.getLiveDestMod(60));
    liveFx.revPre   = pRevPreDelay ? pRevPreDelay->load(std::memory_order_relaxed) : 0.01f;

    liveFx.ampType  = (int)pAmpType->load(std::memory_order_relaxed);
    liveFx.ampDrive = juce::jlimit(0.0f, 1.0f, pAmpDrive->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(41));
    liveFx.ampMix   = juce::jlimit(0.0f, 1.0f, pAmpMix->load(std::memory_order_relaxed) + voiceManager.getLiveDestMod(42));
    liveFx.ampTone  = juce::jlimit(0.0f, 1.0f, (pAmpTone ? pAmpTone->load(std::memory_order_relaxed) : 0.5f) + voiceManager.getLiveDestMod(61));
    liveFx.ampPres  = juce::jlimit(0.0f, 1.0f, (pAmpPresence ? pAmpPresence->load(std::memory_order_relaxed) : 0.5f) + voiceManager.getLiveDestMod(62));

    // ★ FX チェーン（カードの順序 fx_ord_* に従って処理）。最終ミックスに対して1回処理。
    auto runFx = [&](int e) {
        if (e == 0) {
            if (pChoOn->load(std::memory_order_relaxed) > 0.5f && routeOsc(RtChorus)) {
                fxChorus.setParameters(liveFx.choMix, liveFx.choDepth, liveFx.choSpeed, liveFx.choWidth, liveFx.choTone);
                fxChorus.processBlock(left, right, numSamples);
            }
        }
        else if (e == 1) {
            if (pDlyOn->load(std::memory_order_relaxed) > 0.5f && routeOsc(RtDelay)) {
                fxDelay.setParameters(liveFx.dlyTime, liveFx.dlyFb, liveFx.dlyMix, liveFx.dlyDamp,
                                      liveFx.dlyPing, liveFx.dlyDuck, liveFx.dlySync, (float)currentBpm);
                fxDelay.processBlock(left, right, numSamples);
            } else {
                fxDelay.notifyBypassed();
            }
        }
        else if (e == 2) {
            if (pRevOn->load(std::memory_order_relaxed) > 0.5f && routeOsc(RtReverb)) {
                fxReverb.setParameters(liveFx.revMix, liveFx.revSize, liveFx.revWidth, liveFx.revDecay, liveFx.revDamp, liveFx.revPre);
                fxReverb.processBlock(left, right, numSamples);
            }
        }
        else if (e == 3) {
            if (pAmpOn->load(std::memory_order_relaxed) > 0.5f && routeOsc(RtAmp)) {
                fxAmp.setParameters(liveFx.ampType, liveFx.ampDrive, liveFx.ampMix, liveFx.ampTone, liveFx.ampPres);
                fxAmp.processBlock(left, right, numSamples);
            }
        }
    };
    bool doneFx[kNumFxSlots] = {};
    for (int s = 0; s < kNumFxSlots; ++s) {
        int e = juce::jlimit(0, kNumFxSlots - 1, (int)pFxOrd[s]->load(std::memory_order_relaxed));
        if (!doneFx[e]) { runFx(e); doneFx[e] = true; }
    }
    for (int e = 0; e < kNumFxSlots; ++e) if (!doneFx[e]) runFx(e); // 重複時の漏れを最後に処理

    // ★ Ver2.2e + Phase 4: サブバスへも変調・平滑化済みのパラメータを完全共有して処理
    processSubBusFx(subBusBuffer, numSamples, currentBpm, liveFx);

    // ★ Ver2.3: SUB バスをここで合流させる（マスターゲインとリミッターは共通）
    {
        const auto* sL = subBusBuffer.getReadPointer(0);
        const auto* sR = subBusBuffer.getReadPointer(1);
        for (int i = 0; i < numSamples; ++i) { left[i] += sL[i]; right[i] += sR[i]; }
    }

    for (int i = 0; i < numSamples; ++i) {
        float cg = smoothedGain.getNextValue();
        left[i] *= cg; right[i] *= cg;
    }

    const bool limOn = pLimitOn->load(std::memory_order_relaxed) > 0.5f;
    meterLimiterOn.store(limOn, std::memory_order_relaxed);
    if (limOn) {
        masterLimiter.setCeiling(pLimitCeil->load(std::memory_order_relaxed));
        masterLimiter.process(buffer);
        const float bMinGain = masterLimiter.getLastMinGain();
        float prevMin = meterMinGain.load(std::memory_order_relaxed);
        while (bMinGain < prevMin && !meterMinGain.compare_exchange_weak(prevMin, bMinGain, std::memory_order_relaxed)) {}
    } else {
        meterMinGain.store(1.0f, std::memory_order_relaxed);
    }

    // ★ 最終出力 NaN / Inf / 異常値サニタイズ & 最終OUTメーターピーク計測
    float blockPeakL = 0.0f, blockPeakR = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        if (!std::isfinite(left[i]))  left[i]  = 0.0f;
        if (!std::isfinite(right[i])) right[i] = 0.0f;
        blockPeakL = std::max(blockPeakL, std::abs(left[i]));
        blockPeakR = std::max(blockPeakR, std::abs(right[i]));
        tempScopeBuffer[(size_t)scopeWriteIndex] = (left[i] + right[i]) * 0.5f;
        scopeWriteIndex++;
        if (scopeWriteIndex >= 512) { outputScopeData = tempScopeBuffer; scopeWriteIndex = 0; }
    }
    {
        float prevL = meterPeakL.load(std::memory_order_relaxed);
        while (blockPeakL > prevL && !meterPeakL.compare_exchange_weak(prevL, blockPeakL, std::memory_order_relaxed)) {}
        float prevR = meterPeakR.load(std::memory_order_relaxed);
        while (blockPeakR > prevR && !meterPeakR.compare_exchange_weak(prevR, blockPeakR, std::memory_order_relaxed)) {}
    }
}

juce::AudioProcessorEditor* WavetableAudioProcessor::createEditor() { return new WavetableAudioProcessorEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WavetableAudioProcessor(); }