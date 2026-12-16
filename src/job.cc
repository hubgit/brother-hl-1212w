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

#include "job.h"
#include <algorithm>
#include <vector>
#include "line.h"
#include "block.h"


job::job(FILE *out, const std::string &job_name)
    : out_(out),
      job_name_(job_name),
      page_params_(),
      pages_(0) {
  // Brother limits titles to 80 bytes. Keep UTF-8 characters intact and
  // prevent the title from breaking out of a quoted PJL value.
  if (job_name_.size() > 80) {
    size_t end = 80;
    while (end && (job_name_[end] & 0xc0) == 0x80) --end;
    job_name_.resize(end);
  }
  std::replace_if(job_name_.begin(), job_name_.end(), [](unsigned char c) {
      return c < 32 || c == 127 || c == '"' || c == '\\';
    }, ' ');
}

job::~job() {
  if (pages_ != 0) {
    end_job();
  }
}

void job::begin_job() {
  fprintf(out_, "\033%%-12345X@PJL\n@PJL SET HOLD=OFF\n");
  fprintf(out_, "@PJL SET JOBNAME=\"%s\"\n", job_name_.c_str());
  fprintf(out_, "@PJL JOB NAME=\"%s\"\n", job_name_.c_str());
}

void job::end_job() {
  fprintf(out_, "\033%%-12345X@PJL\n");
  fprintf(out_, "@PJL EOJ NAME=\"%s\"\n", job_name_.c_str());
  fprintf(out_, "\033%%-12345X");
}

void job::write_page_header() {
  if (pages_ != 0) fprintf(out_, "\033%%-12345X@PJL\n");
  const auto &p = page_params_;
  fprintf(out_, "@PJL SET RESOLUTION = %u\n", p.resolution);
  if (p.resolution == 1200) fprintf(out_, "@PJL SET PAPERFEEDSPEED = FULL\n");
  fprintf(out_, "@PJL SET ECONOMODE = %s\n", p.economode ? "ON" : "OFF");
  fprintf(out_, "@PJL SET LESSPAPERCURL=%s\n", p.improve == 1 ? "ON" : "OFF");
  fprintf(out_, "@PJL SET FIXINTENSITYUP=%s\n", p.improve == 2 ? "ON" : "OFF");
  fprintf(out_, "@PJL SET TRANSFERLEVELUP=ON\n@PJL TRANSFERLEVEL=0\n");
  fprintf(out_, "@PJL SET MEDIATYPE=%s\n", p.recycled ? "RECYCLED" : "REGULAR");
  if (p.manual_density) {
    fprintf(out_, "@PJL SET DENSITY = %d\n", p.density_adjust);
    fprintf(out_, "@PJL SET DEVBIASADJUST = %d\n", p.density_adjust);
  }
  fprintf(out_, "@PJL SET ORIENTATION = PORTRAIT\n");
  fprintf(out_, "@PJL SET PAPER = %s\n", p.papersize.c_str());
  fprintf(out_, "@PJL SET PAGEPROTECT = AUTO\n");
  fprintf(out_, "@PJL ENTER LANGUAGE = PCL\n");
  fputs("\033E\033&l0S\033&l7H", out_);
}

bool job::encode_page(const page_params &params, unsigned lines, unsigned linesize,
                      bool skip_blank, const nextline_fn &nextline) {
  std::vector<uint8_t> line(linesize), reference(linesize);
  unsigned first = 0;
  if (skip_blank) {
    // Delay the page header until we see a mark. Replay the leading white
    // rows below without buffering the whole page.
    for (; first < lines; ++first) {
      if (!nextline(first, line)) return false;
      if (std::any_of(line.begin(), line.end(), [](uint8_t b) { return b; })) break;
    }
    if (first == lines) return true;
  }
  if (!pages_) begin_job();
  if (!page_params_.same_settings(params)) {
    page_params_ = params;
    write_page_header();
  }
  ++pages_;
  fprintf(out_, "\033&l%uX\033*b1030m", params.num_copies);
  block band;
  for (unsigned y = 0; y < lines; ++y) {
    // Mode 1030 resets the reference every 128 rows. A block can fill
    // earlier on dense pages without resetting the reference.
    if (y % 128 == 0) {
      band.flush(out_);
      std::fill(reference.begin(), reference.end(), 0);
    }
    if (y < first) {
      band.add_line({0xff});
      continue;
    }
    if ((!skip_blank || y != first) && !nextline(y, line)) return false;
    auto encoded = encode_line(line, reference);
    if (!band.line_fits(encoded.size())) band.flush(out_);
    band.add_line(std::move(encoded));
    std::swap(line, reference);
  }
  band.flush(out_);
  fputc('\f', out_);
  return fflush(out_) == 0;
}
