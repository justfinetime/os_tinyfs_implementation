#include <string.h>
#include <stdlib.h>

#include "TinyFS.h"
#include "libDisk.h"
#include "tinyFS_errno.h"

#define SUPERBLOCK 1
#define INODE 2
#define FILE_EXTENT 3
#define FREE_BLOCK 4
#define MAGIC_NUMBER 0x44
#define MAX_BLOCKS 256
#define EXTENT_DATA_SIZE 252

/*only one filesystem can be mounted at a time*/
static int mounted_disk = -1;

/*each open call gets its own descriptor and file position*/
struct open_file {
    int descriptor;
    int inode_block;
    int position;
    struct open_file *next;
};

static struct open_file *open_files = NULL;

/*remove all open-file entries when the filesystem is unmounted*/
static void clear_open_files(void) {
    struct open_file *current = open_files;
    while (current != NULL) {
        struct open_file *next = current->next;
        free(current);
        current = next;
    }
    open_files = NULL;
}

/*create an inode in the first free block and advance the free list*/
static int create_inode(char *name, int *inode_number) {
    unsigned char superblock[BLOCKSIZE];
    unsigned char free_block[BLOCKSIZE];
    unsigned char inode[BLOCKSIZE];
    int block_count;
    int first_free;

    if (readBlock(mounted_disk, 0, superblock) < 0) {
        return TFS_ERR_READ;
    }
    block_count = superblock[4] | (superblock[5] << 8);
    first_free = superblock[8];
    if (first_free == 0) {
        return TFS_ERR_DISK_FULL;
    }
    if (block_count < 1 || block_count > MAX_BLOCKS || first_free >= block_count) {
        return TFS_ERR_INVALID_FORMAT;
    }
    if (readBlock(mounted_disk, first_free, free_block) < 0) {
        return TFS_ERR_READ;
    }
    if (free_block[0] != FREE_BLOCK || free_block[1] != MAGIC_NUMBER ||
        free_block[2] >= block_count || free_block[2] == first_free) {
        return TFS_ERR_INVALID_FORMAT;
    }

    /*save the next free block before replacing this block with an inode*/
    memset(inode, 0, BLOCKSIZE);
    inode[0] = INODE;
    inode[1] = MAGIC_NUMBER;
    memcpy(&inode[4], name, strlen(name));
    if (writeBlock(mounted_disk, first_free, inode) < 0) {
        return TFS_ERR_WRITE;
    }
    superblock[8] = free_block[2];
    if (writeBlock(mounted_disk, 0, superblock) < 0) {
        /*try to restore the free block if updating the superblock fails*/
        writeBlock(mounted_disk, first_free, free_block);
        return TFS_ERR_WRITE;
    }

    *inode_number = first_free;
    return 0;
}

int tfs_mkfs(char *filename, int nBytes) {
    unsigned char block[BLOCKSIZE];
    int block_count;
    int disk;

    /*byte 2 holds a block number, so it can link up to block 255*/
    if (filename == NULL || nBytes < BLOCKSIZE || nBytes / BLOCKSIZE > MAX_BLOCKS) {
        return TFS_ERR_INVALID_ARGUMENT;
    }

    block_count = nBytes / BLOCKSIZE;
    disk = openDisk(filename, nBytes);
    if (disk < 0) {
        return TFS_ERR_OPEN;
    }

    /*write the superblock and the first free block number*/
    memset(block, 0, BLOCKSIZE);
    block[0] = SUPERBLOCK;
    block[1] = MAGIC_NUMBER;
    block[4] = block_count & 0xff;
    block[5] = (block_count >> 8) & 0xff;
    if (block_count > 1) {
        block[8] = 1;
    }
    if (writeBlock(disk, 0, block) < 0) {
        closeDisk(disk);
        return TFS_ERR_WRITE;
    }

    /*link all remaining blocks into the free list*/
    for (int i = 1; i < block_count; i++) {
        memset(block, 0, BLOCKSIZE);
        block[0] = FREE_BLOCK;
        block[1] = MAGIC_NUMBER;
        if (i + 1 < block_count) {
            block[2] = i + 1;
        }
        if (writeBlock(disk, i, block) < 0) {
            closeDisk(disk);
            return TFS_ERR_WRITE;
        }
    }

    if (closeDisk(disk) < 0) {
        return TFS_ERR_CLOSE;
    }
    return 0;
}

int tfs_mount(char *diskname) {
    unsigned char block[BLOCKSIZE];
    int disk;

    if (mounted_disk >= 0) {
        return TFS_ERR_ALREADY_MOUNTED;
    }
    if (diskname == NULL) {
        return TFS_ERR_INVALID_ARGUMENT;
    }

    disk = openDisk(diskname, 0);
    if (disk < 0) {
        return TFS_ERR_OPEN;
    }

    /*block 0 must be a TinyFS superblock*/
    if (readBlock(disk, 0, block) < 0) {
        closeDisk(disk);
        return TFS_ERR_READ;
    }
    if (block[0] != SUPERBLOCK || block[1] != MAGIC_NUMBER) {
        closeDisk(disk);
        return TFS_ERR_INVALID_FORMAT;
    }

    mounted_disk = disk;
    return 0;
}

int tfs_unmount(void) {
    if (mounted_disk < 0) {
        return TFS_ERR_NOT_MOUNTED;
    }

    if (closeDisk(mounted_disk) < 0) {
        return TFS_ERR_CLOSE;
    }
    mounted_disk = -1;
    clear_open_files();
    return 0;
}

fileDescriptor tfs_openFile(char *name) {
    unsigned char block[BLOCKSIZE];
    struct open_file *entry;
    struct open_file *current;
    int block_count;
    int inode_number = 0;
    int descriptor = 0;
    int used;
    int result;
    size_t length;

    if (mounted_disk < 0) {
        return TFS_ERR_NOT_MOUNTED;
    }
    if (name == NULL) {
        return TFS_ERR_INVALID_ARGUMENT;
    }
    length = strlen(name);
    if (length == 0 || length > 8) {
        return TFS_ERR_INVALID_ARGUMENT;
    }
    /*file names may contain only letters and numbers*/
    for (size_t i = 0; i < length; i++) {
        if (!((name[i] >= 'a' && name[i] <= 'z') ||
              (name[i] >= 'A' && name[i] <= 'Z') ||
              (name[i] >= '0' && name[i] <= '9'))) {
            return TFS_ERR_INVALID_ARGUMENT;
        }
    }

    /*allocate the table entry before creating a file on disk*/
    entry = malloc(sizeof(struct open_file));
    if (entry == NULL) {
        return TFS_ERR_NO_MEMORY;
    }
    if (readBlock(mounted_disk, 0, block) < 0) {
        free(entry);
        return TFS_ERR_READ;
    }
    block_count = block[4] | (block[5] << 8);
    if (block_count < 1 || block_count > MAX_BLOCKS) {
        free(entry);
        return TFS_ERR_INVALID_FORMAT;
    }

    /*find an existing inode by scanning the flat filesystem*/
    for (int i = 1; i < block_count; i++) {
        if (readBlock(mounted_disk, i, block) < 0) {
            free(entry);
            return TFS_ERR_READ;
        }
        if (block[0] == INODE && block[1] == MAGIC_NUMBER &&
            memcmp(&block[4], name, length) == 0 && block[4 + length] == 0) {
            inode_number = i;
            break;
        }
    }
    if (inode_number == 0) {
        result = create_inode(name, &inode_number);
        if (result < 0) {
            free(entry);
            return result;
        }
    }

    /*find an unused descriptor; different opens have separate positions*/
    do {
        used = 0;
        current = open_files;
        while (current != NULL) {
            if (current->descriptor == descriptor) {
                used = 1;
                descriptor++;
                break;
            }
            current = current->next;
        }
    } while (used);

    entry->descriptor = descriptor;
    entry->inode_block = inode_number;
    entry->position = 0;
    entry->next = open_files;
    open_files = entry;
    return descriptor;
}

int tfs_closeFile(fileDescriptor FD) {
    struct open_file *current = open_files;
    struct open_file *previous = NULL;

    if (mounted_disk < 0) {
        return TFS_ERR_NOT_MOUNTED;
    }
    /*unlink the matching entry and release its memory*/
    while (current != NULL) {
        if (current->descriptor == FD) {
            if (previous == NULL) {
                open_files = current->next;
            } else {
                previous->next = current->next;
            }
            free(current);
            return 0;
        }
        previous = current;
        current = current->next;
    }
    return TFS_ERR_BAD_DESCRIPTOR;
}

int tfs_writeFile(fileDescriptor FD, char *buffer, int size) {
    struct open_file *entry;
    unsigned char superblock[BLOCKSIZE];
    unsigned char inode[BLOCKSIZE];
    unsigned char block[BLOCKSIZE];
    int available[MAX_BLOCKS];
    int seen[MAX_BLOCKS] = {0};
    int block_count;
    int available_count = 0;
    int old_count;
    int needed;
    int next;
    int bytes_copied = 0;

    if (mounted_disk < 0) {
        return TFS_ERR_NOT_MOUNTED;
    }
    if (size < 0 || (size > 0 && buffer == NULL)) {
        return TFS_ERR_INVALID_ARGUMENT;
    }
    /*find the open file with this descriptor*/
    entry = open_files;
    while (entry != NULL && entry->descriptor != FD) {
        entry = entry->next;
    }
    if (entry == NULL) {
        return TFS_ERR_BAD_DESCRIPTOR;
    }
    if (readBlock(mounted_disk, 0, superblock) < 0 ||
        readBlock(mounted_disk, entry->inode_block, inode) < 0) {
        return TFS_ERR_READ;
    }
    block_count = superblock[4] | (superblock[5] << 8);
    if (block_count < 1 || block_count > MAX_BLOCKS ||
        inode[0] != INODE || inode[1] != MAGIC_NUMBER) {
        return TFS_ERR_INVALID_FORMAT;
    }

    /*count the blocks needed without overflowing when size is large*/
    needed = size / EXTENT_DATA_SIZE;
    if (size % EXTENT_DATA_SIZE != 0) {
        needed++;
    }
    if (needed > block_count - 1) {
        return TFS_ERR_DISK_FULL;
    }

    /*collect the file's old extents so they can be reused*/
    next = inode[17];
    while (next != 0) {
        if (next >= block_count || seen[next]) {
            return TFS_ERR_INVALID_FORMAT;
        }
        seen[next] = 1;
        if (readBlock(mounted_disk, next, block) < 0) {
            return TFS_ERR_READ;
        }
        if (block[0] != FILE_EXTENT || block[1] != MAGIC_NUMBER) {
            return TFS_ERR_INVALID_FORMAT;
        }
        available[available_count++] = next;
        next = block[2];
    }

    old_count = available_count;
    /*take only as many free blocks as the new contents need*/
    next = superblock[8];
    while (available_count < needed && next != 0) {
        if (next >= block_count || seen[next]) {
            return TFS_ERR_INVALID_FORMAT;
        }
        seen[next] = 1;
        if (readBlock(mounted_disk, next, block) < 0) {
            return TFS_ERR_READ;
        }
        if (block[0] != FREE_BLOCK || block[1] != MAGIC_NUMBER) {
            return TFS_ERR_INVALID_FORMAT;
        }
        available[available_count++] = next;
        next = block[2];
    }
    if (needed > available_count) {
        return TFS_ERR_DISK_FULL;
    }

    /*write the new extent chain, zeroing unused bytes in the last block*/
    for (int i = 0; i < needed; i++) {
        int amount = size - bytes_copied;
        if (amount > EXTENT_DATA_SIZE) {
            amount = EXTENT_DATA_SIZE;
        }
        memset(block, 0, BLOCKSIZE);
        block[0] = FILE_EXTENT;
        block[1] = MAGIC_NUMBER;
        if (i + 1 < needed) {
            block[2] = available[i + 1];
        }
        memcpy(&block[4], buffer + bytes_copied, amount);
        if (writeBlock(mounted_disk, available[i], block) < 0) {
            return TFS_ERR_WRITE;
        }
        bytes_copied += amount;
    }

    /*return unused old extents to the front of the free list*/
    for (int i = needed; i < old_count; i++) {
        memset(block, 0, BLOCKSIZE);
        block[0] = FREE_BLOCK;
        block[1] = MAGIC_NUMBER;
        if (i + 1 < old_count) {
            block[2] = available[i + 1];
        } else {
            block[2] = next;
        }
        if (writeBlock(mounted_disk, available[i], block) < 0) {
            return TFS_ERR_WRITE;
        }
    }
    superblock[8] = next;
    if (needed < old_count) {
        superblock[8] = available[needed];
    }
    inode[13] = size & 0xff;
    inode[14] = (size >> 8) & 0xff;
    inode[15] = (size >> 16) & 0xff;
    inode[16] = (size >> 24) & 0xff;
    inode[17] = 0;
    if (needed > 0) {
        inode[17] = available[0];
    }
    if (writeBlock(mounted_disk, 0, superblock) < 0 ||
        writeBlock(mounted_disk, entry->inode_block, inode) < 0) {
        return TFS_ERR_WRITE;
    }
    entry->position = 0;
    return 0;
}

int tfs_readByte(fileDescriptor FD, char *buffer) {
    struct open_file *entry;
    unsigned char inode[BLOCKSIZE];
    unsigned char block[BLOCKSIZE];
    unsigned int size;
    int block_number;
    int block_index;

    if (mounted_disk < 0) {
        return TFS_ERR_NOT_MOUNTED;
    }
    if (buffer == NULL) {
        return TFS_ERR_INVALID_ARGUMENT;
    }
    /*find the open file with this descriptor*/
    entry = open_files;
    while (entry != NULL && entry->descriptor != FD) {
        entry = entry->next;
    }
    if (entry == NULL) {
        return TFS_ERR_BAD_DESCRIPTOR;
    }
    if (readBlock(mounted_disk, entry->inode_block, inode) < 0) {
        return TFS_ERR_READ;
    }
    if (inode[0] != INODE || inode[1] != MAGIC_NUMBER) {
        return TFS_ERR_INVALID_FORMAT;
    }

    /*file size is stored in four little-endian bytes*/
    size = (unsigned int)inode[13] | ((unsigned int)inode[14] << 8) |
           ((unsigned int)inode[15] << 16) | ((unsigned int)inode[16] << 24);
    if ((unsigned int)entry->position >= size) {
        return TFS_ERR_END_OF_FILE;
    }

    /*follow the extent chain to the block containing the current position*/
    block_number = inode[17];
    block_index = entry->position / EXTENT_DATA_SIZE;
    for (int i = 0; i <= block_index; i++) {
        if (block_number == 0) {
            return TFS_ERR_INVALID_FORMAT;
        }
        if (readBlock(mounted_disk, block_number, block) < 0) {
            return TFS_ERR_READ;
        }
        if (block[0] != FILE_EXTENT || block[1] != MAGIC_NUMBER) {
            return TFS_ERR_INVALID_FORMAT;
        }
        block_number = block[2];
    }

    *buffer = block[4 + entry->position % EXTENT_DATA_SIZE];
    entry->position++;
    return 0;
}

int tfs_seek(fileDescriptor FD, int offset) {
    struct open_file *entry;

    if (mounted_disk < 0) {
        return TFS_ERR_NOT_MOUNTED;
    }
    if (offset < 0) {
        return TFS_ERR_INVALID_ARGUMENT;
    }
    /*find the open file with this descriptor*/
    entry = open_files;
    while (entry != NULL && entry->descriptor != FD) {
        entry = entry->next;
    }
    if (entry == NULL) {
        return TFS_ERR_BAD_DESCRIPTOR;
    }

    /*positions at or past the end are allowed; reading there returns EOF*/
    entry->position = offset;
    return 0;
}

int tfs_deleteFile(fileDescriptor FD) {
    struct open_file *entry = open_files;
    struct open_file *current;
    struct open_file *previous;
    unsigned char superblock[BLOCKSIZE];
    unsigned char block[BLOCKSIZE];
    int inode_number;
    int result;

    if (mounted_disk < 0) {
        return TFS_ERR_NOT_MOUNTED;
    }
    /*find the inode belonging to this descriptor*/
    while (entry != NULL && entry->descriptor != FD) {
        entry = entry->next;
    }
    if (entry == NULL) {
        return TFS_ERR_BAD_DESCRIPTOR;
    }
    inode_number = entry->inode_block;

    /*an empty write returns all of the file's data blocks to the free list*/
    result = tfs_writeFile(FD, NULL, 0);
    if (result < 0) {
        return result;
    }
    if (readBlock(mounted_disk, 0, superblock) < 0) {
        return TFS_ERR_READ;
    }

    /*return the inode block to the front of the free list too*/
    memset(block, 0, BLOCKSIZE);
    block[0] = FREE_BLOCK;
    block[1] = MAGIC_NUMBER;
    block[2] = superblock[8];
    if (writeBlock(mounted_disk, inode_number, block) < 0) {
        return TFS_ERR_WRITE;
    }
    superblock[8] = inode_number;
    if (writeBlock(mounted_disk, 0, superblock) < 0) {
        return TFS_ERR_WRITE;
    }

    /*invalidate every descriptor that refers to the deleted file*/
    current = open_files;
    previous = NULL;
    while (current != NULL) {
        if (current->inode_block == inode_number) {
            struct open_file *removed = current;
            current = current->next;
            if (previous == NULL) {
                open_files = current;
            } else {
                previous->next = current;
            }
            free(removed);
        } else {
            previous = current;
            current = current->next;
        }
    }
    return 0;
}
