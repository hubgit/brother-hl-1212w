FILTER = /Library/Printers/HL-1212W/rastertobrlaser
PPD = /Library/Printers/PPDs/Contents/Resources/Brother-HL-1212W-brlaser.ppd
PKG = build/Brother-HL-1212W.pkg
SOURCES = src/main.cc src/job.cc src/line.cc src/debug.cc

.PHONY: all test clean
.DELETE_ON_ERROR:
all: $(PKG)

build:
	mkdir -p $@

build/rastertobrlaser: $(SOURCES) $(wildcard src/*.h) Makefile | build
	clang++ -arch arm64 -mmacosx-version-min=12.0 -std=c++11 -O2 -Wall \
		-fstack-protector-strong -D_FORTIFY_SOURCE=2 $(SOURCES) -lcups -o $@
	codesign -f -s - $@

build/br1212w.ppd: src/hl1212w.drv Makefile | build
	ppdc -d build $<
	sed -i '' -e 's/European Fanfold Legal/Folio/g' -e 's/LandscapeOrientation: Plus90/LandscapeOrientation: Minus90/' $@
	cupstestppd -I filters $@
	grep -Fq '*cupsFilter: "application/vnd.cups-raster 33 $(FILTER)"' $@

$(PKG): build/rastertobrlaser build/br1212w.ppd Makefile
	rm -rf build/root
	umask 022 && mkdir -p build/root$(dir $(FILTER)) build/root$(dir $(PPD))
	install -m 755 build/rastertobrlaser build/root$(FILTER)
	install -m 644 build/br1212w.ppd build/root$(PPD)
	xattr -cr build/root
	pkgbuild --root build/root --ownership recommended --identifier local.brlaser.hl1212w \
		--version 6.2.8.4 --install-location / build/driver.pkg
	echo '<dict><key>arch</key><array><string>arm64</string></array></dict>' > build/requirements.plist
	productbuild --product build/requirements.plist --package build/driver.pkg $@

test: $(PKG)
	sh tests/run.sh $(PKG) $(FILTER) $(PPD)

clean:
	rm -rf build
