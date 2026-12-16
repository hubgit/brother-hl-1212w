// SPDX-License-Identifier: GPL-2.0-or-later
// HL-1212W high-contrast edge smoothing at 600 dpi.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace smoothing {

// A step is the adjacent segment where the black contour extends one
// source column farther. Similar or longer steps shade half of the edge.
// A shorter step leaves one row clear, with at least one row shaded.
inline int taper(int length, int step) {
  if (!step) return 0;
  return step >= length - 1 ? length / 2 : std::max(1, step - 1);
}

// Work from the original samples so smoothing one stroke never changes
// the next one. Halftone the two output rows separately after expansion.
inline std::vector<uint8_t> expand(const std::vector<uint8_t> &pixels,
                                   int width, int height) {
  constexpr uint8_t white = 4, light = 14, black = 254;
  const int stride = 2 * width;
  std::vector<uint8_t> expanded(stride * height);
  for (size_t i = 0; i < pixels.size(); ++i)
    expanded[2 * i] = expanded[2 * i + 1] = pixels[i];

  // Row zero is rendered and can start a transition. It does not
  // contribute to either measured length. The last row is included.
  for (int y = 1; y < height; ++y) {
    const auto *row = pixels.data() + y * width;
    for (int x = 1; x + 1 < width; ++x) {
      if (row[x] > white) continue;
      int side;
      if (row[x - 1] >= black && row[x + 1] < black) side = 1;
      else if (row[x + 1] >= black && row[x - 1] < black) side = -1;
      else continue;

      // The outside pixel at the start may be grey, but the adjoining
      // step must have white paper immediately outside it.
      auto sample = [&](int r, int column) {
        return pixels[r * width + x + side * column];
      };
      const int dot = 2 * x + (side < 0);
      for (int dir : {1, -1}) {
        const int start = y - dir;
        if (start < 0 || start >= height || sample(start, 0) < black ||
            sample(start, 1) > white) continue;
        // Only start at a black-to-white transition. Each contour is
        // traversed at most once per direction. Follow light greys that
        // would not start a contour by themselves.
        int length = 1;
        for (int r = y + dir; r > 0 && r < height; r += dir) {
          if (sample(r, -1) < black || sample(r, 0) > light ||
              sample(r, 1) > light) break;
          ++length;
        }
        // A transition from row zero still shades a two-row edge.
        // Longer edges need a measurable adjoining step.
        int step = start == 0 ? 0 : 1;
        const int limit = std::max(2, length - 1);
        for (int r = start - dir; step < limit && r > 0 && r < height; r -= dir) {
          if (sample(r, 0) < black || sample(r, 1) > light) break;
          ++step;
        }
        int count = length == 2 ? 1 : taper(length, step);
        // A one-row notch may lead into a narrow white channel.
        if (length == 1 && step == 1) {
          const int next = y + dir;
          if (next > 0 && next < height && sample(next, -1) >= black &&
              sample(next, 0) < black) count = 1;
        }
        // Continue the initial pair of shades along the taper. A value
        // of 254 can screen differently from solid black in Text mode.
        for (int i = 0; i < count; ++i) {
          const int pos = (y + dir * i) * stride + dot;
          expanded[pos] = sample(y, -1);
          expanded[pos + side] = sample(y, 0);
        }
      }
    }
  }
  return expanded;
}

}  // namespace smoothing
