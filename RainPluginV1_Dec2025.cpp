// Fill out your copyright notice in the Description page of Project Settings.


#include "RainPluginV1_Dec2025.h"

#pragma once

#include "CoreMinimal.h"
#include "AudioMixer.h"
#include <random>
#include <algorithm>

// Include your Klang header
#include <klang.h>

using namespace klang::optimised;

// ---------------------------------------------------
// Rain Generator Procedural Audio for Unreal
// ---------------------------------------------------

class FRainGen : public Audio::ISoundGenerator
{
public:
    FRainGen()
    {
        // Initialize controls
        Gain = 0.5f;
        BandMult = 1.0f;
        DropFreq = 10.0f;
        DropGain = 0.5f;
        Band1Gain = 1.0f;
        Band2Gain = 1.0f;
        Band3Gain = 1.0f;
        DropLength = 0.05f;

        // Initialize droplets
        for (int i = 0; i < NumDroplets; i++)
        {
            Droplets[i] = new RainDroplet();
        }

        // Initialize RNG
        RNG.seed(std::random_device{}());
        GaussianDist = std::normal_distribution<float>(1000.f, 500.f);

        // Setup noise generator
        NoiseGenInstance.set(BandMult, Band1Gain, Band2Gain, Band3Gain);
    }

    virtual ~FRainGen()
    {
        for (int i = 0; i < NumDroplets; i++)
        {
            delete Droplets[i];
        }
    }

    // ---------------------------------------------------
    // Controls (thread-safe, updated by game thread)
    // ---------------------------------------------------
    float Gain;
    float BandMult;
    float DropFreq;      // Chance per sample [0-100000]
    float DropGain;
    float Band1Gain;
    float Band2Gain;
    float Band3Gain;
    float DropLength;

    // ---------------------------------------------------
    // ISoundGenerator interface
    // ---------------------------------------------------
    virtual void Init(const FSoundGeneratorInitParams& InitParams) override
    {
        SampleRate = InitParams.SampleRate;
    }

    virtual void OnGenerateAudio(float* OutAudio, int32 NumSamples) override
    {
        for (int32 SampleIndex = 0; SampleIndex < NumSamples; SampleIndex++)
        {
            float SampleValue = 0.0f;

            // Update noise generator per buffer
            NoiseGenInstance.set(BandMult, Band1Gain, Band2Gain, Band3Gain);
            NoiseGenInstance.process();
            float NoiseOut = NoiseGenInstance.out;

            // Process droplets
            for (int i = 0; i < NumDroplets; i++)
            {
                // Random chance to trigger droplet
                if ((RNG() % 100000) < DropFreq)
                {
                    float randomFreq = GenerateGaussianFreq();
                    Droplets[i]->set(randomFreq, DropLength);
                    Droplets[i]->prepare();
                }

                Droplets[i]->process();
                SampleValue += Droplets[i]->out * DropGain;
            }

            // Mix noise
            SampleValue += NoiseOut * Gain;

            // Clamp to [-1, 1]
            OutAudio[SampleIndex] = FMath::Clamp(SampleValue, -1.0f, 1.0f);
        }
    }

private:
    // ---------------------------------------------------
    // Internal DSP components
    // ---------------------------------------------------
    static constexpr int NumDroplets = 6;

    // Droplet generator
    struct RainDroplet : public klang::optimised::Generator
    {
        Sine Osc;
        ADSR AmpEnv;
        Envelope PitchEnv;

        float PitchEnvAmount;
        float AmpEnvAmount;

        void set(float Frequency, float AmpDuration)
        {
            Osc(Frequency);
            PitchEnv = { { 0, 0 }, { 0.5f, 40.f }, { 0.6f, 0.f } };
            AmpEnv(0.001f, AmpDuration, 0.f, 0.25f);
        }

        void prepare() {}

        void process()
        {
            PitchEnvAmount = PitchEnv++;
            AmpEnvAmount = AmpEnv++;

            out = (Osc + (PitchEnvAmount * PitchEnvAmount * PitchEnvAmount)) *
                (AmpEnvAmount * AmpEnvAmount * AmpEnvAmount);
        }
    };

    RainDroplet* Droplets[NumDroplets];

    // Noise generator
    struct NoiseGen : public klang::optimised::Generator
    {
        Noise NoiseGenInstance;
        BPF Bp0, Bp1, Bp2;
        LPF ModCut;
        Noise Modulator;

        float freqBand0, freqBand1, freqBand2;
        float BandMult, B0Gain, B1Gain, B2Gain;

        void set(float bandMult, float b0Gain, float b1Gain, float b2Gain)
        {
            BandMult = bandMult;
            B0Gain = b0Gain;
            B1Gain = b1Gain;
            B2Gain = b2Gain;
            ModCut.set(5, 0);
        }

        void process()
        {
            Modulator >> ModCut;

            freqBand0 = (300.f * BandMult) + (ModCut * 200.f);
            freqBand1 = (2000.f * BandMult) + (ModCut * 200.f);
            freqBand2 = (5000.f * BandMult) + (ModCut * 200.f);

            Bp0.set(freqBand0, 2);
            Bp1.set(freqBand1, 2);
            Bp2.set(freqBand2, 2);

            (NoiseGenInstance * param(B0Gain)) >> Bp0;
            (NoiseGenInstance * param(B1Gain)) >> Bp1;
            (NoiseGenInstance * param(B2Gain)) >> Bp2;

            out = Bp0 + Bp1 + Bp2;
        }
    };

    NoiseGen NoiseGenInstance;

    // ---------------------------------------------------
    // Random Gaussian frequency
    // ---------------------------------------------------
    std::mt19937 RNG;
    std::normal_distribution<float> GaussianDist;

    float GenerateGaussianFreq()
    {
        float Num = GaussianDist(RNG);
        return FMath::Clamp(Num, 500.f, 3000.f);
    }

    // Sample rate
    float SampleRate = 48000.f;
};

