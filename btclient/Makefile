CC ?= gcc
CFLAGS ?= -Wall -Wextra -Werror -O2 -g
SRC := $(wildcard src/*.c)
OBJ := $(SRC:.c=.o)

all: btclient

btclient: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^

clean:
	rm -f $(OBJ) btclient

.PHONY: all clean

