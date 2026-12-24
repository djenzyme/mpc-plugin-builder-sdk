// Plays notes and prints what the MPC's screen would be told: one digit per cow every 0.1 s (0 = not there, 5 = mouth
// shut, 9 = wide open). Order: Daisy Barry Hamish Clover Dot Mildred.
//   g++ -O2 -std=c++17 -Iframework -Iplugins/Moozic/src -o /tmp/screen plugins/Moozic/tests/screen.cpp && /tmp/screen
#include "../src/Moozic.cpp"
#include <cstdio>
static int calls = 0, badThreadIndex = 0;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32 i, VstIntPtr, void*, float)
{ if (op == audioMasterAutomate) { ++calls; if (i < kShowSolo) ++badThreadIndex; } return 0; }
int main()
{
    int failures = 0;
    for (int herd = 0; herd < 2; ++herd)
    {
        Moozic m; AEffect e{}; m.effect_ = &e; m.host_ = host; calls = 0;
        m.set(kHerd, (float)herd); m.prepare(44100, 128);
        float l[128], r[128]; float* out[2] = {l, r};
        printf("%s\n", herd ? "HERD: chord 0.5-1.5 s, one more note 2.0-2.6 s" : "SOLO: note 0.5-1.5 s, then Soloist = Barry at 3.5 s");
        int maxPerBlock = 0;
        for (int b = 0; b < 2400; ++b)
        {
            const float t = b * 128 / 44100.0f; auto at = [&](float x) { return t >= x && t - 128 / 44100.0f < x; };
            std::vector<MidiEvent> ev;
            if (at(0.5f)) for (int n : {48, 55, 60, 64}) if (herd || n == 48) ev.push_back(MidiEvent::noteOn(0, n, 110));
            if (at(1.5f)) for (int n : {48, 55, 60, 64}) if (herd || n == 48) ev.push_back(MidiEvent::noteOff(0, n));
            if (herd && at(2.0f)) ev.push_back(MidiEvent::noteOn(0, 67, 110));
            if (herd && at(2.6f)) ev.push_back(MidiEvent::noteOff(0, 67));
            if (!herd && at(3.5f)) m.set(kCow, 1);
            ProcessContext c; std::memset(l, 0, sizeof l); std::memset(r, 0, sizeof r);
            c.outputs = out; c.numOutputs = 2; c.numFrames = 128; c.midi = ev.data(); c.numMidiEvents = (int)ev.size();
            const int before = calls; m.process(c); maxPerBlock = std::max(maxPerBlock, calls - before);
            if (b % 34 == 0) { printf("%4.1f s ", t); for (int k = 0; k < 6; ++k) printf("%d", m.getInt((herd ? kShowHerd : kShowSolo) + k)); printf(b % 340 == 306 ? "\n" : "   "); }
        }
        printf("\nscreen updates: %d in 7 s, at most %d per audio block\n", calls, maxPerBlock);
        for (int k = 0; k < 6; ++k) if (herd && m.getInt(kShowHerd + k) != 0) ++failures;      // everyone has gone home
        if (!herd && (m.getInt(kShowSolo) != 0 || m.getInt(kShowSolo + 1) != 5)) ++failures;
    }
    printf("touched a real knob: %d, failures: %d\n", badThreadIndex, failures);
    return failures + badThreadIndex;
}
