# BER4053 Operating Systems - Assignment: A "Mini" Shared File System
# Group No : [GROUP NO]
# Members  : Amjad Khairalla (1002371464), [MEMBER 2], [MEMBER 3], [MEMBER 4]
# Date     : 17/12/2026
# Purpose  : Builds all programs (make), runs the tests (make test), tidies up (make clean)

CC     = gcc
CFLAGS = -Wall -Wextra -std=gnu99 -g
PROGS  = test_partA layout disksched fsserver fsclient test_frag tests/test_api

all: $(PROGS)

LibDisk.o: LibDisk.c LibDisk.h
	$(CC) -std=gnu99 -g -c LibDisk.c

MiniFAT.o: MiniFAT.c MiniFAT.h LibDisk.h
	$(CC) $(CFLAGS) -c MiniFAT.c

test_partA: test_partA.c MiniFAT.o LibDisk.o
	$(CC) $(CFLAGS) -o $@ test_partA.c MiniFAT.o LibDisk.o

test_frag: test_frag.c MiniFAT.o LibDisk.o
	$(CC) $(CFLAGS) -o $@ test_frag.c MiniFAT.o LibDisk.o

tests/test_api: tests/test_api.c MiniFAT.o LibDisk.o
	$(CC) $(CFLAGS) -o $@ tests/test_api.c MiniFAT.o LibDisk.o

layout: layout.c MiniFAT.h LibDisk.o
	$(CC) $(CFLAGS) -o $@ layout.c LibDisk.o

disksched: disksched.c
	$(CC) $(CFLAGS) -o $@ disksched.c

fsserver: fsserver.c MiniFAT.o LibDisk.o
	$(CC) $(CFLAGS) -o $@ fsserver.c MiniFAT.o LibDisk.o

fsclient: fsclient.c
	$(CC) $(CFLAGS) -o $@ fsclient.c

test: all
	./tests/test_api
	./tests/test_partC.sh

clean:
	rm -f $(PROGS) *.o *.disk trace.txt trace_*.txt read_*.txt

.PHONY: all test clean
