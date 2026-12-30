#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include "MiniFAT.h"

#define MAX_LINE 256                    /* longest command line, with '\n' */
#define TIMEOUT  5                      /* seconds to wait for a slow client */

/* The lock table. One file can have at most one lock, so 64 entries are enough.
 * It lives only in memory: all locks are gone when the server stops. */
typedef struct {
    char file[MAX_NAME];                /* file[0] == '\0' means unused */
    char user[MAX_NAME];
} Lock;

static Lock locks[MAX_FILES];
static volatile sig_atomic_t running = 1;

static void onCtrlC(int sig) { (void)sig; running = 0; }

/* ---------------------------- lock table ---------------------------- */
static Lock *findLock(char *file)
{
    int i;
    for (i = 0; i < MAX_FILES; i++)
        if (locks[i].file[0] != '\0' && strcmp(locks[i].file, file) == 0)
            return &locks[i];
    return NULL;
}

/* Is the file locked by somebody other than this user? */
static Lock *lockedByOther(char *file, char *user)
{
    Lock *l = findLock(file);
    if (l != NULL && strcmp(l->user, user) != 0) return l;
    return NULL;
}

static void addLock(char *file, char *user)
{
    int i;
    for (i = 0; i < MAX_FILES; i++) {
        if (locks[i].file[0] == '\0') {
            strcpy(locks[i].file, file);
            strcpy(locks[i].user, user);
            return;
        }
    }
}

/* ---------------------------- sockets ------------------------------- */
static void sendAll(int sock, char *data, int size)
{
    int sent = 0, n;
    while (sent < size) {               /* send() may take only a part */
        n = send(sock, data + sent, size - sent, 0);
        if (n <= 0) return;
        sent += n;
    }
}

static void reply(int sock, char *text)
{
    sendAll(sock, text, strlen(text));
    sendAll(sock, "\n", 1);
    printf("  reply: %s\n", text);
}

static void replyLocked(int sock, Lock *l)
{
    char text[64];
    snprintf(text, sizeof text, "ERROR LOCKED by %s", l->user);
    reply(sock, text);
}

static void replyError(int sock)        /* the last MiniFAT error */
{
    char text[64];
    snprintf(text, sizeof text, "ERROR %s", FS_ErrorName(fsErrno));
    reply(sock, text);
}

/* Read one line, a character at a time so that no file data is taken with it.
 * Returns 0 when fine, -1 when the client went away, -2 when it is too long. */
static int readLine(int sock, char *line)
{
    int n = 0;
    char c;
    while (recv(sock, &c, 1, 0) == 1) {
        if (c == '\n') {
            line[n] = '\0';
            return 0;
        }
        if (n == MAX_LINE - 1) return -2;
        line[n++] = c;
    }
    return -1;
}

/* ---------------------------- files --------------------------------- */
static int findEntry(char *name, DirEntry *out)
{
    DirEntry list[MAX_FILES];
    int i, n = F_List((char *)list, sizeof list);
    for (i = 0; i < n; i++) {
        if (strcmp(list[i].name, name) == 0) {
            *out = list[i];
            return 1;
        }
    }
    return 0;
}

static int clustersFor(int bytes) { return (bytes + SECTOR_SIZE - 1) / SECTOR_SIZE; }

/* ---------------------------- commands ------------------------------ */
static void doList(int sock)
{
    DirEntry list[MAX_FILES];
    char text[128];
    Lock *l;
    int i, n = F_List((char *)list, sizeof list);

    snprintf(text, sizeof text, "OK %d files", n);
    reply(sock, text);
    for (i = 0; i < n; i++) {
        l = findLock(list[i].name);
        snprintf(text, sizeof text, "%-23s %6d bytes  %s%s\n", list[i].name, list[i].size,
                 l ? "locked by " : "not locked", l ? l->user : "");
        sendAll(sock, text, strlen(text));
    }
}

static void doPut(int sock, char *user, char *name, int size)
{
    static char data[MAX_FILE_SIZE];
    char junk[512];
    DirEntry old;
    Lock *l;
    int got = 0, n, fd, exists;

    /* Take in the whole upload first, even when it will be refused, because
     * closing with unread data could destroy our reply on its way back. */
    while (got < size) {
        if (size <= MAX_FILE_SIZE) n = recv(sock, data + got, size - got, 0);
        else n = recv(sock, junk, sizeof junk, 0);
        if (n <= 0) return;             /* upload cut off: change nothing */
        got += n;
    }

    if ((l = lockedByOther(name, user)) != NULL) { replyLocked(sock, l); return; }
    if (size > MAX_FILE_SIZE) { reply(sock, "ERROR FILE_TOO_BIG"); return; }

    /* Be sure the new version fits before the old one is removed. */
    exists = findEntry(name, &old);
    n = FS_FreeClusters() + (exists ? clustersFor(old.size) : 0);
    if (clustersFor(size) > n) { reply(sock, "ERROR NO_SPACE"); return; }
    if (exists && F_Delete(name) < 0) { replyError(sock); return; }

    if (F_Create(name) < 0) { replyError(sock); return; }
    fd = F_Open(name);
    if (fd < 0) { replyError(sock); return; }
    n = F_Write(fd, data, size);
    F_Close(fd);
    if (n < 0 || FS_Sync() < 0) replyError(sock);
    else reply(sock, "OK");
}

static void doGet(int sock, char *name)
{
    static char data[MAX_FILE_SIZE];
    char text[32];
    int fd, n;

    if ((fd = F_Open(name)) < 0) { replyError(sock); return; }
    n = F_Read(fd, data, sizeof data);
    F_Close(fd);
    if (n < 0) { replyError(sock); return; }
    snprintf(text, sizeof text, "OK %d bytes", n);
    reply(sock, text);
    sendAll(sock, data, n);
}

static void doDelete(int sock, char *user, char *name)
{
    Lock *l;

    if ((l = lockedByOther(name, user)) != NULL) { replyLocked(sock, l); return; }
    if (F_Delete(name) < 0 || FS_Sync() < 0) { replyError(sock); return; }
    if ((l = findLock(name)) != NULL) l->file[0] = '\0';    /* the file is gone */
    reply(sock, "OK");
}

static void doLock(int sock, char *user, char *name)
{
    DirEntry e;
    Lock *l;

    if (!findEntry(name, &e)) { reply(sock, "ERROR NOT_FOUND"); return; }
    if ((l = lockedByOther(name, user)) != NULL) { replyLocked(sock, l); return; }
    if (findLock(name) == NULL) addLock(name, user);
    reply(sock, "OK");                  /* locking your own lock again is fine */
}

static void doUnlock(int sock, char *user, char *name)
{
    Lock *l = findLock(name);

    if (l == NULL || strcmp(l->user, user) != 0) { reply(sock, "ERROR NOT_OWNER"); return; }
    l->file[0] = '\0';
    reply(sock, "OK");
}

/* One request: read a line "<user> <command> [name] [size]", act, reply. */
static void handleClient(int sock)
{
    char line[MAX_LINE], user[MAX_LINE], command[MAX_LINE], name[MAX_LINE], extra[2];
    int size = -1, words, result;

    result = readLine(sock, line);
    if (result == -1) return;
    if (result == -2) { reply(sock, "ERROR LINE_TOO_LONG"); return; }
    printf("  request: %s\n", line);

    name[0] = '\0';
    words = sscanf(line, "%s %s %s %d %1s", user, command, name, &size, extra);
    if (words < 2 || strlen(user) >= MAX_NAME) { reply(sock, "ERROR BAD_COMMAND"); return; }

    if (strcmp(command, "LIST") == 0 && words == 2) doList(sock);
    else if (strcmp(command, "PUT") == 0 && words == 4 && size >= 0) doPut(sock, user, name, size);
    else if (strcmp(command, "GET") == 0 && words == 3) doGet(sock, name);
    else if (strcmp(command, "DELETE") == 0 && words == 3) doDelete(sock, user, name);
    else if (strcmp(command, "LOCK") == 0 && words == 3) doLock(sock, user, name);
    else if (strcmp(command, "UNLOCK") == 0 && words == 3) doUnlock(sock, user, name);
    else reply(sock, "ERROR BAD_COMMAND");
}

int main(int argc, char *argv[])
{
    struct sockaddr_in addr, client;
    struct sigaction sa;
    struct timeval tv = { TIMEOUT, 0 };
    socklen_t len;
    int listener, sock, yes = 1;

    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc != 3) {
        printf("usage: %s <diskfile> <port>\n", argv[0]);
        return 1;
    }
    if (FS_Mount(argv[1], FIRST_FIT) < 0) {
        printf("cannot mount %s\n", argv[1]);
        return 1;
    }

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = onCtrlC;            /* Ctrl-C makes accept() return early */
    sigaction(SIGINT, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);           /* a vanished client must not kill us */

    listener = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(atoi(argv[2]));
    if (listener < 0 || bind(listener, (struct sockaddr *)&addr, sizeof addr) < 0
                     || listen(listener, 10) < 0) {
        perror("cannot listen");
        return 1;
    }
    printf("sharing %s on port %s, press Ctrl-C to stop\n", argv[1], argv[2]);

    while (running) {                   /* iterative: one client at a time */
        len = sizeof client;
        sock = accept(listener, (struct sockaddr *)&client, &len);
        if (sock < 0) continue;
        printf("client %s\n", inet_ntoa(client.sin_addr));
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        handleClient(sock);
        close(sock);
    }

    close(listener);
    if (FS_Unmount() < 0) { printf("could not save the disk\n"); return 1; }
    printf("\ndisk saved, server stopped\n");
    return 0;
}
