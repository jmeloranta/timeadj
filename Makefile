PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin

CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
GTK_CFLAGS := $(shell pkg-config --cflags gtk4)
GTK_LIBS := $(shell pkg-config --libs gtk4)

all: timeadj timeadjx

timeadj: timeadj.c
	$(CC) $(CFLAGS) -DADJTIMEX=\"$(BINDIR)/timeadjx\" timeadj.c -o timeadj $(GTK_CFLAGS) $(GTK_LIBS)

timeadjx: timeadjx.c
	$(CC) $(CFLAGS) timeadjx.c -o timeadjx -lm

install: all
	install -d $(DESTDIR)$(BINDIR)
	install -m 0755 timeadj $(DESTDIR)$(BINDIR)/timeadj
	install -o root -g root -m 4755 timeadjx $(DESTDIR)$(BINDIR)/timeadjx

clean:
	rm -f timeadj timeadjx *~

.PHONY: all install clean
