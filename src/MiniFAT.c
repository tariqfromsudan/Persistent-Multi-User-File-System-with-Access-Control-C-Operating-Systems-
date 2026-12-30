#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include "MiniFAT.h"

int fsErrno;

/* One open-file table entry. The slot number is the file descriptor. */
typedef struct {
    int used;
    int dirIndex;       /* which directory entry this file is */
    int first;          /* first cluster of its chain         */
    int size;           /* file size in bytes                 */
    int pointer;        /* current position in the file       */
} OpenFile;

/* The FAT and directory are kept in memory while mounted and every change
 * is also written to its disk sector straight away. */
static int      fat[FAT_SECTORS * FAT_PER_SECTOR];
static DirEntry dir[MAX_FILES];
static OpenFile openTable[MAX_OPEN];
static int  mounted = 0;
static int  diskReady = 0;
static int  allocPolicy;
static int  lastAllocated;              /* used by next-fit */
static char diskName[256];

/* ------------------------------------------------------------------ */
/* Part B: traced disk access                                          */
/* ------------------------------------------------------------------ */
static void trace(int sector)
{
    FILE *fp = fopen("trace.txt", "a");
    if (fp != NULL) {
        fprintf(fp, "%d\n", sector);
        fclose(fp);
    }
}

int Trace_Read(int sector, char *buf)
{
    trace(sector);
    return Disk_Read(sector, buf);
}

int Trace_Write(int sector, char *buf)
{
    trace(sector);
    return Disk_Write(sector, buf);
}

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */
static int error(int code)
{
    fsErrno = code;
    return -1;
}

const char *FS_ErrorName(int code)
{
    static const char *names[] = {
        "OK", "GENERAL", "EXISTS", "NAME_INVALID", "DIR_FULL", "NOT_FOUND",
        "TOO_MANY_OPEN", "BAD_FD", "NO_SPACE", "FILE_TOO_BIG", "FILE_IN_USE",
        "BUFFER_TOO_SMALL"
    };
    if (code < 0 || code > E_BUFFER_TOO_SMALL) return "UNKNOWN";
    return names[code];
}

/* Change one FAT entry in memory and write the sector that holds it. */
static void setFat(int cluster, int value)
{
    int sector = cluster / FAT_PER_SECTOR;
    fat[cluster] = value;
    Trace_Write(FAT_START + sector, (char *)&fat[sector * FAT_PER_SECTOR]);
}

/* Write the directory sector that holds entry i. */
static void saveDir(int i)
{
    int sector = i / DIR_PER_SECTOR;
    Trace_Write(DIR_START + sector, (char *)&dir[sector * DIR_PER_SECTOR]);
}

static int findFile(char *name)
{
    int i;
    for (i = 0; i < MAX_FILES; i++)
        if (dir[i].name[0] != '\0' && strcmp(dir[i].name, name) == 0)
            return i;
    return -1;
}

static int validName(char *name)
{
    int i;
    if (name == NULL || name[0] == '\0' || strlen(name) >= MAX_NAME) return 0;
    for (i = 0; name[i] != '\0'; i++)
        if (!isalnum((unsigned char)name[i]) && strchr(".-_", name[i]) == NULL)
            return 0;
    return 1;
}

static int validFd(int fd)
{
    return fd >= 0 && fd < MAX_OPEN && openTable[fd].used;
}

static int clustersFor(int bytes)
{
    return (bytes + SECTOR_SIZE - 1) / SECTOR_SIZE;     /* round up */
}

/* Find a free cluster with the chosen policy and mark it as the end of a
 * chain. Returns the cluster number, or -1 if the disk is full. */
static int allocateCluster(void)
{
    int i, c, start;

    start = (allocPolicy == NEXT_FIT) ? lastAllocated + 1 : 0;
    for (i = 0; i < NUM_CLUSTERS; i++) {
        c = (start + i) % NUM_CLUSTERS;         /* wrap round at the end */
        if (fat[c] == FAT_FREE) {
            setFat(c, FAT_END);
            lastAllocated = c;
            return c;
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Mount and unmount                                                   */
/* ------------------------------------------------------------------ */
static int format(void)
{
    char buf[SECTOR_SIZE];
    SuperBlock sb;
    int i;

    memset(buf, 0, sizeof buf);
    sb.magic = MAGIC;
    sb.numClusters = NUM_CLUSTERS;
    memcpy(buf, &sb, sizeof sb);
    Trace_Write(0, buf);

    memset(fat, 0, sizeof fat);
    fat[0] = FAT_END;           /* reserved: a link to cluster 0 would look free */
    for (i = 0; i < FAT_SECTORS; i++)
        Trace_Write(FAT_START + i, (char *)&fat[i * FAT_PER_SECTOR]);

    memset(dir, 0, sizeof dir);
    for (i = 0; i < DIR_SECTORS; i++)
        Trace_Write(DIR_START + i, (char *)&dir[i * DIR_PER_SECTOR]);

    return Disk_Save(diskName);
}

static int loadTables(void)
{
    char buf[SECTOR_SIZE];
    SuperBlock sb;
    int i;

    if (Disk_Load(diskName) != 0 || Trace_Read(0, buf) != 0) return -1;
    memcpy(&sb, buf, sizeof sb);
    if (sb.magic != MAGIC || sb.numClusters != NUM_CLUSTERS) return -1;

    for (i = 0; i < FAT_SECTORS; i++)
        Trace_Read(FAT_START + i, (char *)&fat[i * FAT_PER_SECTOR]);
    for (i = 0; i < DIR_SECTORS; i++)
        Trace_Read(DIR_START + i, (char *)&dir[i * DIR_PER_SECTOR]);
    return 0;
}

int FS_Mount(char *diskfile, int policy)
{
    int result;

    if (mounted || diskfile == NULL || strlen(diskfile) >= sizeof diskName)
        return error(E_GENERAL);
    if (policy != FIRST_FIT && policy != NEXT_FIT) return error(E_GENERAL);

    if (!diskReady) {                   /* Disk_Init is called only once */
        if (Disk_Init() != 0) return error(E_GENERAL);
        diskReady = 1;
    }
    strcpy(diskName, diskfile);

    if (access(diskfile, F_OK) == 0)
        result = loadTables();
    else
        result = format();              /* no such file: make a new disk */
    if (result != 0) return error(E_GENERAL);

    memset(openTable, 0, sizeof openTable);
    allocPolicy = policy;
    lastAllocated = 0;
    mounted = 1;
    return 0;
}

int FS_Sync(void)
{
    if (!mounted || Disk_Save(diskName) != 0) return error(E_GENERAL);
    return 0;
}

int FS_Unmount(void)
{
    if (FS_Sync() != 0) return -1;
    mounted = 0;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Files                                                               */
/* ------------------------------------------------------------------ */
int F_Create(char *name)
{
    int i;

    if (!mounted) return error(E_GENERAL);
    if (!validName(name)) return error(E_NAME_INVALID);
    if (findFile(name) >= 0) return error(E_EXISTS);

    for (i = 0; i < MAX_FILES; i++) {
        if (dir[i].name[0] == '\0') {
            strcpy(dir[i].name, name);
            dir[i].first = FAT_END;     /* empty file: no clusters yet */
            dir[i].size = 0;
            saveDir(i);
            return 0;
        }
    }
    return error(E_DIR_FULL);
}

int F_Open(char *name)
{
    int fd, i;

    if (!mounted) return error(E_GENERAL);
    i = (name != NULL) ? findFile(name) : -1;
    if (i < 0) return error(E_NOT_FOUND);

    for (fd = 0; fd < MAX_OPEN; fd++) {
        if (!openTable[fd].used) {
            openTable[fd].used = 1;
            openTable[fd].dirIndex = i;
            openTable[fd].first = dir[i].first;
            openTable[fd].size = dir[i].size;
            openTable[fd].pointer = 0;
            return fd;
        }
    }
    return error(E_TOO_MANY_OPEN);
}

int F_Read(int fd, void *buf, int size)
{
    OpenFile *f;
    char sector[SECTOR_SIZE];
    int cluster, i, offset, n, done = 0;

    if (!mounted || !validFd(fd)) return error(E_BAD_FD);
    if (buf == NULL || size < 0) return error(E_GENERAL);
    f = &openTable[fd];

    if (size > f->size - f->pointer) size = f->size - f->pointer;
    if (size == 0) return 0;                    /* end of file */

    /* follow the FAT chain to the cluster that holds the file pointer */
    cluster = f->first;
    for (i = 0; i < f->pointer / SECTOR_SIZE; i++) cluster = fat[cluster];

    while (done < size) {
        offset = f->pointer % SECTOR_SIZE;
        n = SECTOR_SIZE - offset;               /* bytes left in this cluster */
        if (n > size - done) n = size - done;

        if (Trace_Read(DATA_START + cluster, sector) != 0) return error(E_GENERAL);
        memcpy((char *)buf + done, sector + offset, n);
        done += n;
        f->pointer += n;
        cluster = fat[cluster];
    }
    return done;
}

int F_Write(int fd, void *buf, int size)
{
    OpenFile *f;
    char sector[SECTOR_SIZE];
    int cluster, prev, i, offset, n, done = 0;
    int extra;                                  /* new clusters needed */

    if (!mounted || !validFd(fd)) return error(E_BAD_FD);
    if (buf == NULL || size < 0) return error(E_GENERAL);
    f = &openTable[fd];

    /* check everything first, so a failed write changes nothing */
    if (size > MAX_FILE_SIZE - f->pointer) return error(E_FILE_TOO_BIG);
    extra = clustersFor(f->pointer + size) - clustersFor(f->size);
    if (extra > FS_FreeClusters()) return error(E_NO_SPACE);
    if (size == 0) return 0;

    /* walk to the cluster at the file pointer; prev is the one before it */
    prev = FAT_END;
    cluster = f->first;
    for (i = 0; i < f->pointer / SECTOR_SIZE; i++) {
        prev = cluster;
        cluster = fat[cluster];
    }

    while (done < size) {
        offset = f->pointer % SECTOR_SIZE;
        n = SECTOR_SIZE - offset;
        if (n > size - done) n = size - done;

        if (cluster == FAT_END) {               /* past the end of the chain */
            cluster = allocateCluster();
            if (cluster < 0) return error(E_NO_SPACE);
            if (prev == FAT_END)
                f->first = cluster;             /* first cluster of the file */
            else
                setFat(prev, cluster);          /* link it to the chain */
            memset(sector, 0, sizeof sector);
        } else if (n < SECTOR_SIZE) {           /* keep the bytes around ours */
            if (Trace_Read(DATA_START + cluster, sector) != 0) return error(E_GENERAL);
        }

        memcpy(sector + offset, (char *)buf + done, n);
        if (Trace_Write(DATA_START + cluster, sector) != 0) return error(E_GENERAL);
        done += n;
        f->pointer += n;
        prev = cluster;
        cluster = fat[cluster];
    }

    /* record the new size, also for anyone else who has this file open */
    if (f->pointer > f->size) f->size = f->pointer;
    for (i = 0; i < MAX_OPEN; i++) {
        if (openTable[i].used && openTable[i].dirIndex == f->dirIndex) {
            openTable[i].first = f->first;
            openTable[i].size = f->size;
        }
    }
    dir[f->dirIndex].first = f->first;
    dir[f->dirIndex].size = f->size;
    saveDir(f->dirIndex);
    return done;
}

int F_Close(int fd)
{
    if (!mounted || !validFd(fd)) return error(E_BAD_FD);
    openTable[fd].used = 0;
    return 0;
}

int F_Delete(char *name)
{
    int i, fd, cluster, next;

    if (!mounted) return error(E_GENERAL);
    i = (name != NULL) ? findFile(name) : -1;
    if (i < 0) return error(E_NOT_FOUND);
    for (fd = 0; fd < MAX_OPEN; fd++)
        if (openTable[fd].used && openTable[fd].dirIndex == i)
            return error(E_FILE_IN_USE);

    for (cluster = dir[i].first; cluster != FAT_END; cluster = next) {
        next = fat[cluster];            /* read the link before erasing it */
        setFat(cluster, FAT_FREE);
    }
    memset(&dir[i], 0, sizeof dir[i]);
    saveDir(i);
    return 0;
}

int F_List(char *buf, int size)
{
    int i, count = 0;

    if (!mounted) return error(E_GENERAL);
    for (i = 0; i < MAX_FILES; i++)
        if (dir[i].name[0] != '\0') count++;
    if (count > 0 && (buf == NULL || size < count * (int)sizeof(DirEntry)))
        return error(E_BUFFER_TOO_SMALL);

    for (i = 0; i < MAX_FILES; i++) {
        if (dir[i].name[0] != '\0') {
            memcpy(buf, &dir[i], sizeof(DirEntry));
            buf += sizeof(DirEntry);
        }
    }
    return count;
}

int FS_FreeClusters(void)
{
    int c, count = 0;

    if (!mounted) return error(E_GENERAL);
    for (c = 0; c < NUM_CLUSTERS; c++)
        if (fat[c] == FAT_FREE) count++;
    return count;
}

/* A new fragment starts whenever the next cluster is not the neighbour. */
int FS_CountFragments(char *name)
{
    int i, c, fragments;

    if (!mounted) return error(E_GENERAL);
    i = findFile(name);
    if (i < 0) return error(E_NOT_FOUND);
    if (dir[i].first == FAT_END) return 0;

    fragments = 1;
    for (c = dir[i].first; fat[c] != FAT_END; c = fat[c])
        if (fat[c] != c + 1) fragments++;
    return fragments;
}
