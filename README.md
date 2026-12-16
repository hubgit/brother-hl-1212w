# Brother HL-1212W for Apple Silicon

An unofficial, native arm64 CUPS driver for the **Brother HL-1212W** on
macOS. It uses [brlaser](https://github.com/Owl-Maintain/brlaser/releases/tag/v6.2.8)
and runs without Brother software or Rosetta.

**Testing status** — The decoded print data matched Brother's
driver on 423 test pages. Physical printing on an HL-1212W remains
unverified. The installer is unsigned and has no Apple notarisation.

## Install and add the printer

On an Apple Silicon Mac running macOS 12 or later, download
`Brother-HL-1212W-<version>.pkg` and `SHA256SUMS` from the same
[GitHub Release](https://github.com/hubgit/brother-hl-1212w/releases).
You can also [build the installer locally](#build-and-test).

To check the download, open Terminal in the download folder and run

```sh
shasum -a 256 Brother-HL-1212W-*.pkg
```

Compare the hash with the line for that filename in `SHA256SUMS`.
If it differs, discard the download.

**Double-click the package in Finder** and follow the macOS Installer
prompts. Authenticate as an administrator when asked. macOS may block
the downloaded package because it is unsigned. Review
[Apple’s guidance](https://support.apple.com/en-us/102445) before proceeding.

Alternatively, run the following command in the download folder, replacing
`<version>` with the release version. For a local build, use
`build/Brother-HL-1212W.pkg` from the repository root.

```sh
sudo installer -pkg 'Brother-HL-1212W-<version>.pkg' -target /
```

Both methods install the same ad hoc signed raster filter and printer
description (PPD). The package has no installer scripts and leaves other
drivers, queues and the default printer alone.

In **System Settings → Printers & Scanners**, add a printer.

- **USB** — Connect the printer and select it. It may appear as HL-1210W series.
- **Wi-Fi** — In the IP tab, enter the printer's IP address, select
  **HP Jetdirect – Socket** (port 9100) and leave Queue blank.

For either connection, choose **Use → Select Software**, search for
**Brother HL-1212W** and select the brlaser entry matching the
installed version. Print a text page and a graphics-heavy PDF to check
the result.

### Upgrading

The installer replaces the filter but leaves existing queues and their
PPDs in place. If upgrading from 6.2.8.3, the existing profile works with
the new smoothing algorithm. For earlier versions, select the new profile
or add a new queue. The original 6.2.8 profile sends pre-screened 1-bit
data. Profiles 6.2.8.1 and 6.2.8.2 set toner density to zero by default.

## Printing options

The default is A4, 600 dpi, plain paper and Graphics. The PPD offers 300 dpi,
600 dpi and HQ1200, Graphics and Text halftoning, recycled paper, toner save,
density adjustment, reduced paper curl, improved toner fixing and blank-page
suppression. The eight paper choices are A4, Letter, Legal, Executive, A5,
A5 Long Edge, ISO B5 and Folio. Each has 12-point margins.

Toner Density defaults to **Printer Default**, which leaves density under
printer control. Choose a value from −6 to +6 to override it. Selecting
0 explicitly sets both density and developer bias to zero.

## Remove

Remove any queues using this driver in Printers & Scanners. Then remove
the installed files and the package receipt with these commands.

```sh
sudo rm /Library/Printers/HL-1212W/rastertobrlaser
sudo rmdir /Library/Printers/HL-1212W
sudo rm /Library/Printers/PPDs/Contents/Resources/Brother-HL-1212W-brlaser.ppd
sudo pkgutil --forget local.brlaser.hl1212w
```

## Build and test

On an Apple Silicon Mac, install Xcode Command Line Tools with C++20
support. Open Terminal in the repository root and run

```sh
make test
```

This builds `build/Brother-HL-1212W.pkg` offline and tests the packaged
files without installing them or sending anything to a printer. No printer,
administrator access or Brother software is needed. Run `make` to build
without running tests.

The deployment target is macOS 12. The build and filter tests passed on
macOS 27.2.1.

## Testing

`make test` extracts the installer, checks its two files and exercises all
eight paper sizes. Synthetic cases cover smoothing, per-page copies, job
titles, blank-page suppression and truncated input. The tests also check
the filter, PPD and installer versions against [VERSION](VERSION).

Run `make test-sanitize` to exercise the filter and test programs with
AddressSanitizer and UndefinedBehaviorSanitizer. These binaries stay in
`build/sanitize/` and are never packaged. GitHub Actions runs both test
targets on `xcode-27` with warnings treated as errors.

### Comparison with the Brother driver

The following results are from separate local comparisons against the
Brother HL-1210W series driver (PPD 4.0.4). The comparison
tools, vendor files and captured print jobs are outside this repository.

| Test set | Jobs | Output pages | Differing dots |
| --- | ---: | ---: | ---: |
| Regression cases | 117 | 146 | 0 |
| Fuzzer, three seeds | 222 | 277 | 0 |
| **Total** | **339** | **423** | **0** |

These tests compared decoded monochrome dots and selected printer commands.
Compression and job headers can differ even when the printed dots match.

## Rendering

The filter takes 8-bit monochrome CUPS raster. Standard modes use 300 dpi
input, with two output rows and columns per sample at 600 dpi. HQ1200 uses
1,200 dpi input and full-speed paper feed. The filter pads the left edge by
16, 24 or 40 dots respectively. Mode 1030 compression uses 128-row bands
and keeps the previous row across block splits within each band.

At 600 dpi the filter measures each vertical edge and the adjoining steps
at both ends to decide how far to smooth the edge. The first source row
prints normally and can start a transition, but it does not count towards
either length. A two-row edge immediately below that transition still
receives one row of smoothing.

Smoothing operates on greyscale samples before halftoning. At the start
of a contour the outside neighbour can be grey. The filter carries both
starting shades along the taper so near-black and solid black can still
produce different dots. The source and horizontally expanded page together
use less than 31 MiB at peak. Other modes stream one row at a time.

The six threshold tables in `src/screens.h` were measured from the output
of the installed Brother HL-1210W series driver (PPD 4.0.4). For each
resolution and halftone setting, a test raster contained uniform patches
of every K value from 0 to 255. Each table entry records the lowest value
that marked that position in the repeating pattern, excluding left padding.

## Compatibility differences

The native filter uses the document title for the PJL job name, without
a user or job ID prefix. It limits the title to 80
bytes and replaces control characters, double quotes and backslashes with
spaces. It sends Brother's transfer settings and repeats the copy count
on every printed page.

The native package keeps A4 as the default and omits custom paper sizes,
Brother's sleep settings, print logs, command filter and status monitor.

### Why paper selection differs after skipping blank pages

The native filter intentionally sends `ESC&l7H` (automatic paper source
selection) before the first printed page, even when **Skip blank pages**
removes one or more leading pages. Brother omitted this command in
three fuzzer jobs. Keeping it makes paper selection consistent whether
the document starts with a blank page or printable content.

`make test` checks that adding suppressed blanks leaves the complete native
job byte-for-byte unchanged. The fuzzer accepts this header difference
only after confirming that leading blanks were suppressed, all decoded
dots match and every other compared command agrees. If all pages are
suppressed, the native filter emits no data.

## Publishing a release

[VERSION](VERSION) supplies the version for the filter, printer profile,
installer metadata and release filenames. In a Git checkout, `make source`
writes a versioned source ZIP and verifies its SHA-256 checksum in `build/`.
It archives HEAD by default. If changes are staged it archives the index,
and it refuses unstaged tracked edits.

Only repository administrators can create, move or delete `v*` tags.
Before tagging a release, push the release commit to `main` or merge it
there. Check out that commit, then create and push the tag.

```sh
tag="v$(cat VERSION)"
git tag "$tag"
git push origin "refs/tags/$tag"
```

GitHub Actions checks that the tagged commit is the tip of `main` or an
ancestor of it, and that the tag matches `v` followed by the exact version.
Once both test targets pass on macOS, a separate job verifies the checksums
and uses the GitHub CLI to publish three assets from that run.

- `Brother-HL-1212W-<version>.pkg` is a renamed copy of the tested installer.
- `brother-hl-1212w-<version>-source.zip` contains the tagged source.
- `SHA256SUMS` lists the SHA-256 hashes of both downloads.

Only the release job has write access to repository contents. It uses the
built-in GitHub Actions token. No local GitHub CLI installation is required.

## Source and licence

The filter and profile are adapted from
[Owl-Maintain/brlaser v6.2.8](https://github.com/Owl-Maintain/brlaser/releases/tag/v6.2.8),
a fork of [Peter De Wachter's brlaser](https://github.com/pdewacht/brlaser).
The final version component identifies this local revision.

[Brother's specifications](https://support.brother.com/g/b/spec.aspx?c=us_ot&lang=en&prod=hl1212w_us_eu)
group the HL-1212W and HL-1210W together. This project targets only the
HL-1212W and is independent of Brother and the upstream brlaser project.

GPL-2.0-or-later. See [COPYING](COPYING).
