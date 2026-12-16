// This file is part of the brlaser printer driver.
// Modified for the HL-1212W on macOS, 2026-12-16.
//
// Copyright 2013 Peter De Wachter
//
// brlaser is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 2 of the License, or
// (at your option) any later version.
//
// brlaser is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with brlaser.  If not, see <http://www.gnu.org/licenses/>.

#include <stdio.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <cups/raster.h>
#include <algorithm>
#include <cstring>
#include <string>
#include <map>
#include "config.h"
#include "job.h"
#include "debug.h"
#include "raster.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif


namespace {

volatile sig_atomic_t interrupted = 0;


void sigterm_handler(int sig) {
  interrupted = 1;
}


page_params build_page_params(const cups_page_header2_t &h, unsigned dpi) {
  static const std::map<std::string, std::string> sizes = {
    {"A4", "A4"}, {"A5", "A5"}, {"A5Rotated", "A5L"},
    {"ISOB5", "B5"}, {"B5", "B5"}, {"FanFoldGermanLegal", "FOLIO"},
    {"Executive", "EXECUTIVE"}, {"Legal", "LEGAL"}, {"Letter", "LETTER"}
  };
  page_params p = {};
  p.num_copies = std::max(1u, h.NumCopies);
  p.resolution = dpi;
  p.economode = h.cupsInteger[10];
  unsigned density = h.cupsInteger[11];
  p.manual_density = density >= 94 && density <= 106;
  if (p.manual_density)
    p.density_adjust = static_cast<int>(density) - 100;
  p.recycled = h.cupsMediaType == 10;
  p.improve = h.cupsInteger[14];

  std::string name(h.cupsPageSizeName,
                   strnlen(h.cupsPageSizeName, sizeof h.cupsPageSizeName));
  auto size = sizes.find(name);
  if (size != sizes.end()) p.papersize = size->second;
  return p;
}

}  // namespace


int main(int argc, char *argv[]) {
  fprintf(stderr, "INFO: %s version %s\n", PACKAGE, VERSION);

  if (argc != 6 && argc != 7) {
      fprintf(stderr, "ERROR: rastertobrlaser job-id user title copies options [file]\n");
      fprintf(stderr, "INFO: This program is a CUPS filter. It is not intended to be run manually.\n");
      return 1;
  }
  const char *job_name = argv[3];
  const char *job_filename = argv[6];

  signal(SIGTERM, sigterm_handler);
  signal(SIGPIPE, SIG_IGN);

  int fd = STDIN_FILENO;
  if (job_filename) {
    fd = open(job_filename, O_RDONLY | O_BINARY);
    if (fd < 0) {
      fprintf(stderr, "ERROR: " PACKAGE ": Unable to open raster file\n");
      return 1;
    }
  }

#ifdef __OpenBSD__
  if (pledge("stdio", nullptr) != 0) {
    fprintf(stderr, "ERROR: " PACKAGE ": pledge failed\n");
    return 1;
  }
#endif

  cups_raster_t *ras = cupsRasterOpen(fd, CUPS_RASTER_READ);
  if (!ras) {
    fprintf(stderr, "DEBUG: " PACKAGE ": Cannot read raster data. Most likely an earlier filter in the pipeline failed.\n");
    return 1;
  }

  {
    job job(stdout, job_name);
    cups_page_header2_t header;
    unsigned input_pages = 0;
    while (!interrupted && cupsRasterReadHeader2(ras, &header)) {
      ++input_pages;
      if (!raster_page::supported(header)) {
        fprintf(stderr, "ERROR: Unsupported raster on page %u.\n", input_pages);
        dump_page_header(header);
        return 1;
      }
      raster_page page(header);
      auto params = build_page_params(header, page.dpi);
      if (params.papersize.empty()) {
        fprintf(stderr, "ERROR: Unsupported paper size on page %u.\n", input_pages);
        return 1;
      }
      int before = job.pages();
      if (!job.encode_page(params, page.height, page.bytes_per_line(),
                           header.cupsInteger[15] == 1,
                           [&](unsigned y, std::vector<uint8_t> &line) {
                             return !interrupted && page.read(ras, y, line);
                           })) {
        fprintf(stderr, "ERROR: Incomplete raster on page %u.\n", input_pages);
        return 1;
      }
      if (job.pages() != before)
        fprintf(stderr, "PAGE: %d %u\n", job.pages(), params.num_copies);
    }
    if (!input_pages || interrupted) {
      fprintf(stderr, "ERROR: Missing or interrupted raster.\n");
      return 1;
    }
    cupsRasterClose(ras);
  }

  fflush(stdout);
  if (ferror(stdout)) {
    fprintf(stderr, "DEBUG: " PACKAGE ": Could not write print data. Most likely the CUPS backend failed.\n");
    return 1;
  }
  return 0;
}
