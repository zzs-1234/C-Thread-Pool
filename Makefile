CC := gcc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror -pedantic
LDFLAGS := -lpthread

INCLUDES := -Iinclude

SRC := src/threadpool.c
OBJ := $(SRC:.c=.o)

LIB := libthreadpool.a

EXAMPLES := examples/basic

all: $(LIB) $(EXAMPLES)

$(LIB): $(OBJ)
	ar rcs $@ $^

src/%.o: src/%.c include/threadpool.h
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

examples/%: examples/%.c $(LIB)
	$(CC) $(CFLAGS) $(INCLUDES) $< $(LIB) -o $@ $(LDFLAGS)

clean:
	rm -f $(OBJ) $(LIB) $(EXAMPLES)

.PHONY: all clean