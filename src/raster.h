// SPDX-License-Identifier: GPL-2.0-or-later
// HL-1212W monochrome raster conversion, 2026-12-16.
#pragma once

#include <algorithm>
#include <cups/raster.h>
#include <vector>
#include "screens.h"
#include "smoothing.h"

class raster_page {
 public:
  static bool supported(const cups_page_header2_t &h) {
    // Bound storage before calculating row sizes. Older queues can still
    // supply packed monochrome rows from the original 6.2.8 PPD.
    if (!h.cupsWidth || !h.cupsHeight || h.cupsWidth > 10200 ||
        h.cupsHeight > 16800 || h.cupsColorSpace != CUPS_CSPACE_K ||
        h.cupsNumColors != 1 || h.cupsBitsPerPixel != h.cupsBitsPerColor ||
        h.HWResolution[0] != h.HWResolution[1])
      return false;
    unsigned dpi = h.HWResolution[0];
    if (dpi != 300 && dpi != 600 && dpi != 1200) return false;
    if (h.cupsBitsPerPixel != 1 && h.cupsBitsPerPixel != 8) return false;
    return h.cupsWidth <= dpi * 17 / 2 && h.cupsHeight <= dpi * 14 &&
           h.cupsBytesPerLine == (h.cupsWidth * h.cupsBitsPerPixel + 7) / 8;
  }

  explicit raster_page(const cups_page_header2_t &h)
      : scale(h.cupsBitsPerPixel == 8 && h.HWResolution[0] == 300 &&
              h.cupsInteger[12] == 2 ? 2 : 1),
        dpi(h.HWResolution[0] * scale),
        height(h.cupsHeight * scale),
        packed(h.cupsBitsPerPixel == 1),
        text(h.cupsInteger[13] == 1),
        // Offsets in whole bytes, measured at the first printable column.
        padding(packed ? 0 : dpi == 1200 ? 5 : dpi == 600 ? 3 : 2),
        width(h.cupsBytesPerLine),
        pixels(scale == 2 ? width * h.cupsHeight : width) {}

  const unsigned scale, dpi, height;

  unsigned bytes_per_line() const {
    return packed ? width : padding + (width * scale + 7) / 8;
  }

  bool read(cups_raster_t *ras, unsigned y, std::vector<uint8_t> &line) {
    const unsigned source = y / scale;
    // Only the doubled 600 dpi mode needs access to complete contours.
    // The source and expanded samples together peak below 31 MiB.
    if (scale == 2) {
      if (y == 0) {
        for (unsigned r = 0; r < height / scale; ++r)
          if (cupsRasterReadPixels(ras, pixels.data() + r * width, width) != width)
            return false;
        pixels = smoothing::expand(pixels, width, height / scale);
      }
    } else if (cupsRasterReadPixels(ras, pixels.data(), width) != width) {
      return false;
    }
    if (packed) {
      line = pixels;
      return true;
    }

    const auto *input = pixels.data() + (scale == 2 ? source * width * scale : 0);
    uint8_t *dst = line.data() + padding;
    std::fill(line.begin(), line.end(), 0);
    if (dpi == 300)
      screen(input, dst, y, text ? text300 : graphics300);
    else if (dpi == 1200)
      screen(input, dst, y, text ? text1200 : graphics1200);
    else if (text)
      screen(input, dst, y, text600);
    else
      screen(input, dst, y, graphics600);
    return true;
  }

 private:
  template<size_t N>
  void screen(const uint8_t *input, uint8_t *dst, unsigned y,
              const uint8_t (&tile)[N][N]) const {
    const auto &threshold = tile[y % N];
    for (unsigned x = 0; x < width * scale; ++x) {
      if (input[x] >= threshold[x % N])
        dst[x / 8] |= 0x80 >> (x % 8);
    }
  }

  const bool packed, text;
  const unsigned padding, width;
  std::vector<uint8_t> pixels;
};
