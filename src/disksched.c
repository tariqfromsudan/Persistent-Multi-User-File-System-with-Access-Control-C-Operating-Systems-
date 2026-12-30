#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CYLINDERS            200        /* numbered 0 to 199 */
#define SECTORS_PER_CYLINDER 100
#define MAX_REQUESTS         20000

static int queue[MAX_REQUESTS];         /* requested cylinders, in arrival order */
static int n = 0;

static int head;                        /* where the head is now  */
static int total;                       /* cylinders moved so far */
static int printed;

static void begin(char *name, int start)
{
    head = start;
    total = 0;
    printed = 0;
    printf("%s\n  order: %d", name, start);
}

/* Move the head to a cylinder, print it and add the distance. */
static void moveTo(int cylinder)
{
    total += abs(cylinder - head);
    head = cylinder;
    if (++printed % 20 == 0) printf("\n        ");
    printf(" %d", cylinder);
}

static void finish(void)
{
    printf("\n  total head movement: %d cylinders\n\n", total);
}

static void fcfs(int start)
{
    int i;
    begin("FCFS", start);
    for (i = 0; i < n; i++) moveTo(queue[i]);
    finish();
}

static void sstf(int start)
{
    static int done[MAX_REQUESTS];
    int i, served, best;

    memset(done, 0, sizeof done);
    begin("SSTF", start);
    for (served = 0; served < n; served++) {
        best = -1;                      /* nearest request not yet served */
        for (i = 0; i < n; i++)
            if (!done[i] && (best < 0 || abs(queue[i] - head) < abs(queue[best] - head)))
                best = i;
        done[best] = 1;
        moveTo(queue[best]);
    }
    finish();
}

static int ascending(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

/* Head goes down to cylinder 0 first, then turns round and goes up. */
static void scan(int start)
{
    static int sorted[MAX_REQUESTS];
    int i, below = 0;

    memcpy(sorted, queue, sizeof(int) * n);
    qsort(sorted, n, sizeof(int), ascending);
    while (below < n && sorted[below] <= start) below++;

    begin("SCAN (towards cylinder 0 first)", start);
    for (i = below - 1; i >= 0; i--) moveTo(sorted[i]);
    if (below < n) {                    /* requests are waiting above the start */
        if (head != 0) moveTo(0);       /* go to the edge before turning round  */
        for (i = below; i < n; i++) moveTo(sorted[i]);
    }
    finish();
}

int main(int argc, char *argv[])
{
    FILE *fp;
    int value, start, sectors, got;

    if (argc != 4 || (strcmp(argv[1], "cyl") != 0 && strcmp(argv[1], "sec") != 0)) {
        printf("usage: %s cyl|sec <requestfile> <head>\n", argv[0]);
        printf("  cyl: the file holds cylinder numbers (textbook example)\n");
        printf("  sec: the file holds sector numbers (trace.txt)\n");
        return 1;
    }
    sectors = (strcmp(argv[1], "sec") == 0);
    start = atoi(argv[3]);
    if (start < 0 || start >= CYLINDERS) {
        printf("the head must be between 0 and %d\n", CYLINDERS - 1);
        return 1;
    }
    if ((fp = fopen(argv[2], "r")) == NULL) {
        printf("cannot open %s\n", argv[2]);
        return 1;
    }
    while ((got = fscanf(fp, "%d", &value)) == 1) {
        if (value >= 0 && sectors) value = value / SECTORS_PER_CYLINDER;
        if (value < 0 || value >= CYLINDERS) {
            printf("request out of range in %s\n", argv[2]);
            return 1;
        }
        if (n == MAX_REQUESTS) {
            printf("too many requests (limit %d)\n", MAX_REQUESTS);
            return 1;
        }
        queue[n++] = value;
    }
    fclose(fp);
    if (got != EOF || n == 0) {
        printf("%s must contain only numbers\n", argv[2]);
        return 1;
    }

    printf("%d requests from %s, head starts at cylinder %d\n\n", n, argv[2], start);
    fcfs(start);
    sstf(start);
    scan(start);
    return 0;
}
