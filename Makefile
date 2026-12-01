CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -g

.PHONY: all demos test clean

# The libraries can be compiled now; executable drivers will be added later.
all: libDisk.o TinyFS.o

libDisk.o: libDisk.c libDisk.h tinyFS_errno.h
	$(CC) $(CFLAGS) -c $< -o $@

TinyFS.o: TinyFS.c TinyFS.h libDisk.h tinyFS_errno.h
	$(CC) $(CFLAGS) -c $< -o $@

tinyFS_test: tinyFS_test.c TinyFS.o libDisk.o
	$(CC) $(CFLAGS) $^ -o $@

test: tinyFS_test
	./tinyFS_test

# Each driver needs a main() function. Add these source files as the project
# develops, then run `make demos` to build the required executables.
demos: libDisk tinyFS tinyFSDemo

libDisk: libDisk_main.c libDisk.o
	$(CC) $(CFLAGS) $^ -o $@

tinyFS: tinyFS_main.c TinyFS.o libDisk.o
	$(CC) $(CFLAGS) $^ -o $@

tinyFSDemo: tinyFSDemo.c TinyFS.o libDisk.o
	$(CC) $(CFLAGS) $^ -o $@

clean:
	rm -f libDisk.o TinyFS.o libDisk tinyFS tinyFSDemo tinyFS_test
