#include <stdio.h>
#include <string.h>
#include "hash.h"

int main(void)
{
    char t[265] = "geia";
    checksum_add(t, sizeof(t));
    printf("with checksum: %s\n", t);

    char u[265];
    strcpy(u, t);
    printf("correct:  %d -> '%s'\n", checksum_check(u), u);

    strcpy(u, t); u[1] = 'x';            /* χαλάμε το κείμενο */
    printf("bad text: %d\n", checksum_check(u));

    strcpy(u, t); u[6] = 'z';            /* χαλάμε το checksum */
    printf("bad sum:  %d\n", checksum_check(u));
    return 0;
}