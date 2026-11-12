# Coroutine example:  example_coro.cx -> example_coro.c -> example_coro.out
#
#   make        transpile + compile to example_coro.out
#   make run    build and execute example_coro.out
#   make c      transpile only (prints the generated C)
#   make clean

CX     ?= ../../cx
CC     ?= cc
CFLAGS ?= -std=gnu11 -Wall -Wextra -Wno-unused-parameter

.PHONY: all run c clean

all: example_coro.out

# 1. Cx -> C
example_coro.c: example_coro.cx $(CX)
	$(CX) build example_coro.cx -o example_coro.c

# 2. C -> native executable (GNU `&&label` is used for the resume points, so the
#    compiler must be GCC or Clang; `-std=gnu11` already enables it).
example_coro.out: example_coro.c
	$(CC) $(CFLAGS) example_coro.c -o example_coro.out

run: example_coro.out
	./example_coro.out

# Print the generated C instead of writing it.
c: example_coro.cx $(CX)
	$(CX) build example_coro.cx

clean:
	rm -f example_coro.c example_coro.out