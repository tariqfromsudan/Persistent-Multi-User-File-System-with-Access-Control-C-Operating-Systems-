#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "MiniFAT.h"

#define COUNT 10

static char *names[COUNT] = { "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "g1", "g2" };
static int clusters[COUNT] = { 3, 5, 2, 6, 4, 3, 5, 2, 7, 4 };

static void stop(char *what)
{
    printf("%s failed: %s\n", what, FS_ErrorName(fsErrno));
    exit(1);
}

static void makeFile(char *name, int howMany)
{
    char data[MAX_FILE_SIZE];
    int fd;

    memset(data, name[1], sizeof data);         /* f1 is full of '1's, and so on */
    if (F_Create(name) < 0) stop("F_Create");
    if ((fd = F_Open(name)) < 0) stop("F_Open");
    if (F_Write(fd, data, howMany * SECTOR_SIZE) < 0) stop("F_Write");
    F_Close(fd);
}

/* Runs steps 1 to 3 and stores the fragment count of every file left. */
static void runWorkload(int policy, char *disk, char *traceName, int result[COUNT])
{
    int i;

    unlink(disk);
    unlink("trace.txt");
    if (FS_Mount(disk, policy) < 0) stop("FS_Mount");

    for (i = 0; i < 8; i++) makeFile(names[i], clusters[i]);        /* step 1 */
    if (F_Delete("f2") < 0 || F_Delete("f4") < 0 || F_Delete("f6") < 0)
        stop("F_Delete");                                           /* step 2 */
    makeFile("g1", 7);                                              /* step 3 */
    makeFile("g2", 4);

    for (i = 0; i < COUNT; i++) result[i] = FS_CountFragments(names[i]);
    printf("%s: %d free clusters left\n", disk, FS_FreeClusters());
    if (FS_Unmount() < 0) stop("FS_Unmount");
    rename("trace.txt", traceName);             /* keep one trace per policy */
}

int main(void)
{
    int first[COUNT], next[COUNT], i, sum1 = 0, sum2 = 0;

    runWorkload(FIRST_FIT, "first.disk", "trace_first.txt", first);
    runWorkload(NEXT_FIT, "next.disk", "trace_next.txt", next);

    printf("\nFile  Clusters  Fragments(first-fit)  Fragments(next-fit)\n");
    for (i = 0; i < COUNT; i++) {
        if (first[i] < 0) {                     /* f2, f4 and f6 */
            printf("%-4s  %8d  %20s  %19s\n", names[i], clusters[i], "deleted", "deleted");
            continue;
        }
        printf("%-4s  %8d  %20d  %19d\n", names[i], clusters[i], first[i], next[i]);
        sum1 += first[i];
        sum2 += next[i];
    }
    printf("Total           %20d  %19d\n", sum1, sum2);
    return 0;
}
