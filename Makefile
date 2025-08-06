CC=clang

LDFLAGS=-lm
INCLUDES=
CFLAGS=-Wall -Wextra --std=c17 -O0 -g

SOURCES=walrip.c
OBJECTS=.build/walrip.o
BIN=.build/walrip

.build:
	mkdir -p .build

.build/walrip.o: walrip.c .build
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN): $(OBJECTS)
	$(CC) $(OBJECTS) $(LDFLAGS) -o $(BIN)

all: $(BIN)

clean:
	git clean -Xdf

do_debug: all
	lldb -- ./.build/walrip --verbose -t 8 -f 100 -s ./sources/garden_of_words.mkv
do_leakcheck: all
	valgrind --tool=memcheck --leak-check=full --show-leak-kinds=all --track-origins=yes --num-callers=20 --keep-stacktraces=alloc-and-free ./.build/walrip --verbose -t 8 -f 100 -s ./sources/garden_of_words.mkv
run: all
	./.build/walrip --verbose -t 8 -f 100 -s ./sources/garden_of_words.mkv

.PHONY: all clean do_debug do_leakcheck run
