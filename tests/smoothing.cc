// SPDX-License-Identifier: GPL-2.0-or-later
#include "smoothing.h"
#include <cassert>

using Samples = std::vector<uint8_t>;

// A vertical black stroke steps in by one pixel for the middle run.
// Check every expanded sample on both sides of a mirrored stroke.
static void check(int before, int length, int after, int top, int bottom,
                  int margin = 1) {
  const int height = margin + before + length + after;
  for (bool mirror : {false, true}) {
    Samples pixels, expected;
    for (int y = 0; y < height; ++y) {
      const int i = y - margin - before;
      const bool step = i < 0 || i >= length;
      const bool fill = !step && (i < top || i >= length - bottom);
      for (int x = 0; x < 5; ++x) {
        const int column = mirror ? 4 - x : x;
        const uint8_t ink = column < 2 + step ? 255 : 0;
        pixels.push_back(ink);
        const bool taper = fill && column == 2;
        expected.push_back(taper && !mirror ? 255 : ink);
        expected.push_back(taper && mirror ? 255 : ink);
      }
    }
    assert(smoothing::expand(pixels, 5, height) == expected);
  }
}

int main() {
  check(0, 1, 0, 0, 0);
  check(1, 2, 0, 1, 0);
  check(0, 7, 5, 0, 4);
  check(6, 7, 0, 3, 0);
  check(5, 300, 20, 4, 19);
  check(430, 820, 0, 429, 0);
  check(0, 1600, 1599, 0, 800);
  check(1200, 1000, 1200, 500, 500);
  check(0, 4200, 0, 0, 0, 0);

  // Row zero is printed but excluded from both measurements.
  check(1, 2, 0, 1, 0, 0);
  check(1, 3, 0, 0, 0, 0);
  check(5, 30, 0, 3, 0, 0);
  check(0, 6, 10, 0, 2, 0);

  // Only a single-row step fills a notch leading into a narrow channel.
  Samples notch = {0, 0, 0, 255, 255, 0, 255, 0, 0, 255, 0, 255};
  assert(smoothing::expand(notch, 3, 4)[14] == 255);
  notch.insert(notch.begin() + 3, {255, 255, 0});
  assert(smoothing::expand(notch, 3, 5)[20] == 0);

  // Sweep the outside sample while keeping the centre white.
  for (int g = 0; g <= 255; ++g) {
    Samples edge = {0, 0, 0, 255, 255, 0, 255, 0, uint8_t(g), 255, 0, 0};
    const auto result = smoothing::expand(edge, 3, 4);
    assert(result[14] == (g < 254 ? 255 : 0));
    assert(result[15] == 0 && result[16] == g && result[17] == g);
    edge[7] = 128;
    assert(smoothing::expand(edge, 3, 4)[14] == 128);
  }

  // A taper carries both starting shades through to the halftone screen.
  Samples shades = {0,0,0, 255,255,0, 255,255,0, 255,255,0,
                    254,4,0, 255,0,14, 255,0,0, 255,0,0};
  const auto expanded = smoothing::expand(shades, 3, 8);
  assert(expanded[32] == 254 && expanded[33] == 4);
  shades[17] = 15;
  assert(smoothing::expand(shades, 3, 8)[26] == 4);
}
