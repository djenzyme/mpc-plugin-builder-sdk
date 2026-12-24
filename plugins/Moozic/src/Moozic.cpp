// Moozic - playable cows for the MPC, by gltchsqnz.
//
//   MIDI -> SOLO: one cow of your choice sings the melody (last note wins, overlapping notes glide)
//        or HERD: each note goes to a different cow, up to six at once, each with its own voice (see Cow.h)
//        -> each cow placed left to right where it stands on the screen (Spread)
//        -> VALLEY: an echo off the hill and a short outdoor reverb -> Volume -> soft limiter -> out
//
// The picture: twelve hidden parameters say which frame each cow's film strip shows (assets/cow_*.png):
//   0 = not there, 1..4 = fading in, 5 = standing with its mouth shut, 6..9 = mouth opening.
// process() moves them about 30 times a second while something changes and tells the MPC, which redraws the cow.
// The jaw follows the same "mouth" value that shapes the sound.
//
// SPDX-License-Identifier: MIT

#include "mpc_plugin.h"
#include "Cow.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

using namespace mpc;

namespace {

enum ParamIndex
{
    kVolume = 0,      // dB. Parameter 0 is nudged by the MPC on every load: harmless here.
    kHerd,            // Solo (one cow, one note) / Herd (many cows, chords)
    kCow,             // who sings in Solo
    kValley,          // echo and reverb amount, %
    // the moo itself
    kSize,            // throat size, %: calf .. giant
    kMouth,           // how wide the mouth opens, %
    kGrowl,           // roughness added to the cow's own, %
    kBreath,          // air added to the cow's own, %
    kMmm,             // ms of "mmm" before the lips pop open (0 = no m)
    kSwoop,           // semitones the voice slides up into a note, and falls at the end
    kWobble,          // vibrato, semitones (the mod wheel adds to it)
    kTail,            // ms for the mouth to close after the note ends
    // playing
    kPlay,            // Hold = as long as the key, Full = every tap is a whole moo
    kLength,          // s, for Play = Full
    kGlide,           // ms, Solo
    kTune,            // semitones
    // the herd
    kCast,            // which cow takes the next note: Turns, Range (by pitch), Random
    kStray,           // %: how loosely the herd starts and tunes
    kSpread,          // %: stereo width
    kTouch,           // %: how much velocity matters
    // hidden: the screen (only the plugin writes them)
    kShowSolo,                                   // 6 frames, one per cow, big
    kShowHerd = kShowSolo + moo::kNumCows,       // 6 frames, one per cow, in its place in the field
    kNumParams = kShowHerd + moo::kNumCows
};

constexpr float kOctave = -12.0f;      // cows sing an octave below the pad: they sound more like cows down there
constexpr int kStanding = 5, kLastFrame = 9;

PluginInfo makeInfo()
{
    PluginInfo i;
    i.name = "Moozic"; i.vendor = "gltchsqnz"; i.uniqueId = MPC_FOURCC('G', 'M', 'o', 'o');
    i.version = 1200; i.isInstrument = true; i.numInputs = 0; i.numOutputs = 2;
    return i;
}

inline float dbGain(float db) { return db <= -59.9f ? 0.0f : std::pow(10.0f, db * 0.05f); }

// Smooth and cheap; close to a straight line for normal levels, never above 1.
inline float softLimit(float x)
{
    const float a = std::fabs(x);
    if (a <= 0.6f) return x;
    const float t = (a - 0.6f) / 0.4f;
    const float y = 0.6f + 0.39f * t / (1.0f + t);
    return x < 0.0f ? -y : y;
}

// The valley: one distant echo and a small four-line reverb, both dulled by the open air.
class Valley
{
public:
    void prepare(float sr)
    {
        const float ms[4] = {61.3f, 73.9f, 89.1f, 103.7f};
        for (int i = 0; i < 4; ++i) { len_[i] = std::max(8, (int)(ms[i] * 0.001f * sr)); line_[i].assign((size_t)len_[i], 0.0f); }
        echoLen_ = (int)(0.42f * sr); echo_.assign((size_t)echoLen_, 0.0f);
        lpK_ = 1.0f - std::exp(-2.0f * moo::kPi * 2600.0f / sr);
        clear();
    }
    void clear()
    {
        for (auto& l : line_) std::fill(l.begin(), l.end(), 0.0f);
        std::fill(echo_.begin(), echo_.end(), 0.0f);
        for (int i = 0; i < 4; ++i) { pos_[i] = 0; lp_[i] = 0.0f; }
        echoPos_ = 0; echoLp_ = 0.0f; quiet_ = 1 << 30;
    }
    bool asleep() const { return quiet_ > 44100 * 4; }       // the last echo has gone
    inline void tick(float in, float& l, float& r)
    {
        quiet_ = std::fabs(in) > 1e-5f ? 0 : std::min(quiet_ + 1, 1 << 30);
        const float e = echo_[(size_t)echoPos_];
        echoLp_ += lpK_ * (e - echoLp_);
        echo_[(size_t)echoPos_] = in + echoLp_ * 0.38f;
        if (++echoPos_ >= echoLen_) echoPos_ = 0;
        float d[4];
        for (int i = 0; i < 4; ++i) { lp_[i] += lpK_ * (line_[i][(size_t)pos_[i]] - lp_[i]); d[i] = lp_[i] * 0.80f; }
        const float x = in * 0.5f + echoLp_ * 0.35f;
        const float h = (d[0] + d[1] + d[2] + d[3]) * 0.5f;                  // Householder mix: loses no energy
        for (int i = 0; i < 4; ++i) { line_[i][(size_t)pos_[i]] = x + d[i] - h; if (++pos_[i] >= len_[i]) pos_[i] = 0; }
        l = d[0] + d[2] * 0.7f - d[3] * 0.3f + echoLp_ * 0.45f;
        r = d[1] + d[3] * 0.7f - d[2] * 0.3f + echoLp_ * 0.75f;
    }
private:
    std::vector<float> line_[4], echo_;
    int len_[4] = {8, 8, 8, 8}, pos_[4] = {0, 0, 0, 0}, echoLen_ = 8, echoPos_ = 0, quiet_ = 1 << 30;
    float lp_[4] = {0, 0, 0, 0}, echoLp_ = 0.0f, lpK_ = 0.3f;
};

} // namespace

class Moozic : public Plugin
{
public:
    Moozic() : Plugin(makeInfo())
    {
        std::vector<std::string> names;
        for (const auto& b : moo::kBreeds) names.push_back(b.name);

        addParam(floatParam("volume", "Volume", -60.0f, 6.0f, -3.0f, "dB", 1, 2.2f));
        addParam(choiceParam("herd", "Cows", {"Solo", "Herd"}, 0));
        addParam(choiceParam("cow", "Soloist", names, 0));
        addParam(floatParam("valley", "Valley", 0, 100, 22, "%", 0));

        addParam(floatParam("size", "Size", -100, 100, 0, "%", 0));
        addParam(floatParam("mouth", "Mouth", 0, 100, 75, "%", 0));
        addParam(floatParam("growl", "Growl", 0, 100, 0, "%", 0));
        addParam(floatParam("breath", "Breath", 0, 100, 0, "%", 0));
        addParam(floatParam("mmm", "Mmm", 0, 600, 150, "ms", 0));
        addParam(floatParam("swoop", "Swoop", 0, 12, 2.5f, "st", 1));
        addParam(floatParam("wobble", "Wobble", 0, 2, 0.05f, "st", 2));
        addParam(floatParam("tail", "Tail", 40, 1500, 340, "ms", 0, 0.5f));

        addParam(choiceParam("play", "Play", {"Hold", "Full"}, 0));
        addParam(floatParam("length", "Length", 0.2f, 4.0f, 1.1f, "s", 1));
        addParam(floatParam("glide", "Glide", 0, 500, 70, "ms", 0));
        addParam(intParam("tune", "Tune", -24, 24, 0, "st"));

        addParam(choiceParam("cast", "Cast", {"Turns", "Range", "Random"}, 0));
        addParam(floatParam("stray", "Stray", 0, 100, 20, "%", 0));
        addParam(floatParam("spread", "Spread", 0, 100, 80, "%", 0));
        addParam(floatParam("touch", "Touch", 0, 100, 70, "%", 0));

        static const char* ids[] = {"daisy", "barry", "hamish", "clover", "dot", "mildred"};
        for (int k = 0; k < moo::kNumCows; ++k)
            addHidden(std::string("show_solo_") + ids[k], "Solo " + names[(size_t)k], k == 0 ? kStanding : 0);
        for (int k = 0; k < moo::kNumCows; ++k)
            addHidden(std::string("show_herd_") + ids[k], "Herd " + names[(size_t)k], 0);

        // Built-in programs: everything up to Touch. The hidden parameters are left alone.
        //                              vol herd cow val  size mou gro bre  mmm swp  wob   tail play len  gli tune cast str spr tch
        addProgram("Daisy",          {-3.0f, 0, 0, 22,    0, 75,  0,  0,   150, 2.5f, .05f, 340,  0, 1.1f,  70,   0, 0, 20, 80, 70});
        addProgram("The Herd",       {-3.0f, 1, 0, 28,    0, 75,  0,  0,   150, 2.5f, .05f, 380,  0, 1.1f,  70,   0, 0, 25, 85, 70});
        addProgram("Barry Bass",     {-2.0f, 0, 1,  8,   20, 65, 15,  0,   110, 1.0f, .00f, 180,  0, 1.1f,  40,   0, 0, 20, 80, 60});
        addProgram("Highland Pipes", {-4.0f, 0, 2, 30,  -10, 90,  0,  0,   90, 0.5f, .10f, 160,  0, 1.1f, 110,   0, 0, 20, 80, 30});
        addProgram("Calf Lead",      {-4.0f, 0, 4, 26,  -10, 85,  0,  0,   120, 3.0f, .12f, 220,  0, 1.1f,  60,   0, 0, 20, 80, 70});
        addProgram("Moo Choir",      {-3.0f, 1, 0, 55,   10, 55,  0, 25,  260, 1.0f, .12f, 1100, 0, 1.1f,  70,   0, 0, 35, 100, 40});
        addProgram("Milking Time",   {-3.0f, 1, 0, 24,    0, 95, 20,  0,  200, 5.0f, .10f, 520,  1, 1.2f,  70,   0, 2, 45, 100, 60});
        addProgram("Mad Mildred",    {-3.0f, 0, 5, 35,    0, 100, 45, 10,  160, 9.0f, .45f, 700,  1, 0.9f, 160,   0, 0, 20, 80, 80});
    }

    void prepare(double sampleRate, int) override
    {
        sr_ = (float)sampleRate;
        for (int k = 0; k < moo::kNumCows; ++k) cows_[k].init(k, sr_);
        valley_.prepare(sr_);
        mono_.assign(kChunk, 0.0f);
        gainK_ = 1.0f - std::exp(-1.0f / (0.012f * sr_));
        reset();
    }

    void reset() override
    {
        for (auto& c : cows_) c.kill();
        valley_.clear();
        numHeld_ = 0; soloCow_ = -1; order_ = 0; bend_ = 0.0f; wheel_ = 0.0f; pressure_ = 0.0f; pedal_ = false;
        gain_ = dbGain(get(kVolume)); send_ = get(kValley) * 0.01f;
        lastHerd_ = getInt(kHerd); lastCow_ = getInt(kCow); lastPlay_ = getInt(kPlay);
        for (auto& l : linger_) l = 0;
        quiet_ = (int)(0.3f * sr_); clock_ = 0;             // let the MPC finish loading before talking to it
    }

    void process(ProcessContext& ctx) override
    {
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        if (outL == nullptr) return;

        // Switching between Solo and Herd (or cows, or Play) lets the old moos die away.
        const int herd = getInt(kHerd), cow = getInt(kCow), play = getInt(kPlay);
        if (herd != lastHerd_ || play != lastPlay_ || (cow != lastCow_ && !herd))
        {
            for (auto& c : cows_) c.release();
            numHeld_ = 0; soloCow_ = -1;
        }
        lastHerd_ = herd; lastCow_ = cow; lastPlay_ = play;

        settings_.size = get(kSize) * 0.01f;
        settings_.mouth = clamp(get(kMouth) * 0.01f + pressure_ * 0.35f, 0.0f, 1.0f);
        settings_.growl = clamp(get(kGrowl) * 0.01f + pressure_ * 0.25f, 0.0f, 1.0f);
        settings_.breath = get(kBreath) * 0.01f;
        settings_.hum = get(kMmm) * 0.001f;
        settings_.swoop = get(kSwoop);
        settings_.wobble = get(kWobble) + wheel_ * 1.0f;
        settings_.tail = get(kTail) * 0.001f;
        settings_.glide = get(kGlide) * 0.001f;
        settings_.bend = kOctave + (float)getInt(kTune) + bend_ * 2.0f;

        const float volume = dbGain(get(kVolume)), valley = get(kValley) * 0.01f, spread = get(kSpread) * 0.01f;
        for (int k = 0; k < moo::kNumCows; ++k)
        {
            const float pan = herd ? moo::kBreeds[k].pan * spread : 0.0f;
            panL_[k] = std::sqrt(0.5f * (1.0f - pan)); panR_[k] = std::sqrt(0.5f * (1.0f + pan));
        }

        int pos = 0, ev = 0;
        while (pos < ctx.numFrames)
        {
            while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= pos) midi(ctx.midi[ev++]);
            int end = std::min(ctx.numFrames, pos + kChunk);
            if (ev < ctx.numMidiEvents) end = std::min(end, ctx.midi[ev].sampleOffset);
            render(outL + pos, outR ? outR + pos : nullptr, end - pos, volume, valley);
            pos = end;
        }
        updateScreen(ctx.numFrames);
    }

private:
    static constexpr int kChunk = 64;

    void addHidden(const std::string& id, const std::string& name, int def)
    {
        Param p = intParam(id.c_str(), name.c_str(), 0, kLastFrame, def);
        p.automatable = false;
        addParam(p);
    }

    // ---- sound ------------------------------------------------------------------------------------------------
    void render(float* l, float* r, int n, float volume, float valley)
    {
        float mixL[kChunk] = {}, mixR[kChunk] = {};
        bool singing = false;
        for (int k = 0; k < moo::kNumCows; ++k)
        {
            if (!cows_[k].active()) continue;
            singing = true;
            std::memset(mono_.data(), 0, sizeof(float) * (size_t)n);
            cows_[k].render(mono_.data(), n, settings_);
            const float pl = panL_[k] * 1.3f, pr = panR_[k] * 1.3f;
            for (int i = 0; i < n; ++i) { mixL[i] += mono_[(size_t)i] * pl; mixR[i] += mono_[(size_t)i] * pr; }
        }
        const bool wet = singing || !valley_.asleep();
        for (int i = 0; i < n; ++i)
        {
            gain_ += gainK_ * (volume - gain_);
            float a = mixL[i], b = mixR[i];
            if (wet)
            {
                send_ += gainK_ * (valley - send_);
                float vl, vr;
                valley_.tick((a + b) * 0.5f * send_, vl, vr);
                a += vl; b += vr;
            }
            a = softLimit(a * gain_); b = softLimit(b * gain_);
            if (r) { l[i] = a; r[i] = b; } else l[i] = 0.5f * (a + b);
        }
    }

    // ---- playing ----------------------------------------------------------------------------------------------
    void midi(const MidiEvent& e)
    {
        if (e.isNoteOn()) noteOn(e.note(), e.velocity());
        else if (e.isNoteOff()) noteOff(e.note());
        else if (e.isPitchBend()) bend_ = (float)e.pitchBend() / 8192.0f;
        else if (e.isAftertouch()) pressure_ = (float)e.data[1] / 127.0f;
        else if (e.isAllNotesOff()) { numHeld_ = 0; soloCow_ = -1; pedal_ = false; for (auto& c : cows_) c.release(); }
        else if (e.isController())
        {
            if (e.controller() == 1) wheel_ = (float)e.controllerValue() / 127.0f;
            else if (e.controller() == 64)
            {
                pedal_ = e.controllerValue() >= 64;
                if (!pedal_) for (auto& c : cows_) if (c.sustained) c.release();
            }
        }
    }

    float velocityOf(int v) const
    {
        const float touch = get(kTouch) * 0.01f;
        return 1.0f - touch + touch * (float)v / 127.0f;
    }

    void noteOn(int note, int vel)
    {
        const float v = velocityOf(vel);
        const float full = getInt(kPlay) == 1 ? get(kLength) : 0.0f;
        if (getInt(kHerd) == 0)
        {
            // Solo: remember the held notes so that lifting one goes back to the one before
            dropHeld(note);
            if (numHeld_ == kMaxHeld) { std::memmove(held_, held_ + 1, sizeof(int) * (kMaxHeld - 1)); --numHeld_; }
            const bool legato = numHeld_ > 0 && full == 0.0f;
            held_[numHeld_++] = note;
            soloCow_ = getInt(kCow); soloVel_ = v;
            moo::Cow& c = cows_[soloCow_];
            c.moo(note, v, legato);
            c.autoOff = full; c.order = ++order_;
            return;
        }
        const int k = cast(note);
        const float stray = get(kStray) * 0.01f;
        cows_[k].moo(note, v, false, stray * random() * 0.09f, stray * (random() - 0.5f) * 0.5f);
        cows_[k].autoOff = full > 0.0f ? full * (1.0f + stray * (random() - 0.5f) * 0.6f) : 0.0f;
        cows_[k].order = ++order_;
        lastCast_ = k;
    }

    void noteOff(int note)
    {
        if (getInt(kHerd) == 0)
        {
            const int top = numHeld_ > 0 ? held_[numHeld_ - 1] : -1;
            dropHeld(note);
            if (getInt(kPlay) == 1 || soloCow_ < 0 || note != top) return;       // Full moos finish by themselves
            moo::Cow& c = cows_[soloCow_];
            if (numHeld_ > 0) c.moo(held_[numHeld_ - 1], soloVel_, true);
            else letGo(c);
            return;
        }
        if (getInt(kPlay) == 1) return;
        for (auto& c : cows_) if (c.active() && c.held && c.note == note) letGo(c);
    }

    void letGo(moo::Cow& c)
    {
        if (pedal_) { c.held = false; c.sustained = true; }
        else c.release();
    }

    void dropHeld(int note)
    {
        int w = 0;
        for (int i = 0; i < numHeld_; ++i) if (held_[i] != note) held_[w++] = held_[i];
        numHeld_ = w;
    }

    // Which cow takes this note? A quiet one if there is one, else one that is finishing, else the oldest.
    int cast(int note)
    {
        for (int k = 0; k < moo::kNumCows; ++k) if (cows_[k].active() && cows_[k].note == note) return k;   // same pad again
        const int mode = getInt(kCast);
        const int offset = (int)(random() * 5.999f);
        int best = 0; float bestCost = 1e30f;
        for (int k = 0; k < moo::kNumCows; ++k)
        {
            const moo::Cow& c = cows_[k];
            float cost = !c.active() ? 0.0f : c.releasing() ? 1000.0f : 100000.0f - 100.0f * (float)std::min(900u, order_ - c.order);
            if (mode == 0) cost += (float)((k - lastCast_ - 1 + 2 * moo::kNumCows) % moo::kNumCows);
            else if (mode == 1) cost += std::fabs((float)(note + getInt(kTune)) - moo::kBreeds[k].home);
            else cost += (float)((k + offset) % moo::kNumCows) + (k == lastCast_ ? 10.0f : 0.0f);
            if (cost < bestCost) { bestCost = cost; best = k; }
        }
        return best;
    }

    float random() { rng_ = rng_ * 1664525u + 1013904223u; return (float)(rng_ >> 8) * (1.0f / 16777216.0f); }

    // ---- the screen -------------------------------------------------------------------------------------------
    void updateScreen(int n)
    {
        if (quiet_ > 0) { quiet_ -= n; return; }
        clock_ += n;
        const int tick = (int)(sr_ * 0.033f);
        if (clock_ < tick) return;
        clock_ -= tick; if (clock_ > tick) clock_ = 0;
        ++ticks_;

        const bool herd = getInt(kHerd) == 1;
        const int solo = getInt(kCow);
        for (int k = 0; k < moo::kNumCows; ++k)
        {
            const moo::Cow& c = cows_[k];
            if (c.active()) linger_[k] = 45;                       // stays 1.5 s after its moo ...
            else if (linger_[k] > 0) --linger_[k];
            int pose = kStanding + clamp((int)(c.mouth() * 5.2f), 0, kLastFrame - kStanding);
            if (!c.active() && linger_[k] > 0 && linger_[k] < 38 && (linger_[k] / 5) % 2 == 0) pose = kStanding + 1;   // ... chewing
            show(kShowSolo + k, !herd && k == solo ? pose : 0);    // the soloist is always in the field
            show(kShowHerd + k, herd && linger_[k] > 0 ? pose : 0);
        }
    }

    // One step per tick while fading, straight to the pose once the cow is there.
    void show(int index, int want)
    {
        const int now = getInt(index);
        int next = want;
        if (want >= kStanding && now < kStanding) next = now + 1;
        else if (want < kStanding && now > 0) { if (ticks_ % 3 != 0) return; next = std::min(now, kStanding) - 1; }   // leave slowly
        if (next == now) return;
        set(index, (float)next);
        notifyHostParameterChanged(index);
    }

    static constexpr int kMaxHeld = 16;
    float sr_ = 44100.0f;
    moo::Cow cows_[moo::kNumCows];
    moo::Settings settings_;
    Valley valley_;
    std::vector<float> mono_;
    float panL_[moo::kNumCows] = {}, panR_[moo::kNumCows] = {};
    float gain_ = 0.7f, send_ = 0.0f, gainK_ = 0.01f;
    int held_[kMaxHeld] = {}, numHeld_ = 0, soloCow_ = -1, lastCast_ = -1;
    int lastHerd_ = 0, lastCow_ = 0, lastPlay_ = 0;
    float soloVel_ = 1.0f, bend_ = 0.0f, wheel_ = 0.0f, pressure_ = 0.0f;
    bool pedal_ = false;
    uint32_t order_ = 0, rng_ = 4242, ticks_ = 0;
    int linger_[moo::kNumCows] = {}, quiet_ = 0, clock_ = 0;
};

MPC_PLUGIN_ENTRY(Moozic)
