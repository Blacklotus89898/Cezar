/*
 * bug02_heap_overflow — "works on my machine", corrupts memory in production.
 * Without tools it probably prints the right thing. That's the problem.
 *
 *   make lab && ./build/debug/lab/bug02_heap_overflow           # looks fine
 *   valgrind ./build/debug/lab/bug02_heap_overflow              # ?
 *   make MODE=asan lab && ./build/asan/lab/bug02_heap_overflow  # ?
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Build "hostname:port" for a BGP neighbor description. */
static char *make_peer_label(const char *host, int port)
{
    char portbuf[8];
    snprintf(portbuf, sizeof portbuf, "%d", port);
    size_t n = strlen(host) + 1 + strlen(portbuf) + 1; /* +1 for ':' and +1 for the NUL */
    char *label = malloc(n);
    strcpy(label, host);
    strcat(label, ":");
    strcat(label, portbuf);
    return label;
}

static void normalise(char *s)
{
    for (size_t i = 0; s[i]; i++)
        if (s[i] >= 'A' && s[i] <= 'Z')
            s[i] = (char)(s[i] - 'A' + 'a');
}

int main(void)
{
    const char *peers[] = {"PE1.CORE", "rr2.core", "ASBR-EAST"};
    int ports[] = {179, 179, 1179};
    for (int i = 0; i < 3; i++) {
        char *label = make_peer_label(peers[i], ports[i]);
        normalise(label);
        printf("neighbor %s\n", label);
        free(label);
    }
    return 0;
}
