/*
 * roles.h - οι "ρόλοι" που εκτελούν τα παιδιά του start (ENC και CHAN).
 */
#ifndef ROLES_H
#define ROLES_H

#include "common.h"

/* Ο κώδικας του ENC1 (id = 1) ή του ENC2 (id = 2). */
void run_enc(struct shared *shm, int id);

/* Ο κώδικας του CHAN. */
void run_chan(struct shared *shm);

#endif