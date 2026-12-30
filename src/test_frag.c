#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "MiniFAT.h"

/* Six groups of seven 64-cluster files, each group followed by a small file of
 * 8 clusters. Deleting the small files leaves six holes of 8 clusters that are
 * about 4.5 cylinders apart. A 40-cluster file is then written and read back.
 * Only the read is kept in the trace. */

static char data[MAX_FILE_SIZE];

static void put(char *name, int howMany)
{
    int fd;
    F_Create(name);
    fd = F_Open(name);
    if (F_Write(fd, data, howMany * SECTOR_SIZE) < 0) {
        printf("F_Write failed: %s\n", FS_ErrorName(fsErrno));
        exit(1);
    }
    F_Close(fd);
}

static void run(int policy, char *label, char *disk, char *traceName)
{
    char name[MAX_NAME];
    int group, i, fd;

    unlink(disk);
    FS_Mount(disk, policy);
    for (group = 1; group <= 6; group++) {
        for (i = 1; i <= 7; i++) {
            sprintf(name, "large%d_%d", group, i);
            put(name, 64);
        }
        sprintf(name, "small%d", group);
        put(name, 8);
    }
    for (group = 1; group <= 6; group++) {
        sprintf(name, "small%d", group);
        F_Delete(name);
    }
    put("target", 40);

    unlink("trace.txt");                        /* trace the read only */
    fd = F_Open("target");
    F_Read(fd, data, sizeof data);
    F_Close(fd);
    printf("%-9s  target has %d fragment(s), read trace saved in %s\n",
           label, FS_CountFragments("target"), traceName);
    rename("trace.txt", traceName);
    FS_Unmount();
}

int main(void)
{
    run(FIRST_FIT, "first-fit", "frag_first.disk", "read_first.txt");
    run(NEXT_FIT, "next-fit", "frag_next.disk", "read_next.txt");
    return 0;
}
