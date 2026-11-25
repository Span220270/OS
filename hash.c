/*
 * hash.c - συνάρτηση κατακερματισμού djb2 και checksum μηνυμάτων.
 *
 * djb2 (Dan Bernstein):  h = 5381;  για κάθε χαρακτήρα c:  h = h * 33 + c
 * Το αποτέλεσμα (32 bit) γράφεται ως 8 δεκαεξαδικοί χαρακτήρες.
 */
#include <stdio.h>
#include <string.h>
#include "common.h"
#include "hash.h"

uint32_t hash_djb2(const char *s)
{
    uint32_t h = 5381;

    for (; *s != '\0'; s++)
        h = h * 33 + (unsigned char)*s;
    return h;
}

void checksum_add(char *text, size_t size)
{
    size_t len = strlen(text);

    snprintf(text + len, size - len, "%08x", (unsigned int)hash_djb2(text));
}

int checksum_check(char *text)
{
    size_t len = strlen(text);
    if (len < CHECKSUM_LEN)             /* δεν χωράει καν checksum */
        return 0;

    /* Τα τελευταία 8 είναι το checksum που ήρθε· τα κρατάμε σε αντίγραφο. */
    char received[CHECKSUM_LEN + 1];
    memcpy(received, text + len - CHECKSUM_LEN, CHECKSUM_LEN + 1);

    /* Κόβουμε το checksum: μένει μόνο το κείμενο. */
    text[len - CHECKSUM_LEN] = '\0';

    /* Ξαναϋπολογίζουμε και συγκρίνουμε. */
    char computed[CHECKSUM_LEN + 1];
    snprintf(computed, sizeof(computed), "%08x",
             (unsigned int)hash_djb2(text));

    return strcmp(received, computed) == 0;
}