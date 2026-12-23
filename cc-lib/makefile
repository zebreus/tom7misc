
default : heap_test.exe rle_test.exe interval-tree_test.exe threadutil_test.exe color-util_test.exe textsvg_test.exe svg_test.exe lines_test.exe image_test.exe util_test.exe randutil_test.exe json_test.exe arcfour_test.exe lastn-buffer_test.exe list-util_test.exe edit-distance_test.exe re2_test.exe webserver_test.exe stb_image_bench.exe process-util_test.exe stb_truetype_test.exe packrect_test.exe xml_test.exe mp3_test.exe top_test.exe bounds_test.exe optional-iterator_test.exe tuple-util_test.exe bit-string_test.exe ansi_test.exe factorization_test.exe atomic-util_test.exe interval-cover_test.exe set-util_test.exe hashing_test.exe subprocess_test.exe city_test.exe autoparallel_test.exe int128_test.exe do-not-optimize_test.exe pcg_test.exe montgomery64_test.exe numbers_test.exe work-queue_test.exe csv_test.exe pdf_test.exe parser-combinators_test.exe functional-map_test.exe boxes-and-glue_test.exe qr-code_test.exe image-resize_test.exe integer-voronoi_test.exe status-bar_test.exe top_n_test.exe map-util_test.exe interval-cover-util_test.exe array-util_test.exe sorting-network_test.exe ansi-image_test.exe base_test.exe auto-histo_test.exe nice_test.exe byte-set_test.exe byte-set_bench.exe small-int-set_test.exe wikipedia_test.exe symmetric-matrix_test.exe utf8_test.exe zip_test.exe png_test.exe string-table_test.exe unicode-data_test.exe html-entities_test.exe fix-encoding_test.exe inline-vector_test.exe contiguous-buffer_test.exe wav_test.exe packet-writer_test.exe packet-parser_test.exe markdown_test.exe yocto-math_test.exe console_test.exe union-find_test.exe simpledxf_test.exe scope-exit_test.exe net_test.exe stats_test.exe vector-util_test.exe dense-int-set_test.exe mov_test.exe mov-recorder_test.exe

BASE=base/logging.o base/stringprintf.o

UNAME := $(shell uname -o)
ifeq ($(UNAME),Cygwin)
  # for 64 bits on windows (mingw).
  CXX=x86_64-w64-mingw32-g++
  CC=x86_64-w64-mingw32-g++
  # FLTO=-flto=auto
  CXXFLAGS=-march=native -pipe -Wall -I. --std=c++23 -O3 -static $(FLTO)
  SOCK_LFLAGS= -lws2_32
else
ifeq ($(UNAME),Msys)
  # for 64 bits on windows (msys2).
  CXX=clang++
  CC=clang
  # FLTO=-flto=thin
  CXXFLAGS=-fsanitize=address -march=native -Wall -Wextra -Wno-unused-parameter -I. --std=c++23 -g -O $(FLTO)
  # CXXFLAGS=-fno-omit-frame-pointer -march=native -g -O3 -Wall -Wextra -Wno-unused-parameter -I. --std=c++23
  SOCK_LFLAGS= -lws2_32
else
  # Linux, mac OS
  CXX=g++
  CC=gcc
  # no-psabi suppresses warnings all over STL in GCC 7.1 for ARM (e.g. pi)
  # it can probably be removed in a few years?
  CXXFLAGS=-fsanitize=address -fsanitize=undefined -g -Wall -I. --std=c++23 -O -Wno-psabi
  # CXXFLAGS=-march=native -g -Wall -I. --std=c++23 -O3 -Wno-psabi
  SOCK_LFLAGS=
endif
endif

RE2_OBJECTS=re2/bitstate.o re2/compile.o re2/dfa.o re2/filtered_re2.o re2/mimics_pcre.o re2/nfa.o re2/onepass.o re2/parse.o re2/perl_groups.o re2/prefilter.o re2/prefilter_tree.o re2/prog.o re2/re2.o re2/regexp.o re2/set.o re2/simplify.o re2/tostring.o re2/unicode_casefold.o re2/unicode_groups.o re2/util/rune.o re2/util/strutil.o

TEST_UTIL=ansi.o util.o arcfour.o hexdump.o

%.o : %.cc *.h makefile
	@$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@
	@echo -n "."

ansi_test.exe : ansi_test.o ansi.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

stb_truetype_test.exe : stb_truetype.o stb_truetype_test.o hexdump.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

stb_image_bench.o : stb_image_bench.cc
	$(CXX) $(CXXFLAGS) -c $< -o $@

stb_image_bench.exe : stb_image.o stb_image_write.o stb_image_bench.o image.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

heap_test.exe : heap_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

list-util_test.exe : list-util_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

tuple-util_test.exe : tuple-util_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

rle_test.exe : rle_test.o rle.o $(BASE) $(TEST_UTIL) status-bar.o
	$(CXX) $(CXXFLAGS) $^ -o $@

arcfour_test.exe : arcfour_test.o arcfour.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

arcfour_bench.exe : arcfour_bench.o arcfour.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

lastn-buffer_test.exe : lastn-buffer_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

interval-tree_test.exe : interval-tree_test.o $(BASE) arcfour.o
	$(CXX) $(CXXFLAGS) $^ -o $@

threadutil_test.exe : threadutil_test.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@ -lpthread

color-util_test.exe : color-util.o color-util_test.o stb_image.o image.o stb_image_write.o arcfour.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

textsvg_test.exe : textsvg.o textsvg_test.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

lines_test.exe : lines_test.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

image_test.exe : image_test.o image.o stb_image.o stb_image_write.o ansi-image.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

util_test.exe : util_test.o util.o arcfour.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

base64_test.exe : base64.o base64_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

randutil_test.exe : randutil_test.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

json_test.exe : json_test.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

edit-distance_test.exe : edit-distance_test.o edit-distance.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

re2_test.exe : re2_test.o $(RE2_OBJECTS) $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@ -lpthread

re2-util_test.exe : re2_test.o $(RE2_OBJECTS) $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@ -lpthread

webserver_test.exe : webserver_test.o webserver.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(SOCK_LFLAGS) -lpthread

process-util_test.exe : process-util_test.o process-util.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

packrect_test.exe : packrect_test.o packrect.o opt/opt.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

xml_test.exe : xml_test.o xml.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

mp3_test.exe : mp3_test.o mp3.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

top_test.exe : top.o top_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

bounds_test.exe : bounds.o bounds_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

optional-iterator_test.exe : optional-iterator_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

periodically_test.exe : periodically_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

image_bench.exe : image_bench.o image.o stb_image.o stb_image_write.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

bit-string_test.exe : bit-string_test.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

image-frgba_test.exe : image-frgba.o image-frgba_test.o tinyexr.o image.o stb_image.o stb_image_write.o color-util.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

vector-util_test.exe : vector-util_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

atomic-util_test.exe : atomic-util_test.o atomic-util.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

interval-cover_test.exe : interval-cover.o interval-cover_test.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

factorization_test.exe : factorization.o factorization_test.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

set-util_test.exe : set-util_test.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

hashing_test.exe : hashing_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

city_test.exe : city_test.o city/city.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

autoparallel_test.exe : autoparallel_test.o arcfour.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

divbench.exe : divbench.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

int128_test.exe : int128_test.o base/int128.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Note: Only implemented on windows.
subprocess_test.exe : subprocess_test.o subprocess.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

do-not-optimize_test.exe : do-not-optimize_test.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

pcg_test.exe : pcg_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@


montgomery64_test.exe : montgomery64_test.o base/int128.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

numbers_test.exe : numbers_test.o numbers.o base/int128.o factorization.o bignum/big.o bignum/bigz.o bignum/bign.o bignum/bigq.o bignum/bign.o bignum/bigz.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

work-queue_test.exe : work-queue_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

csv_test.exe : csv.o csv_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

simpledxf_test.exe : simpledxf_test.o simpledxf.o $(BASE) $(TEST_UTIL) $(RE2_OBJECTS)
	$(CXX) $(CXXFLAGS) $^ -o $@

pdf_test.exe : pdf.o pdf_test.o image.o stb_image.o stb_image_write.o stb_truetype.o qr-code.o svg.o xml.o miniz.o zip.o $(TEST_UTIL) $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

recurse_test.exe : recurse_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

parser-combinators_test.exe : parser-combinators_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

functional-map_test.exe : functional-map_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

functional-set_test.exe : functional-set_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

boxes-and-glue_test.exe : boxes-and-glue_test.o boxes-and-glue.o ansi.o util.o color-util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

qr-code_test.exe : qr-code.o qr-code_test.o image.o stb_image.o stb_image_write.o ansi.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

auto-histo_test.exe : auto-histo_test.o ansi.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

image-resize_test.exe : image.o image-resize.o stb_image.o stb_image_write.o image-resize_test.o ansi.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

integer-voronoi_test.exe : integer-voronoi.o integer-voronoi_test.o image.o stb_image.o stb_image_write.o color-util.o arcfour.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

zip_test.exe : zip.o zip_test.o miniz.o arcfour.o ansi.o util.o image.o stb_image.o stb_image_write.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

status-bar_test.exe : status-bar.o status-bar_test.o ansi.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

top_n_test.exe : top_n_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

ansi-image_test.exe : ansi-image.o ansi-image_test.o ansi.o image.o stb_image.o stb_image_write.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

stats_test.exe : stats_test.o ansi.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

map-util_test.exe : map-util_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

interval-cover-util_test.exe : interval-cover-util_test.o interval-cover-util.o ansi.o util.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

base_test.exe : base_test.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

array-util_test.exe : array-util_test.o ansi.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

sorting-network_test.exe : sorting-network_test.o ansi.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

nice_test.exe : nice_test.o nice.o $(BASE)
	$(CXX) $(CXXFLAGS) $^ -o $@

byte-set_test.exe : byte-set_test.o byte-set.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

byte-set_bench.exe : byte-set_bench.o byte-set.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

small-int-set_test.exe : small-int-set_test.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

dense-int-set_test.exe : dense-int-set_test.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

png_test.exe : png.o png_test.o zip.o miniz.o image.o stb_image.o stb_image_write.o color-util.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

utf8_test.exe : utf8_test.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

wikipedia_test.exe : wikipedia_test.o wikipedia.o zip.o miniz.o $(BASE) $(TEST_UTIL) $(RE2_OBJECTS)
	$(CXX) $(CXXFLAGS) $^ -o $@

symmetric-matrix_test.exe : symmetric-matrix_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

string-table_test.exe : string-table_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

unicode-data_test.exe : unicode-data_test.o unicode-data.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

html-entities_test.exe : html-entities_test.o html-entities.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

fix-encoding_test.exe : fix-encoding_test.o fix-encoding.o html-entities.o re2-util.o $(BASE) $(TEST_UTIL) $(RE2_OBJECTS)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

svg_test.exe : svg_test.o svg.o xml.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

svg-normalize.exe : svg-normalize.o svg.o xml.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

inline-vector_test.exe : inline-vector_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

contiguous-buffer_test.exe : contiguous-buffer_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

wav_test.exe : wav.o wav_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

ico_test.exe : ico.o ico_test.o ansi-image.o image.o stb_image.o stb_image_write.o png.o zip.o miniz.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

packet-parser_test.exe : packet-parser_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

packet-writer_test.exe : packet-writer_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

markdown_test.exe : markdown.o markdown_test.o boxes-and-glue.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

yocto-math_test.exe : yocto-math_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

console_test.exe : console_test.o console.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

union-find_test.exe : union-find_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

span-util_test.exe : span-util_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

scope-exit_test.exe : scope-exit_test.o $(BASE) $(TEST_UTIL)
	@$(CXX) $(CXXFLAGS) $^ -o $@
	@echo -n "!"

net_test.exe : net_test.o net.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(SOCK_LFLAGS)
	@echo -n "!"

mov_test.exe : mov_test.o mov.o image.o stb_image.o stb_image_write.o png.o zip.o miniz.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

mov-recorder_test.exe : mov-recorder_test.o mov.o mov-recorder.o image.o stb_image.o stb_image_write.o png.o zip.o miniz.o $(BASE) $(TEST_UTIL)
	$(CXX) $(CXXFLAGS) $^ -o $@

clean :
	rm -f base/*.o bignum/*.o *.o *.exe *.deleteme test-*.png $(TEST_UTIL) $(BASE) $(RE2_OBJECTS)
