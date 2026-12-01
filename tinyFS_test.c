#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "TinyFS.h"
#include "tinyFS_errno.h"

int main(void) {
    char disk_name[] = "/tmp/tinyfs_test_XXXXXX";
    char data[900];
    char byte;
    int disk;
    int file;
    int second;

    /*use a unique temporary file so the test does not overwrite a disk*/
    disk = mkstemp(disk_name);
    assert(disk >= 0);
    assert(close(disk) == 0);

    for (int i = 0; i < 900; i++) {
        data[i] = 'A' + i % 26;
    }

    /*format a disk, create a file, and write across multiple blocks*/
    assert(tfs_mkfs(disk_name, 5 * BLOCKSIZE) == 0);
    assert(tfs_mount(disk_name) == 0);
    assert(tfs_mount(disk_name) == TFS_ERR_ALREADY_MOUNTED);
    file = tfs_openFile("testfile");
    assert(file >= 0);
    assert(tfs_writeFile(file, data, 600) == 0);

    /*verify every byte, including the block boundaries and end of file*/
    for (int i = 0; i < 600; i++) {
        assert(tfs_readByte(file, &byte) == 0);
        assert(byte == data[i]);
    }
    assert(tfs_readByte(file, &byte) == TFS_ERR_END_OF_FILE);
    assert(tfs_seek(file, 251) == 0);
    assert(tfs_readByte(file, &byte) == 0 && byte == data[251]);
    assert(tfs_readByte(file, &byte) == 0 && byte == data[252]);

    /*the disk is full; a failed overwrite must keep the old file*/
    assert(tfs_openFile("another") == TFS_ERR_DISK_FULL);
    assert(tfs_writeFile(file, data, 900) == TFS_ERR_DISK_FULL);
    assert(tfs_seek(file, 0) == 0);
    assert(tfs_readByte(file, &byte) == 0 && byte == data[0]);

    /*close and remount to check that the contents remain on disk*/
    assert(tfs_closeFile(file) == 0);
    assert(tfs_readByte(file, &byte) == TFS_ERR_BAD_DESCRIPTOR);
    assert(tfs_unmount() == 0);
    assert(tfs_mount(disk_name) == 0);
    file = tfs_openFile("testfile");
    assert(file >= 0);
    for (int i = 0; i < 600; i++) {
        assert(tfs_readByte(file, &byte) == 0 && byte == data[i]);
    }

    /*deleting returns the inode and data blocks for another file*/
    second = tfs_openFile("testfile");
    assert(second >= 0);
    assert(tfs_deleteFile(file) == 0);
    assert(tfs_readByte(second, &byte) == TFS_ERR_BAD_DESCRIPTOR);
    file = tfs_openFile("another");
    assert(file >= 0 && tfs_writeFile(file, data, 600) == 0);
    assert(tfs_writeFile(file, NULL, 0) == 0);
    assert(tfs_readByte(file, &byte) == TFS_ERR_END_OF_FILE);
    assert(tfs_deleteFile(file) == 0);
    assert(tfs_unmount() == 0);

    assert(unlink(disk_name) == 0);
    printf("TinyFS core tests passed.\n");
    return 0;
}
