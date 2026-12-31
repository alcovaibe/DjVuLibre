ACLOCAL_AMFLAGS = -I config

SUBDIRS = libdjvu tools share

if WANT_XMLTOOLS
SUBDIRS += xmltools
endif

if WANT_DESKTOPFILES
SUBDIRS += desktopfiles
endif

libtool: $(LIBTOOL_DEPS)
	$(SHELL) ./config.status libtool

EXTRA_DIST = COPYRIGHT autogen.sh djvulibre.spec

# Distribute some entire subdirectories.
# No trailing slashes, as they put foo/* in foo/foo/*.

EXTRA_DIST += doc debian win32

EXTRA_DIST += AGENTS.md .gitignore .clang-tidy .github/README.md \
 docs/master2/README.md docs/master2/p0.md docs/master2/p1.md docs/master2/issues.csv docs/master2/open-issues.md \
 docs/master2/windows-build.md tests/master2/windows-build.py \
 docs/master2/document-tools.md docs/master2/windows-packaging.md \
 tests/master2/windows-sdk.py tests/master2/windows-python.c \
 tests/master2/windows-vm.py tests/master2/windows-pe.py tests/master2/installer-regression.py \
 tests/master2/document-regression.py tests/master2/annotation-regression.py \
 tests/master2/labels-regression.py tests/master2/limited-read.py \
 tests/master2/searchable-pdf.py tests/master2/pdf-regression.py tests/master2/save-pages.c \
 tests/master2/analyze.py tests/master2/quality.qls \
 tests/master2/build-check.sh tests/master2/cases.py tests/master2/check-dist.py \
 tests/master2/cli-regression.py tests/master2/compare.sh \
 tests/master2/palette-regression.py tests/master2/xml-regression.py \
 tests/master2/header-matrix.py tests/master2/read.c tests/master2/smoke.sh

EXTRA_DIST += docs/master2/p2.md

EXTRA_DIST += tests/master2/dash-paths.py

EXTRA_DIST += tests/master2/context-languages.py

EXTRA_DIST += tests/master2/xml-performance.py tests/master2/xml-decode.cpp docs/master2/xml-performance.md

EXTRA_DIST += docs/master2/searchable-pdf.md tests/master2/pdf-native.py

EXTRA_DIST += docs/master2/windows-arm64.md tests/master2/windows-arm64.py

EXTRA_DIST += docs/master2/windows-releases.md

EXTRA_DIST += tests/master2/reduction.py

EXTRA_DIST += docs/master2/pdf-bookmarks.md tests/master2/pdf-bookmarks.py

EXTRA_DIST += docs/master2/p3.md tests/master2/selection.py docs/master2/selections.md

EXTRA_DIST += docs/master2/subpixel.md tests/master2/subpixel.c tests/master2/subpixel.py

EXTRA_DIST += docs/master2/high-depth.md tests/master2/high-depth.py

EXTRA_DIST += docs/master2/mfb.md tests/master2/mfb.py

EXTRA_DIST += docs/master2/source-snapshot.md tests/master2/source-snapshot.py

EXTRA_DIST += docs/master2/pdf-labels.md tests/master2/pdf-labels.py

EXTRA_DIST += docs/master2/long-switch.md tests/master2/check-tools.sh

EXTRA_DIST += tests/master2/switch-mmr.py

EXTRA_DIST += tests/master2/switch-ddjvu.py

EXTRA_DIST += tests/master2/switch-tiff.py tests/master2/switch-tiff.c

EXTRA_DIST += docs/master2/field-groups.md tests/master2/field-layout.py
EXTRA_DIST += docs/master2/dependencies.md docs/master2/encoding.md
EXTRA_DIST += tests/master2/architecture-cost.cpp
EXTRA_DIST += tests/master2/iw44-retry.cpp
EXTRA_DIST += tests/master2/save-job.c
EXTRA_DIST += tests/master2/xml-session.cpp

EXTRA_DIST += docs/master2/cxx11.md tests/master2/abi-check.py tests/master2/reading-order.py

check_PROGRAMS = tests/master2/cxx11 tests/master2/decoder-limits tests/master2/field-groups \
 tests/master2/page-operations tests/master2/override-dispatch \
 tests/master2/header-dispatch tests/master2/reading-order tests/master2/print-options

check_PROGRAMS += tests/master2/stream-structures tests/master2/switch-unicode \
 tests/master2/codec-roundtrip tests/master2/tiff-page

check_PROGRAMS += tests/master2/annotation-io
tests_master2_annotation_io_SOURCES = tests/master2/annotation-io.cpp
tests_master2_annotation_io_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_annotation_io_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/cache-port
tests_master2_cache_port_SOURCES = tests/master2/cache-port.cpp
tests_master2_cache_port_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_cache_port_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/string-conversion
tests_master2_string_conversion_SOURCES = tests/master2/string-conversion.cpp
tests_master2_string_conversion_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_string_conversion_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/switch-frames
tests_master2_switch_frames_SOURCES = tests/master2/switch-frames.cpp

check_PROGRAMS += tests/master2/lizard-codecs
tests_master2_lizard_codecs_SOURCES = tests/master2/lizard-codecs.cpp
tests_master2_lizard_codecs_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_lizard_codecs_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/lizard-documents
tests_master2_lizard_documents_SOURCES = tests/master2/lizard-documents.cpp
tests_master2_lizard_documents_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_lizard_documents_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/lizard-text
tests_master2_lizard_text_SOURCES = tests/master2/lizard-text.cpp
tests_master2_lizard_text_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_lizard_text_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/iff-manager
tests_master2_iff_manager_SOURCES = tests/master2/iff-manager.cpp
tests_master2_iff_manager_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_iff_manager_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/iw44-chunks
tests_master2_iw44_chunks_SOURCES = tests/master2/iw44-chunks.cpp
tests_master2_iw44_chunks_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_iw44_chunks_LDADD = libdjvu/libdjvulibre.la

tests_master2_stream_structures_SOURCES = tests/master2/stream-structures.cpp
tests_master2_stream_structures_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_stream_structures_LDADD = libdjvu/libdjvulibre.la

tests_master2_switch_unicode_SOURCES = tests/master2/switch-unicode.cpp
tests_master2_switch_unicode_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_switch_unicode_LDADD = libdjvu/libdjvulibre.la

tests_master2_codec_roundtrip_SOURCES = tests/master2/codec-roundtrip.cpp
tests_master2_codec_roundtrip_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_codec_roundtrip_LDADD = libdjvu/libdjvulibre.la

tests_master2_tiff_page_SOURCES = tests/master2/tiff-page.c tools/tiff2pdf.c
tests_master2_tiff_page_CPPFLAGS = -I$(top_srcdir)/tools $(TIFF_CFLAGS)
tests_master2_tiff_page_LDADD = $(TIFF_LIBS) -lm

tests_master2_print_options_SOURCES = tests/master2/print-options.c
tests_master2_print_options_CPPFLAGS = -I$(top_srcdir)
tests_master2_print_options_LDADD = libdjvu/libdjvulibre.la
tests_master2_print_options_LINK = $(CXXLINK)

tests_master2_reading_order_SOURCES = tests/master2/reading-order.cpp
tests_master2_reading_order_CPPFLAGS = -I$(top_srcdir)/libdjvu -I$(top_srcdir)/tools
tests_master2_reading_order_LDADD = libdjvu/libdjvulibre.la

tests_master2_cxx11_SOURCES = tests/master2/cxx11.cpp
tests_master2_cxx11_CPPFLAGS = -I$(top_srcdir)
tests_master2_cxx11_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/zone-io
tests_master2_zone_io_SOURCES = tests/master2/zone-io.cpp
tests_master2_zone_io_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_zone_io_LDADD = libdjvu/libdjvulibre.la

check_PROGRAMS += tests/master2/miniexp-numbers
tests_master2_miniexp_numbers_SOURCES = tests/master2/miniexp-numbers.c
tests_master2_miniexp_numbers_CPPFLAGS = -I$(top_srcdir)
tests_master2_miniexp_numbers_LDADD = libdjvu/libdjvulibre.la
tests_master2_miniexp_numbers_LINK = $(CXXLINK)

tests_master2_header_dispatch_SOURCES = tests/master2/header-dispatch.cpp
tests_master2_header_dispatch_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_header_dispatch_LDADD = libdjvu/libdjvulibre.la

tests_master2_override_dispatch_SOURCES = tests/master2/override-dispatch.cpp
tests_master2_override_dispatch_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_override_dispatch_LDADD = libdjvu/libdjvulibre.la

tests_master2_page_operations_SOURCES = tests/master2/page-operations.cpp
tests_master2_page_operations_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_page_operations_LDADD = libdjvu/libdjvulibre.la

tests_master2_field_groups_SOURCES = tests/master2/field-groups.cpp
tests_master2_field_groups_CPPFLAGS = -I$(top_srcdir)/libdjvu
tests_master2_field_groups_LDADD = libdjvu/libdjvulibre.la

tests_master2_decoder_limits_SOURCES = tests/master2/decoder-limits.cpp
tests_master2_decoder_limits_CPPFLAGS = -I$(top_srcdir)/libdjvu $(JPEG_CFLAGS)
tests_master2_decoder_limits_LDADD = libdjvu/libdjvulibre.la $(JPEG_LIBS)

EXTRA_DIST += docs/master2/tiff-types.md
check_PROGRAMS += tests/master2/tiff-types
tests_master2_tiff_types_SOURCES = tests/master2/tiff-types.c
tests_master2_tiff_types_CPPFLAGS = -I$(top_srcdir)/tools $(TIFF_CFLAGS)
tests_master2_tiff_types_LDADD = $(TIFF_LIBS)

EXTRA_DIST += tests/master2/codec_sources.py docs/master2/codecs.md
EXTRA_DIST += docs/master2/complexity.md
EXTRA_DIST += docs/master2/analysis-tools.md tests/master2/analysis-requirements.txt

if PINNED_CODECS
check_PROGRAMS += tests/master2/codec-check
tests_master2_codec_check_SOURCES = tests/master2/codec-check.c
tests_master2_codec_check_CPPFLAGS = $(JPEG_CFLAGS) $(TIFF_CFLAGS)
tests_master2_codec_check_LDADD = $(TIFF_LIBS) $(JPEG_LIBS) -lz
endif

check-local: $(check_PROGRAMS)
if PINNED_CODECS
	if test "x$(build)" = "x$(host)"; then ./tests/master2/codec-check$(EXEEXT); fi
endif
	if test "x$(build)" = "x$(host)"; then \
	  ./tests/master2/cxx11$(EXEEXT) || exit 1; \
	  ./tests/master2/zone-io$(EXEEXT) || exit 1; \
	  ./tests/master2/miniexp-numbers$(EXEEXT) || exit 1; \
	  ./tests/master2/reading-order$(EXEEXT) || exit 1; \
	  ./tests/master2/codec-roundtrip$(EXEEXT) || exit 1; \
	  ./tests/master2/annotation-io$(EXEEXT) || exit 1; \
	  ./tests/master2/cache-port$(EXEEXT) || exit 1; \
	  ./tests/master2/string-conversion$(EXEEXT) || exit 1; \
	  ./tests/master2/switch-frames$(EXEEXT) || exit 1; \
	  ./tests/master2/lizard-codecs$(EXEEXT) || exit 1; \
	  ./tests/master2/lizard-documents$(EXEEXT) || exit 1; \
	  ./tests/master2/lizard-text$(EXEEXT) || exit 1; \
	  ./tests/master2/iff-manager$(EXEEXT) || exit 1; \
	  ./tests/master2/iw44-chunks$(EXEEXT) || exit 1; \
	  ./tests/master2/stream-structures$(EXEEXT) || exit 1; \
	  profiles="$(abs_top_srcdir)/share/djvu/osi"; \
	  DJVU_CONFIG_DIR="$$profiles" LANGUAGE=DE_DE.UTF-8 \
	    ./tests/master2/stream-structures$(EXEEXT) "$$profiles/de" || exit 1; \
	  DJVU_CONFIG_DIR="$$profiles" LANGUAGE=unknown_ZZ \
	    ./tests/master2/stream-structures$(EXEEXT) "$$profiles/en" || exit 1; \
	  ./tests/master2/switch-unicode$(EXEEXT) || exit 1; \
	  ./tests/master2/decoder-limits$(EXEEXT) || exit 1; \
	  ./tests/master2/field-groups$(EXEEXT) "$(abs_top_srcdir)/doc/lizard2002.djvu" || exit 1; \
	  ./tests/master2/page-operations$(EXEEXT) "$(abs_top_srcdir)/doc/lizard2002.djvu" || exit 1; \
	  ./tests/master2/print-options$(EXEEXT) "$(abs_top_srcdir)/doc/lizard2002.djvu" || exit 1; \
	  ./tests/master2/override-dispatch$(EXEEXT) || exit 1; \
	  ./tests/master2/header-dispatch$(EXEEXT) || exit 1; \
	  $(SHELL) "$(top_srcdir)/tests/master2/check-tools.sh" \
	    "$(abs_top_builddir)" "$(abs_top_srcdir)" "$(EXEEXT)" || exit 1; \
	  $(SHELL) "$(top_srcdir)/tests/master2/build-check.sh" \
	    "$(abs_top_builddir)" "$(abs_top_srcdir)" "$(EXEEXT)"; \
	else \
	  echo "Skipping build-tree execution for $(host) on $(build)"; \
	fi

EXTRA_DIST += docs/master2/sanitizers.md tests/master2/sanitizers.py

EXTRA_DIST += docs/master2/sbom.md tests/master2/sbom.py

EXTRA_DIST += docs/master2/sandboxing.md tests/master2/sandbox-read.py

EXTRA_DIST += tests/master2/security-tools-test.py

EXTRA_DIST += .github/workflows/windows.yml tests/master2/windows-ci-test.py
