#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define MAX_LINE 256

static int sendAll(int sock, char *data, int size)
{
    int sent = 0, n;
    while (sent < size) {
        n = send(sock, data + sent, size - sent, MSG_NOSIGNAL);
        if (n <= 0) return -1;
        sent += n;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    struct sockaddr_in addr;
    char line[MAX_LINE + 1], buf[4096];
    FILE *fp = NULL;
    long size = 0;
    int sock, n, length, i;

    if (argc < 5) {
        printf("usage: %s <server-ip> <port> <username> <command> [arguments]\n", argv[0]);
        printf("commands: LIST, PUT <localfile> <name>, GET <name>, DELETE <name>,\n");
        printf("          LOCK <name>, UNLOCK <name>\n");
        return 1;
    }

    /* Build the command line. PUT sends the name and size, then the contents. */
    if (strcmp(argv[4], "PUT") == 0) {
        if (argc != 7) { printf("usage: PUT <localfile> <name>\n"); return 1; }
        if ((fp = fopen(argv[5], "rb")) == NULL) { perror(argv[5]); return 1; }
        fseek(fp, 0, SEEK_END);
        size = ftell(fp);
        rewind(fp);
        length = snprintf(line, sizeof line, "%s PUT %s %ld\n", argv[3], argv[6], size);
    } else {
        length = snprintf(line, sizeof line, "%s %s", argv[3], argv[4]);
        for (i = 5; i < argc && length < (int)sizeof line; i++)
            length += snprintf(line + length, sizeof line - length, " %s", argv[i]);
        if (length < (int)sizeof line)
            length += snprintf(line + length, sizeof line - length, "\n");
    }
    if (length > MAX_LINE) { printf("the command is too long\n"); return 1; }

    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons(atoi(argv[2]));
    if (inet_pton(AF_INET, argv[1], &addr.sin_addr) != 1) {
        printf("%s is not an IP address\n", argv[1]);
        return 1;
    }
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0 || connect(sock, (struct sockaddr *)&addr, sizeof addr) < 0) {
        perror("cannot connect");
        return 1;
    }

    sendAll(sock, line, length);
    if (fp != NULL) {
        while ((n = fread(buf, 1, sizeof buf, fp)) > 0)
            if (sendAll(sock, buf, n) < 0) break;
        fclose(fp);
    }

    /* The server closes the connection after its reply, so read until then. */
    while ((n = recv(sock, buf, sizeof buf, 0)) > 0)
        fwrite(buf, 1, n, stdout);
    close(sock);
    return 0;
}
