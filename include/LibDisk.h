/*
 * LibDisk.h - STAND-IN for the simulated disk given in the earlier lab.
 * Replace this file (and LibDisk.c, Make.LibDisk) with the lab's own copies.
 * Same functions, constants and error names as the lab library.
 */
#ifndef __Disk_H__
#define __Disk_H__

#define SECTOR_SIZE 512
#define NUM_SECTORS 10000

typedef enum {
    E_MEM_OP,
    E_INVALID_PARAM,
    E_OPENING_FILE,
    E_WRITING_FILE,
    E_READING_FILE
} Disk_Error_t;

extern Disk_Error_t diskErrno;

int Disk_Init();
int Disk_Save(char *file);
int Disk_Load(char *file);
int Disk_Write(int sector, char *buffer);
int Disk_Read(int sector, char *buffer);

#endif
