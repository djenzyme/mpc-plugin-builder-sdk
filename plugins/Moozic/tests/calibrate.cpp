// Measures how loud each cow is at each pitch, humming and mooing, and writes src/Levels.h (level trims).
//   g++ -O2 -std=c++17 -o /tmp/cal tests/calibrate.cpp && /tmp/cal > /tmp/Levels.h && cp /tmp/Levels.h src/Levels.h
// Run it again after changing kBreeds. The result does not depend on the current file.
#include <cstdio>
#include <vector>
#include "../src/Cow.h"
int main()
{
    std::printf("// Written by tests/calibrate.cpp. Notes 24, 26 ... 96.\n");
    for (int hum = 0; hum < 2; ++hum)
    {
        std::printf("static const float %s[kNumCows][37] = {\n", hum ? "kHumLevels" : "kLevels");
        for (int c = 0; c < moo::kNumCows; ++c)
        {
            std::printf("    {");
            for (int k = 0; k < 37; ++k)
            {
                moo::Cow cow; cow.init(c, 44100.0f);
                moo::Settings s; s.wobble = 0; s.swoop = 0; s.autoLevel = false; s.onlyHum = hum == 1; s.onlyVowel = hum == 0;
                cow.moo(24 + 2 * k, 1.0f, false);
                std::vector<float> b(44100, 0.0f);
                cow.render(b.data(), 44100, s);
                double e = 0, lp = 0;                                  // the ear hears little below 200 Hz
                for (int i = 0; i < 44100; ++i) { lp += 0.028 * (b[i] - lp); double v = b[i] - 0.75 * lp; if (i > 15000 && i < 43000) e += v * v; }
                // a hum is rendered with its trim cancelled out, a vowel with the current one
                const double rms = std::sqrt(e / 28000) / (hum ? 1.0 : moo::kLevels[c][k]);
                std::printf("%s%.4ff", k ? ", " : "", std::min(hum ? 5.0 : 3.0, 0.11 / std::max(1e-6, rms)));
            }
            std::printf("},   // %s\n", moo::kBreeds[c].name);
        }
        std::printf("};\n");
    }
}
