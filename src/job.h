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

#ifndef JOB_H
#define JOB_H

#include <functional>
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

struct page_params {
  unsigned num_copies;
  unsigned resolution;
  bool economode;
  bool manual_density;
  int density_adjust;
  bool recycled;
  unsigned improve;
  std::string papersize;

  bool same_settings(const page_params &o) const {
    return resolution == o.resolution && manual_density == o.manual_density &&
           economode == o.economode && density_adjust == o.density_adjust &&
           recycled == o.recycled && improve == o.improve && papersize == o.papersize;
  }
};

class job {
 public:
  using nextline_fn = std::function<bool(unsigned, std::vector<uint8_t> &)>;

  explicit job(FILE *out, const std::string &job_name);
  ~job();

  bool encode_page(const page_params &params, unsigned lines, unsigned linesize,
                   bool skip_blank, const nextline_fn &nextline);

  int pages() const {
    return pages_;
  }

 private:
  void begin_job();
  void end_job();
  void write_page_header();

  FILE *out_;
  std::string job_name_;
  page_params page_params_;
  int pages_;
};

#endif  // JOB_H
