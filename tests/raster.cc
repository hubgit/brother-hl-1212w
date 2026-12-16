// SPDX-License-Identifier: GPL-2.0-or-later
// Generate a repeatable CUPS stream independent of the macOS PDF renderer.
#include <cups/raster.h>
#include <cassert>
#include <cstring>
#include <vector>

int main(int argc, char **argv) {
  auto *out = cupsRasterOpen(1, CUPS_RASTER_WRITE);
  assert(out);
  cups_page_header2_t h = {};
  std::strcpy(h.cupsPageSizeName, "A4");
  h.cupsNumColors = h.NumCopies = 1;
  h.cupsColorSpace = CUPS_CSPACE_K;
  h.cupsBitsPerPixel = h.cupsBitsPerColor = 8;
  h.cupsWidth = h.cupsBytesPerLine = 2041;
  h.cupsHeight = 321;
  h.cupsInteger[11] = 100;
  h.cupsInteger[15] = 1;
  std::vector<unsigned char> row(h.cupsWidth);
  // Digits select the six resolution/halftone combinations. 'b' is blank.
  const char *sequence = argc == 2 ? argv[1] : "012345b";
  for (; *sequence; ++sequence) {
    const bool blank = *sequence == 'b';
    assert(blank || (*sequence >= '0' && *sequence <= '5'));
    const unsigned page = blank ? 6 : *sequence - '0';
    h.HWResolution[0] = h.HWResolution[1] = page >= 4 ? 1200 : 300;
    h.cupsInteger[12] = page < 2 ? 0 : page < 4 ? 2 : 1;
    h.cupsInteger[13] = page % 2;
    assert(cupsRasterWriteHeader2(out, &h));
    for (unsigned y = 0; y < h.cupsHeight; ++y) {
      for (unsigned x = 0; x < h.cupsWidth; ++x) {
        if (blank || y < 15) row[x] = 0;
        else if (x < 256) row[x] = x < y / 4 ? 255 : 0;
        else row[x] = (x * 73 + y * 103) & 255;
      }
      assert(cupsRasterWritePixels(out, row.data(), row.size()) == row.size());
    }
  }
  cupsRasterClose(out);
}
