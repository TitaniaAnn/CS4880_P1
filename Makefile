CC     = gcc
CFLAGS = -Wall -Wextra -pedantic -std=c11 -g

.PHONY: all clean

all: P1

P1: P1.o lexer.o
	$(CC) $(CFLAGS) -o P1 P1.o lexer.o

P1.o: P1.c lexer.h token.h
	$(CC) $(CFLAGS) -c P1.c

lexer.o: lexer.c lexer.h token.h
	$(CC) $(CFLAGS) -c lexer.c

clean:
	rm -f *.o P1
