CC      ?= gcc
CFLAGS  ?= -O2 -Wall -Wextra -std=c11 -D_POSIX_C_SOURCE=200809L
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null)

ARVORE = src/bmais.c src/pilha.c

all: recuperar player

recuperar: src/recuperar.c $(ARVORE) src/*.h
	$(CC) $(CFLAGS) -o $@ src/recuperar.c $(ARVORE)

player: src/player.c src/quadros.c src/hash.c src/filtros.c $(ARVORE) src/*.h
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ src/player.c src/quadros.c src/hash.c \
	    src/filtros.c $(ARVORE) $(SDL_LIBS) -lm

clean:
	rm -f recuperar player

.PHONY: all clean
