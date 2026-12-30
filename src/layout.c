#include <stdio.h>
#include <string.h>
#include "MiniFAT.h"

/* This program only inspects the disk, so it reads LibDisk directly. Using
 * FS_Mount() here would add extra lines to trace.txt. */

int main(int argc, char *argv[])
{
    static int fat[FAT_SECTORS * FAT_PER_SECTOR];
    DirEntry dir[MAX_FILES];
    SuperBlock sb;
    char buf[SECTOR_SIZE];
    int i, c, steps, used = 0, files = 0;

    if (argc != 2) {
        printf("usage: %s <diskfile>\n", argv[0]);
        return 1;
    }
    if (Disk_Init() != 0 || Disk_Load(argv[1]) != 0) {
        printf("cannot load %s\n", argv[1]);
        return 1;
    }
    Disk_Read(0, buf);
    memcpy(&sb, buf, sizeof sb);
    if (sb.magic != MAGIC || sb.numClusters != NUM_CLUSTERS) {
        printf("%s is not a MiniFAT disk\n", argv[1]);
        return 1;
    }
    for (i = 0; i < FAT_SECTORS; i++)
        Disk_Read(FAT_START + i, (char *)&fat[i * FAT_PER_SECTOR]);
    for (i = 0; i < DIR_SECTORS; i++)
        Disk_Read(DIR_START + i, (char *)&dir[i * DIR_PER_SECTOR]);

    printf("Disk: %s (%d sectors of %d bytes)\n\n", argv[1], NUM_SECTORS, SECTOR_SIZE);
    printf("Superblock      sector  0\n");
    printf("FAT             sectors %d - %d\n", FAT_START, DIR_START - 1);
    printf("Root directory  sectors %d - %d\n", DIR_START, DATA_START - 1);
    printf("Data region     sectors %d - %d (clusters 0 - %d)\n\n",
           DATA_START, NUM_SECTORS - 1, NUM_CLUSTERS - 1);

    for (c = 0; c < NUM_CLUSTERS; c++)
        if (fat[c] != FAT_FREE) used++;
    printf("Used clusters   %d (including reserved cluster 0)\n", used);
    printf("Free clusters   %d\n\n", NUM_CLUSTERS - used);

    for (i = 0; i < MAX_FILES; i++) {
        if (dir[i].name[0] == '\0') continue;
        files++;
        printf("%s (%d bytes): ", dir[i].name, dir[i].size);
        steps = 0;
        for (c = dir[i].first; c > 0 && c < NUM_CLUSTERS && steps < MAX_CLUSTERS; c = fat[c]) {
            printf("%d -> ", c);
            steps++;
        }
        printf("END\n");
    }
    printf("\n%d file(s)\n", files);
    return 0;
}
