#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>     // open() and flags such as O_RDONLY and O_RDWR
#include <unistd.h>    // close(), read(), write(), lseek(), ftruncate()
#include <sys/types.h> // types such as off_t
#include <sys/stat.h>  // fstat() and file permission constants
#include <errno.h>     // errno, if you inspect the cause of a system-call failure

#define BLOCKSIZE 256
//need to pass buffers into readBlock and writeBlock that are BLOCKSIZE bytes long
#define FAILURE -1
//Return value indicating a function failed.
//A custom error code system must be implemented. 
//FAILURE is a placeholder for a negative integer indicating a function failed.

int openDisk(char *filename, int nBytes);
int closeDisk(int disk);
int readBlock(int disk, int bNum, void *block);
int writeBlock(int disk, int bNum, void *block);


int openDisk(char *filename, int nBytes) {
    /* Open a UNIX file.
     *param filename: The name of the file to open.
     *param nBytes: The number of bytes to use from the file to simulate a disk.
     *retval on success: the file descriptor of the opened file filename (non-negative integer).
     *retval on failure: FAILURE (placeholder).
     * 
     * nBytes:
     * Use the first nBytes of the file to simulate a disk.
     * nBytes must be a multiple of BLOCKSIZE. If it is not, round it down to the next multiple of BLOCKSIZE.
     * If the next lowest multiple of BLOCKSIZE is less than BLOCKSIZE, return FAILURE.
     * If nBytes > BLOCKSIZE and a file named filename already exists, overwrite the existing file's content.
     * If nBytes = 0, you are opening an existing disk. In this case, DO NOT OVERWRITE existing data.
     * If nBytes = 0 AND the file does not exist, return FAILURE.
     * 
     * 
     * create function closeDisk AFTER IMPLEMENTING openDisk.
     * 
     */
}

int closeDisk(int disk) {
    /* Close the UNIX file opened in openDisk.
     * param disk: the file descriptor of the open file to be closed.
     * retval on success: 0
     * retval on failure: FAILURE (placeholder).
     *
     * Implementation depends on openDisk implementation.
     * Functionality includes:
     *      freeing resources allocated in openDisk
     *      closing the open file's file descriptor
     */
}

int readBlock(int disk, int bNum, void *block) {
    /* Read data from a block on the disk.
     *
     *param disk: the number of the disk to be read from.
     *param bNum: the logical block within that disk to be read from.
     *param *block: a pointer to a buffer where the data we read from disk is copied to.
     *retval on success: 0
     *retval on failure: FAILURE (placeholder).
     *
     *
     * Read an entire block (size BLOCKSIZE) from the open disk (disk) and copy it into the buffer (block).
     * 
     * block must be at least BLOCKSIZE bytes long.
     * bNum is the logical block number to be read. 
     * 
     * LOGICAL TO PHYSICAL BLOCK TRANSLATION:
     * bNum * BLOCKSIZE is the offset in bytes from the beginning of the disk.
     * 
     * If the disk is unavailable (it has not been opened), return FAILURE.
     * 
     */
}

int writeBlock(int disk, int bNum, void *block) {

    /* Write data to a block on the disk.
     *
     * param disk: the number of the disk to be written to.
     * param bNum: the logical block within that disk to be written to.
     * param *block: a pointer to a buffer containing the data to be written to the disk.
     * retval on success: 0
     * retval on failure: FAILURE (placeholder).
     *
     * block must be BLOCKSIZE bytes long.
     * LOGICAL TO PHYSICAL BLOCK TRANSLATION is the same as readBlock.
     *
     *
     */

}