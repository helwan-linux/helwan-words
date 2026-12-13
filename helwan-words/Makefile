.RECIPEPREFIX := >

CC = gcc

PREFIX ?= /usr

CFLAGS = -Wall -Wextra -O2 $(shell pkg-config --cflags gtk+-3.0)
LIBS = $(shell pkg-config --libs gtk+-3.0)

TARGET = helwan-words

OBJECTS = src/main.o src/game.o src/scene.o src/ui.o

all: $(TARGET)

$(TARGET): $(OBJECTS)
> $(CC) $(OBJECTS) -o $(TARGET) $(LIBS) -lm

src/main.o: src/main.c src/ui.h
> $(CC) $(CFLAGS) -c src/main.c -o src/main.o

src/game.o: src/game.c src/game.h
> $(CC) $(CFLAGS) -c src/game.c -o src/game.o

src/scene.o: src/scene.c src/scene.h
> $(CC) $(CFLAGS) -c src/scene.c -o src/scene.o

src/ui.o: src/ui.c src/ui.h src/game.h src/scene.h src/i18n.h src/help.h src/about.h
> $(CC) $(CFLAGS) -c src/ui.c -o src/ui.o

clean:
> rm -f $(OBJECTS) $(TARGET)

install:
> install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/helwan-words
> install -Dm644 helwan-words.desktop $(DESTDIR)$(PREFIX)/share/applications/helwan-words.desktop
> install -Dm644 data/icons/helwan-words.png $(DESTDIR)$(PREFIX)/share/icons/hicolor/512x512/apps/helwan-words.png
> install -Dm644 data/icons/helwan-words-logo.png $(DESTDIR)$(PREFIX)/share/helwan-words/helwan-words-logo.png
> install -Dm644 resources/helwan-words.css $(DESTDIR)$(PREFIX)/share/helwan-words/helwan-words.css
> install -Dm644 data/ar.txt $(DESTDIR)$(PREFIX)/share/helwan-words/data/ar.txt
> install -Dm644 data/en.txt $(DESTDIR)$(PREFIX)/share/helwan-words/data/en.txt
> install -Dm644 data/es.txt $(DESTDIR)$(PREFIX)/share/helwan-words/data/es.txt

