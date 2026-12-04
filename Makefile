CC = gcc
CFLAGS = -Wall -g
PROG = diskTest
OBJS = diskTest.o libDisk.o

$(PROG): $(OBJS)
	$(CC) $(CFLAGS) -o $(PROG) $(OBJS)

diskTest.o: diskTest.c libDisk.h
	$(CC) $(CFLAGS) -c -o $@ $<

TinyFS.o: TinyFS.c TinyFS.h libDisk.h tinyFS_errno.h
	$(CC) $(CFLAGS) -c -o $@ $<

libDisk.o: libDisk.c libDisk.h tinyFS_errno.h
	$(CC) $(CFLAGS) -c -o $@ $<

tfsTest: tfsTest.c TinyFS.o libDisk.o
	$(CC) $(CFLAGS) -o $@ $^
