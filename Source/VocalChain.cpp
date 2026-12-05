#include "VocalChain.h"
#include <cmath>

namespace
{
    inline float toDb (float g) noexcept   { return 20.0f * std::log10 (g + 1.0e-9f); }
    inline float fromDb (float db) noexcept { return std::pow (10.0f, db * 0.05f); }

    // Envelope com ataque/release separados
    inline void follow (float& env, float x, float atk, float rel) noexcept
    {
        env = x > env ? x + atk * (env - x) : x + rel * (env - x);
    }

    constexpr float maxDelaySeconds = 2.5f;
}

float VocalChain::coef (float ms) const
{
    return std::exp (-1.0f / (0.001f * ms * (float) fs));
}

void VocalChain::prepareFixedFilters()
{
    reverbSendHP.set (Biquad::HighPass, fs, 250.0, 0.707);
    delayHP.set (Biquad::HighPass, fs, 300.0, 0.707);
    delayLP.set (Biquad::LowPass, fs, 4500.0, 0.707);
    deessHP.set (Biquad::HighPass, fs, voicing.deessSplitHz, 0.707);
    deessBP.set (Biquad::BandPass, fs, voicing.deessDetectHz, 1.2);

    juce::Reverb::Parameters rp;
    rp.roomSize = voicing.reverbRoom;
    rp.damping  = 0.45f;
    rp.width    = voicing.reverbWidth;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    reverb.setParameters (rp);
}

void VocalChain::prepare (double sampleRate, int maxBlockSize)
{
    fs = sampleRate;

    reverbBuffer.setSize (2, maxBlockSize);
    dryBuffer.setSize (2, maxBlockSize);
    delayBuffer.setSize (2, (int) (maxDelaySeconds * fs) + 4);

    reverb.setSampleRate (fs);
    prepareFixedFilters();
    tuner.prepare (fs);
    regionFx.prepare (fs);

    for (auto* v : { &inGain, &outGain, &mixAmt, &bypassAmt, &reverbWet, &delayWet })
        v->reset (fs, 0.05);

    lastClean = lastClarity = lastWarmth = lastPresence = lastAir = -1.0f;
    reset();
}

void VocalChain::reset()
{
    for (auto* b : { &hpfA, &hpfB, &deessHP, &deessBP, &clarityCut, &warmShelf,
                     &presencePeak, &airShelf, &reverbSendHP, &delayHP, &delayLP })
        b->reset();

    reverb.reset();
    tuner.reset();
    regionFx.reset();
    delayBuffer.clear();
    delayWritePos = 0;
    delayTimeSmoothed = 0.0f;
    gateEnv = gateGainDb = deessEnv = deessGrDb = compEnv = 0.0f;
    levelEnv = 0.0f; levelGainDb = 0.0f;
    limiterGain = 1.0f;
}

void VocalChain::updateFilters (const ChainSettings& e)
{
    const auto& v = voicing;
    if (e.clean != lastClean)
    {
        const double hz = v.hpfMinHz + (v.hpfMaxHz - v.hpfMinHz) * e.clean;
        hpfA.set (Biquad::HighPass, fs, hz, 0.54);
        hpfB.set (Biquad::HighPass, fs, hz, 1.31);            // 4ª ordem Butterworth
        lastClean = e.clean;
    }
    if (e.clarity != lastClarity)
    {
        clarityCut.set (Biquad::Peak, fs, v.clarityHz, v.clarityQ, v.clarityMaxDb * e.clarity);
        lastClarity = e.clarity;
    }
    if (e.warmth != lastWarmth)
    {
        warmShelf.set (Biquad::LowShelf, fs, v.warmthHz, 0.6, v.warmthMaxDb * e.warmth);
        lastWarmth = e.warmth;
    }
    if (e.presence != lastPresence)
    {
        presencePeak.set (Biquad::Peak, fs, v.presenceHz, v.presenceQ, v.presenceMaxDb * e.presence);
        lastPresence = e.presence;
    }
    if (e.air != lastAir)
    {
        airShelf.set (Biquad::HighShelf, fs, v.airHz, v.airQ, v.airMaxDb * e.air);
        lastAir = e.air;
    }
}

float VocalChain::readDelay (int ch, float delaySamples) const
{
    const int size = delayBuffer.getNumSamples();
    float readPos = (float) delayWritePos - delaySamples;
    while (readPos < 0.0f) readPos += (float) size;

    const int i0 = (int) readPos;
    const int i1 = (i0 + 1) % size;
    const float frac = readPos - (float) i0;
    const float* d = delayBuffer.getReadPointer (ch);
    return d[i0] + frac * (d[i1] - d[i0]);
}

void VocalChain::process (juce::AudioBuffer<float>& buffer, const ChainSettings& s)
{
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    if (numChannels == 0 || numSamples == 0)
        return;

    const auto& v = voicing;

    // O MAGIC escala a cadeia inteira: 0 = voz crua, 1 = tratamento completo.
    const float m = s.magic * v.magicScale;
    ChainSettings e = s;
    e.clean    *= m;  e.deess   *= m;  e.clarity *= m;  e.warmth *= m;
    e.presence *= m;  e.air     *= m;  e.comp    *= m;  e.density *= m;
    e.reverb   *= m;  e.delay   *= m;
    e.tune      = juce::jmin (1.0f, s.tune * m);

    updateFilters (e);
    tuner.setParams (e.tune, s.tuneKey);
    tuner.setAlwaysOn (regions.needsTuner());     // trechos com robô/tom: afinador sempre ligado (sem pulo de latência)
    const bool tuneOn = tuner.isActive();
    const bool anyRegions = regions.count > 0;

    inGain.setTargetValue (fromDb (s.inputDb));
    outGain.setTargetValue (fromDb (s.outputDb));
    mixAmt.setTargetValue (s.mix);
    bypassAmt.setTargetValue (s.bypass ? 1.0f : 0.0f);
    reverbWet.setTargetValue (v.reverbWetMax * e.reverb);
    delayWet.setTargetValue (v.delayWetMax * e.delay);

    // Guardar o sinal original para mix/bypass
    for (int ch = 0; ch < numChannels; ++ch)
        dryBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    // Parâmetros de dinâmica (o expansor atua depois do nivelador, então os limiares são relativos à voz nivelada)
    const float levelAmt  = juce::jmin (1.0f, m);
    const float gateThr   = v.gateBaseDb + v.gateSpanDb * e.clean;
    const float gateRange = v.gateRangeDb * juce::jmin (1.0f, e.clean * 2.0f);
    const float deessThr  = v.deessThrBaseDb - v.deessThrSpanDb * e.deess;
    const float compThr   = v.compThrBaseDb - v.compThrSpanDb * e.comp;
    const float compRatio = 1.5f + v.compRatioSpan * e.comp;
    const float compKnee  = 8.0f;
    const float makeup    = -compThr * (1.0f - 1.0f / compRatio) * v.makeupScale * juce::jmin (1.0f, e.comp * 3.0f);
    const float drive     = 1.0f + 4.0f * e.density;
    const float ceiling   = fromDb (v.ceilingDb);
    const float driveGain = fromDb (v.masterDriveDb * juce::jmin (1.0f, m));

    const float lvlAvg = coef (300.0f), lvlSlew = coef (250.0f);
    const float gAtk = coef (1.0f),  gRel = coef (120.0f);
    const float gOpen = coef (2.0f), gClose = coef (80.0f);
    const float dAtk = coef (0.5f),  dRel = coef (60.0f);
    const float cAtk = coef (5.0f),  cRel = coef (100.0f);
    const float limRel = coef (60.0f);
    const float delaySlew = coef (80.0f);

    static constexpr float beats[] = { 1.0f, 0.5f, 0.75f, 0.25f };
    const float bpm = (float) juce::jlimit (30.0, 300.0, s.bpm);
    const float delayTarget = juce::jmin ((float) delayBuffer.getNumSamples() - 4.0f,
                                          60.0f / bpm * beats[juce::jlimit (0, 3, s.delayDiv)] * (float) fs);
    if (delayTimeSmoothed <= 0.0f)
        delayTimeSmoothed = delayTarget;

    float inPk = 0.0f, outPk = 0.0f, maxGr = 0.0f;
    const int delaySize = delayBuffer.getNumSamples();

    for (int i = 0; i < numSamples; ++i)
    {
        float x[2];
        const float ig = inGain.getNextValue();
        if (anyRegions)
            regionFx.update (regions, s.timeSec + i / fs, s.hasTime);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            x[ch] = buffer.getSample (ch, i) * ig;
            inPk = juce::jmax (inPk, std::abs (x[ch]));
        }

        // ---------- CLEAN: corte de graves ----------
        for (int ch = 0; ch < numChannels; ++ch)
            x[ch] = hpfB.process (hpfA.process (x[ch], ch), ch);

        // ---------- Nivelador automático (deixa a voz sempre no mesmo volume) ----------
        {
            float pk = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch) pk = juce::jmax (pk, std::abs (x[ch]));
            levelEnv = pk * pk + lvlAvg * (levelEnv - pk * pk);
            const float envDb = 10.0f * std::log10 (levelEnv + 1.0e-12f);
            if (envDb > -50.0f)   // só ajusta quando há voz (não aumenta o ruído das pausas)
            {
                const float target = juce::jlimit (-6.0f, v.levelMaxGainDb, v.levelTargetDb - 3.0f - envDb) * levelAmt;
                levelGainDb = target + lvlSlew * (levelGainDb - target);
            }
            const float g = fromDb (levelGainDb);
            for (int ch = 0; ch < numChannels; ++ch) x[ch] *= g;
        }

        // ---------- CLEAN: redutor de ruído (expansor) ----------
        float lvl = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch) lvl = juce::jmax (lvl, std::abs (x[ch]));
        follow (gateEnv, lvl, gAtk, gRel);
        {
            const float envDb = toDb (gateEnv);
            const float target = envDb < gateThr ? juce::jmax ((envDb - gateThr) * 1.5f, -gateRange) : 0.0f;
            gateGainDb = target > gateGainDb ? target + gOpen * (gateGainDb - target)
                                             : target + gClose * (gateGainDb - target);
            const float g = fromDb (gateGainDb);
            for (int ch = 0; ch < numChannels; ++ch) x[ch] *= g;
        }

        // ---------- TUNE: afinação automática ----------
        if (tuneOn)
        {
            if (anyRegions)
            {
                tuner.setParams (juce::jmax (e.tune, regionFx.robotAmount()), s.tuneKey);
                tuner.setShift (regionFx.pitchSemis());
            }
            tuner.process (x, numChannels);
        }

        // ---------- CLEAN: de-esser ----------
        {
            float hi[2];
            float mono = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                hi[ch] = deessHP.process (x[ch], ch);
                mono += x[ch];
            }
            mono /= (float) numChannels;

            const float side = std::abs (deessBP.process (mono, 0));
            follow (deessEnv, side, dAtk, dRel);

            float gr = 0.0f;
            if (e.deess > 0.001f)
            {
                const float over = toDb (deessEnv) - deessThr;
                gr = over > 0.0f ? juce::jmin (over * 0.75f, 12.0f) : 0.0f;
            }
            deessGrDb = gr > deessGrDb ? gr : gr + dRel * (deessGrDb - gr);
            const float g = fromDb (-deessGrDb);
            for (int ch = 0; ch < numChannels; ++ch)
                x[ch] -= hi[ch] * (1.0f - g);
        }

        // ---------- TONE ----------
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float val = clarityCut.process (x[ch], ch);
            val = warmShelf.process (val, ch);
            val = presencePeak.process (val, ch);
            x[ch] = airShelf.process (val, ch);
        }

        // ---------- CONTROL: compressor ----------
        float compGr = 0.0f;
        {
            float pk = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch) pk = juce::jmax (pk, std::abs (x[ch]));
            follow (compEnv, pk, cAtk, cRel);

            if (e.comp > 0.001f)
            {
                const float over = toDb (compEnv) - compThr;
                const float slope = 1.0f / compRatio - 1.0f;
                float grDb;
                if (2.0f * over < -compKnee)            grDb = 0.0f;
                else if (2.0f * std::abs (over) <= compKnee)
                {
                    const float t = over + compKnee * 0.5f;
                    grDb = slope * t * t / (2.0f * compKnee);
                }
                else                                     grDb = slope * over;

                compGr = -grDb;
                const float g = fromDb (grDb + makeup);
                for (int ch = 0; ch < numChannels; ++ch) x[ch] *= g;
            }
        }

        // ---------- CONTROL: densidade (saturação suave) ----------
        if (e.density > 0.001f)
        {
            const float norm = 1.0f / drive;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float sat = std::tanh (x[ch] * drive) * norm;
                x[ch] += e.density * (sat - x[ch]);
            }
        }

        maxGr = juce::jmax (maxGr, compGr + deessGrDb);

        // ---------- efeitos por trecho: rádio / telefone ----------
        if (anyRegions)
            regionFx.colour (x, numChannels);

        // ---------- SPACE: envio para reverb e delay ping-pong ----------
        delayTimeSmoothed = delayTarget + delaySlew * (delayTimeSmoothed - delayTarget);
        const float rw = reverbWet.getNextValue();
        const float dw = delayWet.getNextValue();

        float delayed[2] = { 0.0f, 0.0f };
        for (int ch = 0; ch < numChannels; ++ch)
            delayed[ch] = readDelay (ch, delayTimeSmoothed);
        float delayedOut[2] = { delayed[0], delayed[1] };
        if (numChannels == 2)
        {
            const float mid = 0.5f * (delayed[0] + delayed[1]);
            for (int ch = 0; ch < 2; ++ch) delayedOut[ch] = mid + v.delayWidth * (delayed[ch] - mid);
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            reverbBuffer.setSample (ch, i, reverbSendHP.process (x[ch], ch) * (rw + (anyRegions ? regionFx.reverbSend() * 0.9f : 0.0f)));

            const int other = numChannels == 2 ? 1 - ch : ch;
            float fb = delayLP.process (delayHP.process (delayed[other], ch), ch);
            const float input = (ch == 0 || numChannels == 1) ? x[ch] : 0.0f;   // ping-pong começa na esquerda
            delayBuffer.setSample (ch, delayWritePos, input + v.delayFeedback * fb);

            x[ch] += delayedOut[ch] * dw;
        }
        if (anyRegions)
            regionFx.echo (x, numChannels, s.bpm);
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.setSample (ch, i, x[ch]);

        delayWritePos = (delayWritePos + 1) % delaySize;
    }

    // ---------- SPACE: reverb ----------
    if (numChannels == 2)
        reverb.processStereo (reverbBuffer.getWritePointer (0), reverbBuffer.getWritePointer (1), numSamples);
    else
        reverb.processMono (reverbBuffer.getWritePointer (0), numSamples);

    for (int ch = 0; ch < numChannels; ++ch)
        buffer.addFrom (ch, 0, reverbBuffer, ch, 0, numSamples);

    // ---------- MASTER: mix, saída, limitador, bypass ----------
    for (int i = 0; i < numSamples; ++i)
    {
        const float mx = mixAmt.getNextValue();
        const float og = outGain.getNextValue();
        const float bp = bypassAmt.getNextValue();

        float y[2];
        float pk = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float dry = dryBuffer.getSample (ch, i);
            y[ch] = (dry * (1.0f - mx) + buffer.getSample (ch, i) * mx * driveGain) * og;
            pk = juce::jmax (pk, std::abs (y[ch]));
        }

        // limitador de pico (ataque instantâneo)
        if (pk * limiterGain > ceiling) limiterGain = ceiling / pk;
        else                            limiterGain = 1.0f + limRel * (limiterGain - 1.0f);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float wet = juce::jlimit (-ceiling, ceiling, y[ch] * limiterGain);
            const float out = wet * (1.0f - bp) + dryBuffer.getSample (ch, i) * bp;
            buffer.setSample (ch, i, out);
            outPk = juce::jmax (outPk, std::abs (out));
        }
    }

    inputPeak.store (inPk);
    outputPeak.store (outPk);
    reductionDb.store (s.bypass ? 0.0f : maxGr);
}
