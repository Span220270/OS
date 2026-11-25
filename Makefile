CC      = gcc
CFLAGS  = -Wall -Wextra -std=gnu11 -g
LDLIBS  = -pthread -lrt -lm

# Προεπιλεγμένες τιμές για το "make run" (αλλάζουν με: make run P=0.5 N=3)
P ?= 0.1
N ?= 5

all: start proc

start: start.o ipc.o enc.o chan.o hash.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

proc: proc.o ipc.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

%.o: %.c common.h ipc.h roles.h hash.h
	$(CC) $(CFLAGS) -c $<

run: start
	./start -p $(P) -n $(N)

test: all
	./tests.sh

clean:
	rm -f *.o start proc

.PHONY: all clean run test
