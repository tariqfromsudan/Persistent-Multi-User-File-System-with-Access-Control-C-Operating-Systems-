#ifndef MINIFAT_H
#define MINIFAT_H

#include "LibDisk.h"

/* ---- Limits (from the manual) ---- */
#define MAX_NAME      24                /* 23 characters + '\0'        */
#define MAX_FILES     64
#define MAX_CLUSTERS  64                /* largest file, in clusters   */
#define MAX_FILE_SIZE (MAX_CLUSTERS * SECTOR_SIZE)
#define MAX_OPEN      16

/* ---- Allocation policies ---- */
#define FIRST_FIT 0
#define NEXT_FIT  1

/* ---- FAT entry values: any other value is the next cluster number ---- */
#define FAT_FREE 0
#define FAT_END  (-1)

/* ---- Disk layout: | superblock | FAT (k sectors) | root dir (4) | data | ----
 * Every data cluster costs 1 sector plus 4 bytes of FAT, so one FAT sector
 * serves FAT_PER_SECTOR clusters. The sectors left after the superblock and the
 * directory are shared by k FAT sectors and D data sectors:
 *     k + D = NUM_SECTORS - 5    and    k * FAT_PER_SECTOR >= D
 * which gives k = ceil((NUM_SECTORS - 5) / (FAT_PER_SECTOR + 1)).            */
#define MAGIC          0x4D464154       /* the letters "MFAT" */
#define FAT_PER_SECTOR ((int)(SECTOR_SIZE / sizeof(int)))
#define DIR_SECTORS    4
#define REST           (NUM_SECTORS - 1 - DIR_SECTORS)
#define FAT_SECTORS    ((REST + FAT_PER_SECTOR) / (FAT_PER_SECTOR + 1))
#define FAT_START      1
#define DIR_START      (FAT_START + FAT_SECTORS)
#define DATA_START     (DIR_START + DIR_SECTORS)
#define NUM_CLUSTERS   (NUM_SECTORS - DATA_START)

typedef struct {                        /* sector 0 */
    int magic;
    int numClusters;
} SuperBlock;

typedef struct {                        /* 32 bytes, 16 per sector */
    char name[MAX_NAME];                /* name[0] == '\0' means unused     */
    int  first;                         /* first cluster, FAT_END if empty  */
    int  size;                          /* file size in bytes               */
} DirEntry;

#define DIR_PER_SECTOR ((int)(SECTOR_SIZE / sizeof(DirEntry)))

typedef enum {
    E_GENERAL = 1, E_EXISTS, E_NAME_INVALID, E_DIR_FULL, E_NOT_FOUND,
    E_TOO_MANY_OPEN, E_BAD_FD, E_NO_SPACE, E_FILE_TOO_BIG, E_FILE_IN_USE,
    E_BUFFER_TOO_SMALL
} FS_Error_t;

extern int fsErrno;

/* ---- API required by the manual ---- */
int FS_Mount(char *diskfile, int policy);
int FS_Unmount(void);
int F_Create(char *name);
int F_Open(char *name);
int F_Read(int fd, void *buf, int size);
int F_Write(int fd, void *buf, int size);
int F_Close(int fd);
int F_Delete(char *name);
int F_List(char *buf, int size);        /* buf receives DirEntry records */
int FS_FreeClusters(void);

/* ---- Small additions of ours ---- */
int FS_Sync(void);                      /* save to disk without unmounting      */
int FS_CountFragments(char *name);      /* groups of neighbouring clusters      */
const char *FS_ErrorName(int code);     /* E_NOT_FOUND -> "NOT_FOUND"           */

/* ---- Part B: every MiniFAT disk access goes through these ---- */
int Trace_Read(int sector, char *buf);
int Trace_Write(int sector, char *buf);

#endif
