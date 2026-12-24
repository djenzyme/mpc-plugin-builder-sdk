// Cow.h - one cow: a small vocal tract model that moos at the pitch you play.
//
//   glottal pulse (vocal folds) + breath noise
//        -> spectral tilt -> nasal notch + closed-mouth low-pass ("mmm")
//        -> five formant resonators in series (the throat and mouth) -> level
//   The first "mmm" has a path of its own: lips shut, sound through the nose (two nasal resonances and a notch).
//
// M-OO: a steady hum through the nose, then the lips POP open (about 15 ms) onto "oo", and the mouth opens on to "aw".
// The pop matters: if the mouth glides open instead, the ear hears "woo". The mouth value also moves the jaw on screen.
// The six cows differ in throat size, formants, pulse shape, roughness, breath, bleat, pitch curve and timing, so they
// are different voices, not one voice repitched.
//
// SPDX-License-Identifier: MIT
#ifndef MOOZIC_COW_H
#define MOOZIC_COW_H

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace moo {

constexpr int kNumCows = 6;
constexpr int kNumFormants = 5;
constexpr int kTick = 32;              // samples between control updates
constexpr float kPi = 3.14159265f;

struct Breed
{
    const char* name;
    float closed[kNumFormants];        // formants with the mouth shut, Hz
    float open[kNumFormants];          // ... and wide open
    float width;                       // formant bandwidth factor (big = duller, more breathy)
    float openQuotient;                // how long the vocal folds stay open each cycle (small = brighter, tighter)
    float tiltHz;                      // source brightness
    float growl, breath;               // built-in roughness and air, 0..1
    float bleatHz, bleat;              // fast amplitude wobble of a calf
    float vibHz, vib;                  // slow pitch wobble, semitones
    float scoop, fall;                 // how strongly it slides up into a note and drops at the end
    float hum;                         // length of the first "mmm", factor
    float crack;                       // voice break just after the mouth opens, semitones
    float home;                        // favourite MIDI note (Cast = Range)
    float pan;                         // where it stands on the screen, -1..1
};

// Order = the Cow parameter and the pictures in assets/. Do not reorder.
static const Breed kBreeds[kNumCows] = {
    // Daisy: the classic black and white dairy cow, a round "mooo"
    {"Daisy",   {235, 640, 1210, 1780, 2450}, {500,  930, 1500, 2150, 2900}, 1.0f, 0.62f, 1500, 0.10f, 0.10f, 0.0f, 0.00f, 4.6f, 0.10f, 1.0f, 1.0f, 1.0f,  0.0f, 55, -0.15f},
    // Barry: a huge black bull, deep and rough
    {"Barry",   {165, 470,  900, 1350, 1850}, {345,  680, 1120, 1600, 2150}, 0.9f, 0.50f, 1000, 0.55f, 0.16f, 0.0f, 0.00f, 3.4f, 0.06f, 0.6f, 1.5f, 1.2f,  0.0f, 38, -0.75f},
    // Hamish: a shaggy Highland, nasal and buzzy, with a bagpipe edge
    {"Hamish",  {260, 880, 1330, 2050, 2700}, {430, 1280, 1720, 2450, 3200}, 0.6f, 0.36f, 2600, 0.30f, 0.05f, 0.0f, 0.00f, 5.4f, 0.16f, 1.6f, 0.6f, 1.0f,  0.0f, 46, -0.42f},
    // Clover: a small brown Jersey, soft and airy, more "ooo" than "aaw"
    {"Clover",  {270, 700, 1420, 2150, 2900}, {400,  790, 1650, 2500, 3300}, 1.7f, 0.78f,  900, 0.02f, 0.42f, 0.0f, 0.00f, 4.0f, 0.18f, 0.8f, 0.8f, 1.15f,  0.0f, 62,  0.12f},
    // Dot: a calf, short throat and a wobbly bleat
    {"Dot",     {390, 1080, 1950, 2900, 3800}, {860, 1620, 2500, 3500, 4500}, 1.0f, 0.55f, 2800, 0.12f, 0.14f, 8.5f, 0.38f, 6.5f, 0.22f, 1.8f, 1.7f, 0.8f, 0.0f, 71,  0.30f},
    // Mildred: an old girl whose voice cracks halfway through
    {"Mildred", {250, 590, 1290, 1830, 2600}, {640, 1130, 1690, 2320, 3050}, 0.8f, 0.45f, 1900, 0.34f, 0.24f, 0.0f, 0.00f, 5.9f, 0.34f, 1.3f, 2.0f, 1.0f,  5.0f, 50,  0.74f},
};

// Level trims so every cow is about as loud at every pitch: notes 24, 26 ... 96 (measured by tests/calibrate.cpp).
#include "Levels.h"

struct Settings                        // the knobs, read once per block
{
    float size = 0.0f;                 // -1 calf-sized throat .. +1 enormous
    float mouth = 0.75f;               // how far it opens, 0..1
    float growl = 0.0f, breath = 0.0f; // added to the cow's own, 0..1
    float hum = 0.12f;                 // s
    float swoop = 2.0f;                // semitones
    float wobble = 0.3f;               // semitones, mod wheel included
    float tail = 0.35f;                // s
    float glide = 0.06f;               // s
    float bend = 0.0f;                 // semitones: tune and pitch bend
    bool autoLevel = true, onlyHum = false, onlyVowel = false;   // changed only while calibrating
};

inline float semis(float st) { return std::exp2(st * (1.0f / 12.0f)); }

class Cow
{
public:
    int note = -1;                     // the note it is singing, -1 when released
    uint32_t order = 0;                // for stealing the oldest
    bool held = false;                 // the key is down (or the sustain pedal holds it)
    bool sustained = false;            // key up, held by the pedal
    float autoOff = 0.0f;              // seconds left in Play = Full, 0 = follow the key

    void init(int index, float sampleRate)
    {
        b_ = &kBreeds[index]; index_ = index; sr_ = sampleRate; dt_ = kTick / sampleRate;
        rng_ = 0x9E3779B9u * (uint32_t)(index + 1) + 12345u;
        kill();
    }

    void kill()
    {
        note = -1; held = sustained = false; autoOff = 0.0f; active_ = releasing_ = false;
        amp_ = mouth_ = 0.0f; age_ = rel_ = delay_ = 0.0f; left_ = 0;
        for (int i = 0; i < kNumFormants; ++i) y1_[i] = y2_[i] = 0.0f;
        tilt_ = shut_ = last_ = nz1_ = nz2_ = 0.0f; for (int i = 0; i < 2; ++i) n1_[i] = n2_[i] = 0.0f;
        q1_ = q2_ = 0.0f; nasal_ = shown_ = 1.0f; rehum_ = 0.0f; phase_ = 0.0f; odd_ = false; jitter_ = 0.0f; gain_ = gainStep_ = 0.0f; power_ = rms_ = 0.0f; level_ = 1.0f;
    }

    bool active() const { return active_; }
    bool releasing() const { return releasing_; }
    float mouth() const { return active_ && delay_ <= 0.0f && nasal_ < 0.5f ? mouth_ : 0.0f; }     // for the screen

    // legato: keep singing and slide to the new note (Solo)
    void moo(int n, float velocity, bool legato, float delay = 0.0f, float detune = 0.0f)
    {
        const bool running = active_ && !releasing_;
        note = n; velocity_ = velocity; target_ = (float)n; detune_ = detune;
        releasing_ = false; rel_ = 0.0f; held = true; sustained = false;
        if (legato && running) { rehum_ = 0.075f; return; }   // a quick "m" between notes
        if (!active_) { rms_ = 0.02f; level_ = 1.0f; amp_ = 0.0f; pitch_ = target_; mouth_ = 0.0f; left_ = 0; delay_ = delay; }
        else delay_ = 0.0f;
        if (!legato) pitch_ = target_;
        active_ = true; age_ = 0.0f; rehum_ = 0.0f; nasal_ = 1.0f;
    }

    void release() { if (active_ && !releasing_) { releasing_ = true; rel_ = 0.0f; } note = -1; held = sustained = false; autoOff = 0.0f; }

    // Adds the cow to out (mono).
    void render(float* out, int n, const Settings& s)
    {
        if (!active_) return;
        int i = 0;
        while (i < n)
        {
            if (left_ <= 0) { control(s); left_ = kTick; if (!active_) return; }
            const int m = std::min(left_, n - i);
            if (delay_ <= 0.0f) samples(out + i, m);
            i += m; left_ -= m;
        }
    }

private:
    float noise() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return (float)(int32_t)rng_ * 4.6566e-10f; }

    // Every kTick samples: pitch curve, mouth, formants, level.
    void control(const Settings& s)
    {
        if (delay_ > 0.0f) { delay_ -= dt_; return; }
        age_ += dt_;
        if (autoOff > 0.0f) { autoOff -= dt_; if (autoOff <= 0.0f) release(); }
        const float vel = velocity_;

        // --- pitch: glide, scoop up into the note, wobble, voice crack, drop at the end
        pitch_ += (target_ - pitch_) * (s.glide < 0.004f ? 1.0f : 1.0f - std::exp(-dt_ / (s.glide * 0.4f)));
        const float hum = s.hum * b_->hum * (1.2f - 0.4f * vel);
        float p = pitch_ + s.bend + detune_ - 1.3f * s.swoop * b_->scoop * std::exp(-age_ / (0.08f + hum * 0.8f));
        vibPhase_ += b_->vibHz * dt_; if (vibPhase_ >= 1.0f) vibPhase_ -= 1.0f;
        const float vibIn = std::min(1.0f, age_ * 1.6f);
        p += std::sin(2.0f * kPi * vibPhase_) * vibIn * (b_->vib * 0.5f + s.wobble);
        if (b_->crack > 0.0f)
        {
            const float t = age_ - hum - 0.16f;
            if (t > 0.0f && t < 0.11f) p += b_->crack * std::sin(kPi * t / 0.11f) * std::min(1.0f, s.swoop * 0.4f);
        }
        const float growl = std::min(1.0f, b_->growl + s.growl);
        jitter_ += (noise() * (0.10f + growl * 0.55f) - jitter_) * 0.25f;            // unsteady vocal folds
        p += jitter_;

        // --- mouth
        // Lips shut: hum through the nose while the mouth behind them is already shaped for "oo".
        if (rehum_ > 0.0f) rehum_ -= dt_;
        const bool shutLips = !releasing_ && (age_ < hum || (rehum_ > 0.0f && hum > 0.02f)) && !s.onlyVowel;
        nasal_ += ((shutLips || s.onlyHum ? 1.0f : 0.0f) - nasal_) * (1.0f - std::exp(-dt_ / (shutLips ? 0.010f : 0.005f)));
        float target = shutLips ? std::min(0.30f, s.mouth) : s.mouth * (0.72f + 0.28f * vel) * (0.82f + 0.18f * std::exp(-(age_ - hum) * 1.3f));
        float tau = shutLips ? 0.012f : 0.075f;
        float level = 1.0f;
        if (releasing_)
        {
            rel_ += dt_;
            const float len = std::max(0.03f, s.tail), u = rel_ / len;
            if (u >= 1.0f && amp_ < 1e-4f) { active_ = false; releasing_ = false; note = -1; return; }
            p -= s.swoop * b_->fall * 0.9f * std::min(1.0f, u) * std::min(1.0f, u);
            target = 0.0f; tau = len * 0.33f;
            level = u >= 1.0f ? 0.0f : 1.0f - u * u;
        }
        mouth_ += (std::max(0.0f, target) - mouth_) * (1.0f - std::exp(-dt_ / tau));
        amp_ += (level - amp_) * (1.0f - std::exp(-dt_ / (releasing_ ? 0.012f : 0.010f)));

        // --- the source
        const float midi = std::min(108.0f, std::max(12.0f, p));
        const float f0 = 440.0f * semis(midi - 69.0f);
        inc_ = f0 / sr_;
        oq_ = b_->openQuotient; invOq_ = 1.0f / oq_;
        tiltK_ = 1.0f - std::exp(-2.0f * kPi * std::max(b_->tiltHz * 1.7f, f0 * 1.5f) * (0.6f + 0.7f * vel) / sr_);
        sub_ = growl * 0.62f;                                                        // every other pulse is weaker
        breath_ = 0.55f * std::min(1.0f, b_->breath + s.breath);
        voice_ = 1.0f - 0.55f * s.breath;

        // --- the throat. The first formant never falls below the note, or high notes would vanish.
        const float scale = semis(-7.0f * s.size);
        for (int k = 0; k < kNumFormants; ++k)
        {
            float f = (b_->closed[k] + (b_->open[k] - b_->closed[k]) * mouth_) * scale;
            const float floor = f0 * (k == 0 ? 1.04f : 1.04f + 0.9f * k);
            f = std::min(std::max(f, floor), sr_ * (0.36f + 0.02f * k));
            const float bw = (45.0f + f * 0.055f) * b_->width * (1.35f - 0.35f * mouth_);
            const float r = std::exp(-kPi * bw / sr_);
            c_[k] = -r * r;
            bq_[k] = 2.0f * r * std::cos(2.0f * kPi * f / sr_);
            a_[k] = 1.0f - bq_[k] - c_[k];
        }
        const float shut = std::max(0.0f, 1.0f - mouth_ * 3.0f);                      // 1 = lips together
        const float cutoff = (700.0f + 9000.0f * mouth_ * mouth_ + 1500.0f * mouth_) * scale + f0 * 2.5f;
        shutK_ = 1.0f - std::exp(-2.0f * kPi * std::min(cutoff, sr_ * 0.4f) / sr_);
        const float nf = std::max(760.0f * scale, f0 * 1.5f);                         // the nose's notch
        nzB_ = -2.0f * 0.97f * std::cos(2.0f * kPi * std::min(nf, sr_ * 0.4f) / sr_) * shut;
        nzC_ = 0.9409f * shut;
        nzA_ = 1.0f / std::max(0.05f, 1.0f + nzB_ + nzC_);                              // unity gain at the bottom

        // --- the nose: a low hum near 250 Hz, a weak second resonance, a notch between them
        const float nose = std::sqrt(b_->closed[0] / 235.0f) * scale;
        const float nfreq[2] = {std::max(250.0f * nose, f0 * 1.04f), std::max(1050.0f * nose, f0 * 2.2f)}, nbw[2] = {70.0f, 190.0f};
        for (int k = 0; k < 2; ++k)
        {
            const float r = std::exp(-kPi * nbw[k] / sr_);
            nc_[k] = -r * r; nb_[k] = 2.0f * r * std::cos(2.0f * kPi * std::min(nfreq[k], sr_ * 0.4f) / sr_); na_[k] = 1.0f - nb_[k] - nc_[k];
        }
        qb_ = -2.0f * 0.97f * std::cos(2.0f * kPi * std::min(std::max(650.0f * nose, f0 * 1.6f), sr_ * 0.4f) / sr_);
        qa_ = 1.0f / std::max(0.05f, 1.0f + qb_ + 0.9409f);

        bite_ = 0.04f + 0.5f * mouth_;

        // --- level
        const float pos = std::min(35.999f, std::max(0.0f, (midi - 24.0f) * 0.5f));
        const int ip = (int)pos;
        auto table = [&](const float (*t)[37]) { return t[index_][ip] + (t[index_][ip + 1] - t[index_][ip]) * (pos - ip); };
        const float trim = table(kLevels);
        humGain_ = s.onlyHum ? 1.0f / trim : 0.62f * table(kHumLevels) / trim;                 // the hum sits a little below the vowel
        bleatPhase_ += b_->bleatHz * dt_; if (bleatPhase_ >= 1.0f) bleatPhase_ -= 1.0f;
        const float bleat = 1.0f - b_->bleat * (0.5f + 0.5f * std::sin(2.0f * kPi * bleatPhase_)) * std::min(1.0f, age_ * 4.0f);
        // A gentle automatic level: Size, Mouth and Growl move the loudness far less than the raw throat would.
        rms_ += (power_ * (1.0f / kTick) - rms_) * 0.03f; power_ = 0.0f;
        if (s.autoLevel && age_ > 0.02f)
        {
            const float now = std::sqrt(rms_) * trim, want = 0.12f * (nasal_ > 0.5f ? 0.62f : 0.45f + 0.55f * std::min(1.0f, mouth_ * 2.0f));
            const float fix = std::min(3.5f, std::max(0.35f, std::pow(want / std::max(now, 1e-5f), 0.6f)));
            level_ += (fix - level_) * 0.03f;
        }
        const float g = amp_ * trim * level_ * bleat * (0.35f + 0.65f * vel * vel);
        gainStep_ = (g - gain_) / kTick;
    }

    void samples(float* out, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            phase_ += inc_;
            if (phase_ >= 1.0f) { phase_ -= 1.0f; odd_ = !odd_; cycle_ = odd_ ? 1.0f - sub_ : 1.0f + 0.25f * sub_; }
            // Derivative of a glottal pulse (2x - 3x^2 while the folds are open), with its snap shut band-limited.
            float src = 0.0f;
            const float x = phase_ * invOq_;
            if (x < 1.0f) src = 2.0f * x - 3.0f * x * x;
            const float d = phase_ - oq_;
            if (d < 0.0f && d > -inc_) { const float t = d / inc_ + 1.0f; src += 0.5f * t * t; }
            else if (d >= 0.0f && d < inc_) { const float t = 1.0f - d / inc_; src -= 0.5f * t * t; }
            const float air = noise() * breath_ * (x < 1.0f ? 1.0f : 0.35f);
            tilt_ += tiltK_ * (src * cycle_ * voice_ + air * 0.5f - tilt_);
            const float in = tilt_ + 0.45f * air;
            float v = nzA_ * (in + nzB_ * nz1_ + nzC_ * nz2_);
            nz2_ = nz1_; nz1_ = in;
            for (int k = 0; k < kNumFormants; ++k)
            {
                const float y = a_[k] * v + bq_[k] * y1_[k] + c_[k] * y2_[k];
                y2_[k] = y1_[k]; y1_[k] = y; v = y;
            }
            v += in * bite_;                                                         // stands in for the formants above these five
            const float edge = v + 4.5f * (v - last_);                              // sound leaves the mouth brighter
            last_ = v;
            shut_ += shutK_ * (edge - shut_);
            // the nose
            const float nq = qa_ * (in + qb_ * q1_ + 0.9409f * q2_); q2_ = q1_; q1_ = in;
            const float n1 = na_[0] * nq + nb_[0] * n1_[0] + nc_[0] * n2_[0]; n2_[0] = n1_[0]; n1_[0] = n1;
            const float n2 = na_[1] * n1 + nb_[1] * n1_[1] + nc_[1] * n2_[1]; n2_[1] = n1_[1]; n1_[1] = n2;
            shown_ += 0.02f * (nasal_ - shown_);                                       // smooths the control steps
            const float mix = (shut_ + shown_ * ((n2 + 0.02f * in) * humGain_ - shut_));
            gain_ += gainStep_;
            power_ += mix * mix;
            out[i] += mix * gain_;
        }
    }

    const Breed* b_ = &kBreeds[0];
    int index_ = 0;
    float sr_ = 44100.0f, dt_ = kTick / 44100.0f;
    uint32_t rng_ = 1;
    bool active_ = false, releasing_ = false, odd_ = false;
    int left_ = 0;
    float velocity_ = 1.0f, target_ = 60.0f, pitch_ = 60.0f, detune_ = 0.0f;
    float age_ = 0.0f, rel_ = 0.0f, delay_ = 0.0f, rehum_ = 0.0f, nasal_ = 1.0f, shown_ = 1.0f, humGain_ = 1.0f;
    float amp_ = 0.0f, mouth_ = 0.0f, vibPhase_ = 0.0f, bleatPhase_ = 0.0f, jitter_ = 0.0f;
    float phase_ = 0.0f, inc_ = 0.001f, oq_ = 0.6f, invOq_ = 1.6f, sub_ = 0.0f, cycle_ = 1.0f, breath_ = 0.0f, voice_ = 1.0f;
    float tilt_ = 0.0f, tiltK_ = 0.1f, shut_ = 0.0f, shutK_ = 0.1f, last_ = 0.0f, bite_ = 0.0f, nz1_ = 0.0f, nz2_ = 0.0f, nzA_ = 1.0f, nzB_ = 0.0f, nzC_ = 0.0f;
    float a_[kNumFormants] = {}, bq_[kNumFormants] = {}, c_[kNumFormants] = {}, y1_[kNumFormants] = {}, y2_[kNumFormants] = {};
    float na_[2] = {}, nb_[2] = {}, nc_[2] = {}, n1_[2] = {}, n2_[2] = {}, qa_ = 1.0f, qb_ = 0.0f, q1_ = 0.0f, q2_ = 0.0f;
    float gain_ = 0.0f, gainStep_ = 0.0f, power_ = 0.0f, rms_ = 0.0f, level_ = 1.0f;
};

} // namespace moo
#endif
