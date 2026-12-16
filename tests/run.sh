#!/bin/bash
# Exercise the packaged or instrumented driver without configuring a queue.
set -euo pipefail
export LC_ALL=C
tmp=$(mktemp -d "$PWD/build/test.XXXXXX")
cleanup() {
    if [ "$?" -ne 0 ] && [ -e "$tmp/pdf.log" ]; then cat "$tmp"/*.log >&2; fi
    rm -rf "$tmp"
}
trap cleanup EXIT
bin=${1:-}
version=$(cat VERSION)
if [ "$#" -eq 4 ]; then
    pkgutil --expand-full "$2" "$tmp/pkg"
    grep -q 'hostArchitectures="arm64"' "$tmp/pkg/Distribution"
    component="$tmp/pkg/driver.pkg"
    test ! -e "$component/Scripts"
    test "$(find "$component/Payload" -type f | wc -l)" -eq 2
    test "$(/usr/bin/xmllint --xpath 'string(/pkg-info/@version)' "$component/PackageInfo")" = "$version"
    filter="$component/Payload$3"
    export PPD="$component/Payload$4"
elif [ "$#" -eq 1 ]; then
    filter="$bin/rastertobrlaser"
    export PPD="$PWD/build/br1212w.ppd"
else
    echo "Usage: $0 binary-dir [package filter-path ppd-path]" >&2
    exit 2
fi
lipo "$filter" -verify_arch arm64
codesign --verify "$filter"
cupstestppd -I filters "$PPD"
grep -Fq '*ModelName: "Brother HL-1212W"' "$PPD"
grep -Fqx "*FileVersion: \"$version\"" "$PPD"
grep -Fqx "*NickName: \"Brother HL-1212W (brlaser $version)\"" "$PPD"

printf 'Brother HL-1212W print test\n' |
    /usr/libexec/cups/filter/cgtexttopdf 1 user test 1 "" > "$tmp/page.pdf" 2> "$tmp/pdf.log"

check_page() {
    paper=$1 code=$2 resolution=$3 dpi=$4
    options="PageSize=$paper Resolution=$resolution${5:+ $5}"
    /usr/libexec/cups/filter/cgpdftoraster 1 user test 1 "$options" "$tmp/page.pdf" 2>"$tmp/raster.log" |
        "$filter" 1 user test 1 "$options" > "$tmp/job" 2> "$tmp/filter.log"
    if grep -iE 'error|corrupt' "$tmp/filter.log"; then exit 1; fi
    test "$(wc -c < "$tmp/job")" -gt 1000
    grep -aFxq "@PJL SET PAPER = $code" "$tmp/job"
    grep -aFxq "@PJL SET RESOLUTION = $dpi" "$tmp/job"
    if [ "$dpi" = 1200 ]; then
        grep -aFxq '@PJL SET PAPERFEEDSPEED = FULL' "$tmp/job"
    fi
    grep -aq '@PJL EOJ' "$tmp/job"
    echo "PASS $options"
}

grep -Fq '*ImageableArea A4/A4: "12 12 583 830"' "$PPD"
grep -Fq '*PaperDimension ISOB5/B5: "499 709"' "$PPD"
check_page A4 A4 600dpi 600
grep -Fq '*DefaultbrlaserDensityAdjust: Default' "$PPD"
grep -aFxq '@PJL SET TRANSFERLEVELUP=ON' "$tmp/job"
grep -aFxq '@PJL TRANSFERLEVEL=0' "$tmp/job"
if grep -aEq '^@PJL .*([A-Z]*DENSITY|DEVBIASADJUST|USERNAME|LOGINUSER|PRINTLOG|JOBTIME|SLEEP)' "$tmp/job"; then
    echo "Unexpected default PJL setting" >&2
    exit 1
fi
grep -aFxq '@PJL SET MEDIATYPE=REGULAR' "$tmp/job"
check_page A4 A4 600dpi 600 brlaserDensityAdjust=100
grep -aFxq '@PJL SET DENSITY = 0' "$tmp/job"
grep -aFxq '@PJL SET DEVBIASADJUST = 0' "$tmp/job"
check_page A4 A4 1200x600dpi 1200
check_page Letter LETTER 600dpi 600 'brlaserDensityAdjust=102 brlaserEconomode=True'
grep -aFxq '@PJL SET DEVBIASADJUST = 2' "$tmp/job"
grep -aFxq '@PJL SET DENSITY = 2' "$tmp/job"
grep -aFxq '@PJL SET ECONOMODE = ON' "$tmp/job"
check_page Letter LETTER 1200x600dpi 1200 brlaserHalftone=Text
check_page ISOB5 B5 300dpi 300 'MediaType=RECYCLED brlaserImprove=Curl'
grep -aFxq '@PJL SET MEDIATYPE=RECYCLED' "$tmp/job"
grep -aFxq '@PJL SET LESSPAPERCURL=ON' "$tmp/job"
check_page FanFoldGermanLegal FOLIO 600dpi 600 brlaserImprove=Fix
grep -aFxq '@PJL SET FIXINTENSITYUP=ON' "$tmp/job"
check_page A5Rotated A5L 600dpi 600
check_page A5 A5 600dpi 600
check_page Executive EXECUTIVE 600dpi 600
check_page Legal LEGAL 600dpi 600

"$bin/smoothing"
echo "PASS mirrored edges, unequal steps, page boundaries and greys"

# Check the complete wire format on a deterministic, multi-page greyscale job.
"$bin/raster" > "$tmp/sample.ras"
"$filter" 1 user test 1 "" "$tmp/sample.ras" > "$tmp/job" 2> "$tmp/filter.log"
grep -Fxq "INFO: brother-hl-1212w version $version" "$tmp/filter.log"
test "$(grep -c '^PAGE:' "$tmp/filter.log")" = 6
grep -aFxq '@PJL SET JOBNAME="test"' "$tmp/job"
grep -aFxq '@PJL JOB NAME="test"' "$tmp/job"
grep -aFxq '@PJL EOJ NAME="test"' "$tmp/job"
page_start=$(printf '\033&l1X\033*b1030m')
test "$(grep -aoF "$page_start" "$tmp/job" | wc -l)" -eq 6
echo "cf0559346810237804cd2d5d4090a483afed510e5c79fdc8ade2d09c8803b5bb  $tmp/job" | shasum -a 256 -c -
# Automatic paper selection belongs to the first printed page, even if
# the input starts with blanks. Compare the complete job, including PJL.
print_sequence() {
    "$bin/raster" "$1" > "$tmp/sequence.ras"
    "$filter" 1 user test 1 "" "$tmp/sequence.ras" > "$tmp/sequence.job" 2> "$tmp/filter.log"
}
# The fixture uses 2 for a 600 dpi graphics page and b for a blank.
print_sequence 22
reset_simplex=$(printf '\033E\033&l0S')
auto_source=$(printf '\033&l7H')
grep -aFq "$reset_simplex$auto_source$page_start" "$tmp/sequence.job"
test "$(grep -aoF "$auto_source" "$tmp/sequence.job" | wc -l)" -eq 1
cp "$tmp/sequence.job" "$tmp/reference.job"
for sequence in b22 bb22 2b2 22b; do
    print_sequence "$sequence"
    cmp "$tmp/reference.job" "$tmp/sequence.job"
done
print_sequence bb
test ! -s "$tmp/sequence.job"
echo "PASS automatic paper selection after blank suppression"

# Preserve UTF-8 in the title and keep it inside a single quoted value.
title=$(printf 'Résumé "Q1"\nDraft')
"$filter" 42 user "$title" 1 "" "$tmp/sample.ras" > "$tmp/job" 2>"$tmp/filter.log"
grep -aFxq '@PJL SET JOBNAME="Résumé  Q1  Draft"' "$tmp/job"
grep -aFxq '@PJL EOJ NAME="Résumé  Q1  Draft"' "$tmp/job"
echo "PASS transfer, density, job titles and per-page copies"
head -c 2000 "$tmp/sample.ras" > "$tmp/short.ras"
if "$filter" 1 user test 1 "" "$tmp/short.ras" > /dev/null 2>"$tmp/short.log"; then
    echo "Truncated raster accepted" >&2
    exit 1
fi
grep -Fxq 'ERROR: Incomplete raster on page 1.' "$tmp/short.log"
echo "PASS raster data, blank suppression and truncated input"
