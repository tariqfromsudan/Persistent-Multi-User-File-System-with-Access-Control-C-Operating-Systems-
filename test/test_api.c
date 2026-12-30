#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../MiniFAT.h"

#define DISK "api_test.disk"
static int passed = 0, failed = 0;

static void check(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (ok) passed++; else failed++;
}
/* the call must return -1 and set fsErrno to this code */
static void expect(const char *what, int result, int code)
{
    check(what, result == -1 && fsErrno == code);
}
static void fresh(int policy) { FS_Unmount(); unlink(DISK); FS_Mount(DISK, policy); }

static char data[MAX_FILE_SIZE + 10], back[MAX_FILE_SIZE + 10];

static void fill(char *name, int bytes)
{
    int fd;
    F_Create(name);
    fd = F_Open(name);
    F_Write(fd, data, bytes);
    F_Close(fd);
}

int main(void)
{
    int i, fd, fd2, n, ok;
    char name[40];
    DirEntry list[MAX_FILES];
    FILE *fp;

    for (i = 0; i < (int)sizeof data; i++) data[i] = 'A' + i % 23;
    unlink(DISK);

    puts("-- mount and layout");
    expect("F_Create before mount gives E_GENERAL", F_Create("x"), E_GENERAL);
    expect("bad policy gives E_GENERAL", FS_Mount(DISK, 9), E_GENERAL);
    check("mount creates a new disk", FS_Mount(DISK, FIRST_FIT) == 0 && access(DISK, F_OK) == 0);
    expect("second mount gives E_GENERAL", FS_Mount(DISK, FIRST_FIT), E_GENERAL);
    check("directory entry is 32 bytes", sizeof(DirEntry) == 32);
    check("FAT covers all clusters, with no spare sector",
          FAT_SECTORS * FAT_PER_SECTOR >= NUM_CLUSTERS &&
          (FAT_SECTORS - 1) * FAT_PER_SECTOR < NUM_CLUSTERS + 1);
    check("new disk: all but reserved cluster 0 free", FS_FreeClusters() == NUM_CLUSTERS - 1);

    puts("-- create and names");
    check("create", F_Create("a.txt") == 0);
    expect("create twice gives E_EXISTS", F_Create("a.txt"), E_EXISTS);
    expect("empty name", F_Create(""), E_NAME_INVALID);
    expect("space in name", F_Create("a b"), E_NAME_INVALID);
    expect("slash in name", F_Create("a/b"), E_NAME_INVALID);
    expect("24 characters is too long", F_Create("abcdefghijklmnopqrstuvwx"), E_NAME_INVALID);
    check("23 characters is fine", F_Create("abcdefghijklmnopqrstuvw") == 0);

    puts("-- open, write, read, close");
    expect("open missing file", F_Open("nope"), E_NOT_FOUND);
    fd = F_Open("a.txt");
    check("first descriptor is 0", fd == 0);
    check("read an empty file returns 0", F_Read(fd, back, 10) == 0);
    check("write 1300 bytes", F_Write(fd, data, 1300) == 1300);
    check("1300 bytes uses 3 clusters", FS_FreeClusters() == NUM_CLUSTERS - 1 - 3);
    check("append 700 bytes", F_Write(fd, data + 1300, 700) == 700);
    check("2000 bytes uses 4 clusters", FS_FreeClusters() == NUM_CLUSTERS - 1 - 4);
    check("read at end of file returns 0", F_Read(fd, back, 10) == 0);
    fd2 = F_Open("a.txt");
    check("second open has its own pointer", fd2 == 1 && F_Read(fd2, back, 5000) == 2000);
    check("contents match", memcmp(back, data, 2000) == 0);
    F_Write(fd, "xyz", 3);
    check("other descriptor sees the growth", F_Read(fd2, back, 10) == 3 && !memcmp(back, "xyz", 3));
    expect("delete an open file", F_Delete("a.txt"), E_FILE_IN_USE);
    check("close", F_Close(fd) == 0 && F_Close(fd2) == 0);
    expect("close twice", F_Close(fd), E_BAD_FD);
    expect("read closed fd", F_Read(fd, back, 1), E_BAD_FD);
    expect("write closed fd", F_Write(fd, back, 1), E_BAD_FD);
    expect("read fd -1", F_Read(-1, back, 1), E_BAD_FD);
    expect("read fd 99", F_Read(99, back, 1), E_BAD_FD);

    fd = F_Open("a.txt");
    F_Write(fd, "HELLO", 5);
    F_Close(fd);
    fd = F_Open("a.txt");
    n = F_Read(fd, back, 5000);
    F_Close(fd);
    check("overwrite keeps the size and the rest", n == 2003 && !memcmp(back, "HELLO", 5)
          && !memcmp(back + 5, data + 5, 1995));

    puts("-- limits");
    fresh(FIRST_FIT);
    F_Create("big");
    fd = F_Open("big");
    check("write exactly 64 clusters", F_Write(fd, data, MAX_FILE_SIZE) == MAX_FILE_SIZE);
    expect("one more byte is too big", F_Write(fd, "x", 1), E_FILE_TOO_BIG);
    F_Close(fd);
    for (i = 0, ok = 1; i < MAX_OPEN; i++) ok = ok && F_Open("big") == i;
    check("16 files can be open", ok);
    expect("17th open", F_Open("big"), E_TOO_MANY_OPEN);
    for (i = 0; i < MAX_OPEN; i++) F_Close(i);
    check("delete frees the chain", F_Delete("big") == 0 && FS_FreeClusters() == NUM_CLUSTERS - 1);
    expect("delete missing file", F_Delete("big"), E_NOT_FOUND);
    for (i = 0, ok = 1; i < MAX_FILES; i++) { sprintf(name, "n%d", i); ok = ok && F_Create(name) == 0; }
    check("64 files fit", ok);
    expect("65th file", F_Create("extra"), E_DIR_FULL);
    check("list returns 64", F_List((char *)list, sizeof list) == 64 && !strcmp(list[63].name, "n63"));
    expect("list into a small buffer", F_List((char *)list, sizeof list - 1), E_BUFFER_TOO_SMALL);

    puts("-- full disk (FAT filled by hand, then mounted)");
    FS_Unmount();
    unlink(DISK);
    {   /* a valid disk with only clusters 1 and 5 free */
        int fat[NUM_CLUSTERS], s;
        char sec[SECTOR_SIZE];
        SuperBlock sb = { MAGIC, NUM_CLUSTERS };
        Disk_Init();
        memset(sec, 0, sizeof sec); memcpy(sec, &sb, sizeof sb); Disk_Write(0, sec);
        for (i = 0; i < NUM_CLUSTERS; i++) fat[i] = FAT_END;
        fat[1] = fat[5] = FAT_FREE;
        for (s = 0; s < FAT_SECTORS; s++) {
            memset(sec, 0xFF, sizeof sec);
            n = NUM_CLUSTERS - s * FAT_PER_SECTOR;
            memcpy(sec, fat + s * FAT_PER_SECTOR, (n < FAT_PER_SECTOR ? n : FAT_PER_SECTOR) * sizeof(int));
            Disk_Write(FAT_START + s, sec);
        }
        Disk_Save(DISK);
    }
    check("mount the nearly full disk", FS_Mount(DISK, FIRST_FIT) == 0 && FS_FreeClusters() == 2);
    F_Create("f");
    fd = F_Open("f");
    expect("3 clusters do not fit", F_Write(fd, data, 1025), E_NO_SPACE);
    check("the failed write took nothing", FS_FreeClusters() == 2);
    check("2 clusters fit", F_Write(fd, data, 1024) == 1024 && FS_FreeClusters() == 0);
    check("they are 2 fragments", FS_CountFragments("f") == 2);
    F_Close(fd);

    puts("-- next-fit wraps round");
    F_Delete("f");
    FS_Unmount();
    FS_Mount(DISK, NEXT_FIT);
    fill("p", 512); fill("q", 512);             /* p=1, q=5 */
    F_Delete("p");
    fill("r", 512);                             /* search starts at 6, wraps to 1 */
    n = F_List((char *)list, sizeof list);
    for (i = 0, ok = 0; i < n; i++) if (!strcmp(list[i].name, "r")) ok = list[i].first == 1;
    check("search wraps from the end to cluster 1", ok);

    puts("-- persistence");
    fresh(NEXT_FIT);
    fill("keep", 3000);
    check("unmount", FS_Unmount() == 0);
    expect("unmount twice", FS_Unmount(), E_GENERAL);
    check("remount", FS_Mount(DISK, FIRST_FIT) == 0);
    fd = F_Open("keep");
    check("file survives unmount", F_Read(fd, back, 9999) == 3000 && !memcmp(back, data, 3000));
    FS_Unmount();
    fp = fopen(DISK, "r+"); fputc('!', fp); fclose(fp);
    expect("wrong magic number", FS_Mount(DISK, FIRST_FIT), E_GENERAL);

    unlink(DISK);
    unlink("trace.txt");
    printf("\n%d passed, %d failed\n", passed, failed);
    return failed != 0;
}
