
all: default

default : makegrid.exe testpattern.exe embedcc.exe testembed.exe makesfd.exe normalize.exe merge2x.exe reencode.exe fixedersys1x.sfd fixedersys2x.sfd fixedersyslight2x.sfd fixedersys2xbold.sfd dfx-snooty.sfd dfx-pasement.sfd dfx-wetar.sfd pacman.sfd getcodepoints.exe wikipedia-unicode.exe unicoderange.exe combining.exe makepsf.exe

# Not reinstall.exe by default since it only supports Windows and Mac.

UNAME := $(shell uname -s)
ifeq ($(findstring MINGW,$(UNAME)),MINGW)
PLATFORM_LFLAGS=-static
REINSTALL_LIBS=-lgdi32 -ladvapi32 -luser32
else ifeq ($(findstring MSYS,$(UNAME)),MSYS)
PLATFORM_LFLAGS=-static
REINSTALL_LIBS=-lgdi32 -ladvapi32 -luser32
else
# mac, linux
CC=clang
PLATFORM_CXXFLAGS := -stdlib=libc++
REINSTALL_LIBS=
endif

# ASAN=true

ifdef ASAN
  OPTFLAGS=-O -g -fsanitize=address -march=native -mtune=native
  # PLATFORM_LDFLAGS += -Wl,--stack,167772160
else
  OPTFLAGS=-O3 -march=native -mtune=native
endif

CC_LIB=../cc-lib

CXXFLAGS=--std=c++23 $(OPTFLAGS) -Wall -I$(CC_LIB) $(PLATFORM_CXXFLAGS)
LFLAGS=$(OPTFLAGS) $(PLATFORM_LFLAGS)

CCLIB_OBJECTS=$(CC_LIB)/stb_image.o $(CC_LIB)/stb_image_write.o $(CC_LIB)/image.o $(CC_LIB)/base/logging.o $(CC_LIB)/base/stringprintf.o $(CC_LIB)/util.o $(CC_LIB)/ansi.o $(CC_LIB)/miniz.o $(CC_LIB)/zip.o $(CC_LIB)/unicode-data.o

RE2_OBJECTS=$(CC_LIB)/re2/bitstate.o $(CC_LIB)/re2/compile.o $(CC_LIB)/re2/dfa.o $(CC_LIB)/re2/filtered_re2.o $(CC_LIB)/re2/mimics_pcre.o $(CC_LIB)/re2/nfa.o $(CC_LIB)/re2/onepass.o $(CC_LIB)/re2/parse.o $(CC_LIB)/re2/perl_groups.o $(CC_LIB)/re2/prefilter.o $(CC_LIB)/re2/prefilter_tree.o $(CC_LIB)/re2/prog.o $(CC_LIB)/re2/re2.o $(CC_LIB)/re2/regexp.o $(CC_LIB)/re2/set.o $(CC_LIB)/re2/simplify.o $(CC_LIB)/re2/tostring.o $(CC_LIB)/re2/unicode_casefold.o $(CC_LIB)/re2/unicode_groups.o $(CC_LIB)/re2/util/rune.o $(CC_LIB)/re2/util/strutil.o

CCLIB_FONT_OBJECTS=$(CC_LIB)/fonts/island-finder.o $(CC_LIB)/fonts/ttf.o $(CC_LIB)/stb_truetype.o

# All header files, but exclude the generated header.
HEADERS=$(filter-out embed9x9.h, $(wildcard *.h))

%.o : %.cc $(HEADERS)
	@$(CXX) $(CXXFLAGS) -c $< -o $@
	@echo -n "."

# These need FontForge installed (see tottf.sh).
# It's hard-coded for a windows installation. Alternatively,
# You can just load the .sfd files and generate ttfs from the
# FontForge UI.
ttf : FixederSys1x.ttf FixederSys2x.ttf FixederSysLight2x.ttf FixederSys2xBold.ttf

install : FixederSys1x.ttf FixederSys2x.ttf FixederSysLight2x.ttf FixederSys2xBold.ttf reinstall.exe
	./reinstall.exe FixederSys1x.ttf
	./reinstall.exe FixederSys2x.ttf
	./reinstall.exe FixederSysLight2x.ttf
	./reinstall.exe FixederSys2xBold.ttf

psf : fixedersys1x.psf fixedersys2x.psf fixedersyslight2x.psf

makegrid.exe : makegrid.o font-image.o $(CCLIB_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

testpattern.exe : testpattern.o $(CCLIB_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

embedcc.exe : embedcc.o $(CCLIB_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

embed9x9.h : embedcc.exe test9x9.png
	./embedcc.exe 9 9 > embed9x9.h

testembed.o : testembed.cc embed9x9.h
	@$(CXX) $(CXXFLAGS) -c testembed.cc -o $@
	@echo -n ","

testembed.exe : testembed.o $(CCLIB_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

makesfd.exe : makesfd.o font-image.o $(CCLIB_OBJECTS) $(CCLIB_FONT_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

makepsf.exe : makepsf.o font-image.o $(CCLIB_OBJECTS) $(CCLIB_FONT_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

normalize.exe : normalize.o font-image.o $(CCLIB_OBJECTS) $(CCLIB_FONT_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

reencode.exe : reencode.o font-image.o $(CCLIB_OBJECTS) $(CCLIB_FONT_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

merge2x.exe : merge2x.o font-image.o $(CCLIB_OBJECTS) $(CCLIB_FONT_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

dfx-pasement.sfd : dfx-pasement.png dfx-pasement.cfg makesfd.exe
	./makesfd.exe dfx-pasement.cfg $@

dfx-wetar.sfd : dfx-wetar.png dfx-wetar.cfg makesfd.exe
	./makesfd.exe dfx-wetar.cfg $@

dfx-snooty.sfd : dfx-snooty.png dfx-snooty.cfg makesfd.exe
	./makesfd.exe dfx-snooty.cfg $@

pacman.sfd : pacman.png pacman.cfg makesfd.exe
	./makesfd.exe pacman.cfg $@

fixedersys1x.sfd : fixedersys1x.png fixedersys1x.cfg makesfd.exe
	./makesfd.exe fixedersys1x.cfg $@

fixedersys2x.sfd : fixedersys2x.png fixedersys2x.cfg makesfd.exe
	./makesfd.exe fixedersys2x.cfg $@

# these two fall back to the normal 2x image
fixedersyslight2x.sfd : fixedersys2x.png fixedersyslight2x.png fixedersyslight2x.cfg makesfd.exe
	./makesfd.exe fixedersyslight2x.cfg $@

fixedersys2xbold.sfd : fixedersys2x.png fixedersys2xbold.png fixedersys2xbold.cfg makesfd.exe
	./makesfd.exe fixedersys2xbold.cfg $@

FixederSys1x.ttf : fixedersys1x.sfd
	./tottf.sh $^ $@

FixederSys2x.ttf : fixedersys2x.sfd
	./tottf.sh $^ $@

FixederSysLight2x.ttf : fixedersyslight2x.sfd
	./tottf.sh $^ $@

FixederSys2xBold.ttf : fixedersys2xbold.sfd
	./tottf.sh $^ $@

fixedersys1x.psf : fixedersys1x.cfg fixedersys1x.png makepsf.exe
	./makepsf.exe $< $@

fixedersys2x.psf : fixedersys2x.cfg fixedersys2x.png makepsf.exe
	./makepsf.exe $< $@

fixedersyslight2x.psf : fixedersyslight2x.cfg fixedersyslight2x.png makepsf.exe
	./makepsf.exe $< $@

normalize : normalize.exe fixedersys1x.png fixedersys2x.png fixedersyslight2x.png fixedersys2xbold.png
	./normalize.exe fixedersys1x.cfg
	./normalize.exe fixedersys2x.cfg
	./normalize.exe fixedersyslight2x.cfg
	./normalize.exe fixedersys2xbold.cfg

unicoderange.exe : unicoderange.o $(CCLIB_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

combining.exe : combining.o $(CCLIB_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

getcodepoints.exe : getcodepoints.o font-image.o $(CCLIB_OBJECTS) $(CCLIB_FONT_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@

reinstall.exe : reinstall.o $(CCLIB_OBJECTS) $(CCLIB_FONT_OBJECTS)
	$(CXX) $(LFLAGS) $^ -o $@ $(REINSTALL_LIBS)

WIKIPEDIA_OBJECTS = $(CC_LIB)/wikipedia.o $(RE2_OBJECTS)

wikipedia-unicode.exe : wikipedia-unicode.o font-image.o $(CCLIB_OBJECTS) $(WIKIPEDIA_OBJECTS)
	@$(CXX) $^ -o $@ $(LFLAGS)
	@echo -n "!"

clean :
	rm -f *.o *.exe $(CCLIB_OBJECTS) $(CCLIB_FONT_OBJECTS) $(WIKIPEDIA_OBJECTS)

