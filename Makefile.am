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

EXTRA_DIST += AGENTS.md .gitignore .github/README.md \
 docs/master2/README.md docs/master2/issues.csv docs/master2/open-issues.md \
 docs/master2/windows-build.md tests/master2/windows-build.py \
 tests/master2/analyze.py tests/master2/quality.qls \
 tests/master2/build-check.sh tests/master2/cases.py tests/master2/check-dist.py \
 tests/master2/cli-regression.py tests/master2/compare.sh \
 tests/master2/palette-regression.py tests/master2/xml-regression.py \
 tests/master2/header-matrix.py tests/master2/read.c tests/master2/smoke.sh

check-local:
	if test "x$(build)" = "x$(host)"; then \
	  $(SHELL) "$(top_srcdir)/tests/master2/build-check.sh" \
	    "$(abs_top_builddir)" "$(abs_top_srcdir)" "$(EXEEXT)"; \
	else \
	  echo "Skipping build-tree execution for $(host) on $(build)"; \
	fi
