# VERSION is the only source for the filter, printer profile and installer.
override VERSION := $(shell awk 'NR==1 && /^[0-9]+([.][0-9]+)+$$/ {v=$$0} END {if (NR==1) print v}' VERSION)
ifeq ($(VERSION),)
$(error VERSION must contain one dotted numeric version)
endif

CXX = clang++
COMMON = -arch arm64 -mmacosx-version-min=12.0 -std=c++20 -Wall -Wextra -Wpedantic
OPT = -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2
build/sanitize/%: OPT = -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
COMPILE = $(CXX) $(COMMON) $(OPT) $(CXXFLAGS) -Isrc
FILTER = /Library/Printers/HL-1212W/rastertobrlaser
PPD = /Library/Printers/PPDs/Contents/Resources/Brother-HL-1212W-brlaser.ppd
PKG = build/Brother-HL-1212W.pkg
SOURCES = src/main.cc src/job.cc src/line.cc src/debug.cc

.PHONY: all test test-sanitize source clean
.DELETE_ON_ERROR:
all: $(PKG)

build build/sanitize:
	mkdir -p $@

build/sanitize/rastertobrlaser build/sanitize/smoothing build/sanitize/raster: | build/sanitize

build/rastertobrlaser build/sanitize/rastertobrlaser: $(SOURCES) $(wildcard src/*.h) VERSION Makefile | build
	$(COMPILE) -DVERSION='"$(VERSION)"' $(SOURCES) -lcups -o $@
	codesign -f -s - $@

build/smoothing build/sanitize/smoothing: tests/smoothing.cc src/smoothing.h Makefile | build
	$(COMPILE) $< -o $@

build/raster build/sanitize/raster: tests/raster.cc Makefile | build
	$(COMPILE) $< -lcups -o $@

build/hl1212w.drv: src/hl1212w.drv VERSION Makefile | build
	/usr/bin/sed 's/@VERSION@/$(VERSION)/g' $< > $@

build/br1212w.ppd: build/hl1212w.drv Makefile
	ppdc -d build $<
	/usr/bin/sed -i '' -e 's/European Fanfold Legal/Folio/g' -e 's/LandscapeOrientation: Plus90/LandscapeOrientation: Minus90/' $@
	cupstestppd -I filters $@
	grep -Fq '*cupsFilter: "application/vnd.cups-raster 33 $(FILTER)"' $@

$(PKG): build/rastertobrlaser build/br1212w.ppd Makefile
	rm -rf build/root
	umask 022 && mkdir -p build/root$(dir $(FILTER)) build/root$(dir $(PPD))
	install -m 755 build/rastertobrlaser build/root$(FILTER)
	install -m 644 build/br1212w.ppd build/root$(PPD)
	xattr -cr build/root
	pkgbuild --root build/root --ownership recommended --identifier local.brlaser.hl1212w \
		--version $(VERSION) --install-location / build/driver.pkg
	echo '<dict><key>arch</key><array><string>arm64</string></array></dict>' > build/requirements.plist
	productbuild --product build/requirements.plist --package build/driver.pkg $@

test: $(PKG) build/smoothing build/raster
	/bin/bash tests/run.sh build $(PKG) $(FILTER) $(PPD)

# Exercise the instrumented binaries directly, never package them.
test-sanitize: build/br1212w.ppd build/sanitize/rastertobrlaser build/sanitize/smoothing build/sanitize/raster
	/bin/bash tests/run.sh build/sanitize

DIST = brother-hl-1212w-$(VERSION)
source: | build
	@git diff --quiet -- || { echo "Stage tracked changes before archiving" >&2; exit 1; }
	@test "$$(git show :VERSION)" = "$(VERSION)"
	@ref=HEAD; git diff --cached --quiet || ref=$$(git write-tree); \
		git archive --format=zip --prefix=$(DIST)/ --output=build/$(DIST)-source.zip "$$ref"
	cd build && shasum -a 256 $(DIST)-source.zip > $(DIST)-source.zip.sha256
	cd build && shasum -a 256 -c $(DIST)-source.zip.sha256

clean:
	rm -rf build/root build/sanitize
	rm -f $(PKG) build/driver.pkg build/requirements.plist build/hl1212w.drv \
		build/br1212w.ppd build/rastertobrlaser build/smoothing build/raster
