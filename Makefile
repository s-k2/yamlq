CFLAGS+=-Wall -Wextra -Wpedantic -O3
LDLIBS=-ljq -lyaml -lonig

CFLAGS+=-idirafter ./libyaml/include/ -idirafter ./jq/src/ -idirafter ./jq/vendor/oniguruma/src/
LDFLAGS_STATIC=-lm -static -s -O3

prefix=/usr/local
bindir=$(prefix)/bin

all: build/yamlq

src/main.c: jq/src/main.c
	patch -o $@ jq/src/main.c $@.patch
jq/src/main.c: jq/configure.ac

src/version.h: .git/logs/HEAD .git/refs/tags/*
	(git tag --points-at HEAD ; git rev-parse --short HEAD) | awk 'NR == 1 { print "#define YAMLQ_VERSION \"" $$0 "\"" }' > $@
# if there is no tag, this empty rule prevents make from failing
.git/refs/tags/*:

src/config.h:
	echo '' > src/config.h
	printf '#include <%s>\nint main(void) { return !%s; }' locale.h setlocale | $(CC) -o /dev/null -x c - 2>/dev/null && echo "#define HAVE_SETLOCALE 1" >> src/config.h || true
	printf '#include <%s>\nint main(void) { return !%s; }' unistd.h isatty | $(CC) -o /dev/null -x c - 2>/dev/null && echo "#define HAVE_ISATTY 1" >> src/config.h || true
	printf '#include <%s>\nint main(void) { return !%s; }' unistd.h _isatty | $(CC) -o /dev/null -x c - 2>/dev/null && echo "#define HAVE__ISATTY 1" >> src/config.h || true
	echo "#define HAVE_LIBONIG 1" >> src/config.h # we assume that libonig is always present if libjq is
	printf '#define YAMLQ_CONFIG "%s"\n' "$(CFLAGS) $(LDFLAGS) $(LDFLAGS_OS) $$(grep -o 'HAVE_[^[:space:]]*' src/config.h | tr -s '\n' ' ')" >> src/config.h

build/input.o: src/input.c src/yaml2jv.h
	$(CC) $(CFLAGS) -c -o $@ src/input.c

build/yaml2jv.o: src/yaml2jv.c src/yaml2jv.h
	$(CC) $(CFLAGS) -c -o $@ src/yaml2jv.c

build/jv2yaml.o: src/jv2yaml.c src/jv2yaml.h
	$(CC) $(CFLAGS) -c -o $@ src/jv2yaml.c

build/main.o: src/main.c src/config.h src/version.h src/util.h src/input.h src/yaml2jv.h src/jv2yaml.h
	$(CC) $(CFLAGS) -c -o $@ src/main.c

getdeps: libyaml/configure.ac jq/configure.ac

jq/configure.ac:
	git submodule init jq
	git submodule update jq
	cd jq && git submodule update --init --recursive
jq/configure: jq/configure.ac
	cd jq && autoreconf -i
jq/Makefile: jq/configure
	cd jq && ./configure $(CONFIGURE_FLAGS) --with-oniguruma=builtin
jq/.libs/libjq.a: jq/Makefile
	cd jq && $(MAKE)

libyaml/configure.ac:
	git submodule init libyaml
	git submodule update libyaml
libyaml/configure: libyaml/configure.ac
	cd libyaml && ./bootstrap
libyaml/Makefile: libyaml/configure
	cd libyaml && ./configure $(CONFIGURE_FLAGS) --enable-static
libyaml/src/.libs/libyaml.a: libyaml/Makefile
	cd libyaml && $(MAKE)

build/yamlq: build/main.o build/input.o build/yaml2jv.o build/jv2yaml.o
	$(CC) build/main.o build/input.o build/yaml2jv.o build/jv2yaml.o -o $@ $(LDFLAGS) $(LDFLAGS_OS) $(LDLIBS)

static: build/yamlq-static

build/yamlq-static: build/main.o build/input.o build/yaml2jv.o build/jv2yaml.o jq/.libs/libjq.a libyaml/src/.libs/libyaml.a
	$(CC) build/main.o build/input.o build/yaml2jv.o build/jv2yaml.o jq/.libs/libjq.a jq/vendor/oniguruma/src/.libs/libonig.a libyaml/src/.libs/libyaml.a -o $@ $(LDFLAGS) $(LDFLAGS_OS) $(LDFLAGS_STATIC)

install: build/yamlq
	$(INSTALL) build/yamlq $(DESTDIR)$(bindir)

static-install: build/yamlq-static
	$(INSTALL) -T build/yamlq-static $(DESTDIR)$(bindir)/yamlq

uninstall:
	rm $(DESTDIR)$(bindir)/yamlq

clean:
	cd jq ; test -f Makefile && $(MAKE) clean ; rm -f Makefile
	cd libyaml ; test -f Makefile && $(MAKE) clean ; rm -f Makefile
	rm -f build/*.o build/yamlq build/yamlq-static
