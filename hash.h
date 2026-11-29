#ifndef HASH_H
#define HASH_H

#include <stddef.h>
#include <stdint.h>

//Ο hash djb2 ενός string: ένας αριθμός 32 bit
uint32_t hash_djb2(const char *s);

//Κολλάει στο τέλος του text το checksum του (8 hex χαρακτήρες) size = το συνολικό μέγεθος του πίνακα text
void checksum_add(char *text, size_t size);

int checksum_check(char *text);

#endif