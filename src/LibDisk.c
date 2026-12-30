#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "LibDisk.h"

Disk_Error_t diskErrno;
static char *image = NULL;

static int fail(Disk_Error_t code) { diskErrno = code; return -1; }

int Disk_Init()
{
    image = calloc(NUM_SECTORS, SECTOR_SIZE);
    return image ? 0 : fail(E_MEM_OP);
}

int Disk_Save(char *file)
{
    FILE *fp;
    size_t n;
    if (file == NULL) return fail(E_INVALID_PARAM);
    if ((fp = fopen(file, "w")) == NULL) return fail(E_OPENING_FILE);
    n = fwrite(image, SECTOR_SIZE, NUM_SECTORS, fp);
    fclose(fp);
    return n == NUM_SECTORS ? 0 : fail(E_WRITING_FILE);
}

int Disk_Load(char *file)
{
    FILE *fp;
    size_t n;
    if (file == NULL) return fail(E_INVALID_PARAM);
    if ((fp = fopen(file, "r")) == NULL) return fail(E_OPENING_FILE);
    n = fread(image, SECTOR_SIZE, NUM_SECTORS, fp);
    fclose(fp);
    return n == NUM_SECTORS ? 0 : fail(E_READING_FILE);
}

int Disk_Read(int sector, char *buffer)
{
    if (sector < 0 || sector >= NUM_SECTORS || buffer == NULL) return fail(E_INVALID_PARAM);
    memcpy(buffer, image + (size_t)sector * SECTOR_SIZE, SECTOR_SIZE);
    return 0;
}

int Disk_Write(int sector, char *buffer)
{
    if (sector < 0 || sector >= NUM_SECTORS || buffer == NULL) return fail(E_INVALID_PARAM);
    memcpy(image + (size_t)sector * SECTOR_SIZE, buffer, SECTOR_SIZE);
    return 0;
}
