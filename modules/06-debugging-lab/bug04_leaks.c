/*
 * bug04_leaks — memory grows ~40 bytes per bad config line; fds run out after a
 * few days. Two leaks, both on error paths (where leaks almost always live).
 *
 *   make lab && valgrind --leak-check=full --track-fds=yes ./build/debug/lab/bug04_leaks
 *   make MODE=asan lab && ./build/asan/lab/bug04_leaks          # LeakSanitizer (memory only)
 */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct acl_rule {
    char action[8];
    unsigned src, dst;
};

/* Returns a heap rule or NULL if the line is malformed. */
static struct acl_rule *parse_rule(const char *line)
{
    struct acl_rule *r = malloc(sizeof *r);
    if (!r)
        return NULL;
    unsigned a, b, c, d;
    if (sscanf(line, "%7s %u.%u.%u.%u", r->action, &a, &b, &c, &d) != 5 ||
        (strcmp(r->action, "permit") != 0 && strcmp(r->action, "deny") != 0)) {
        free(r);
        return NULL;
    }
    r->src = a << 24 | b << 16 | c << 8 | d;
    r->dst = 0;
    return r;
}

static int load_checksum_file(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;
    char buf[64];
    ssize_t n = read(fd, buf, sizeof buf);
    if (n <= 0) {
        close(fd);
        return -1;
    }
    close(fd);
    return (int)n;
}

int main(void)
{
    const char *lines[] = {"permit 10.0.0.1", "deny 192.168.1.1", "permit banana",
                           "allow 1.2.3.4", "deny 172.16.0.9", "garbage"};
    int good = 0;
    for (int round = 0; round < 50; round++) {
        for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
            struct acl_rule *r = parse_rule(lines[i]);
            if (r) {
                good++;
                free(r);
            }
        }
        load_checksum_file("/dev/null"); /* empty file: read returns 0 */
    }
    printf("parsed %d good rules\n", good);
    return 0;
}
