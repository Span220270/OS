#ifndef COMMON_H
#define COMMON_H

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <semaphore.h>  

#define die(msg) do { perror(msg); exit(EXIT_FAILURE); } while (0)


/* Εκτύπωση "ίχνους" (trace) από ENC/CHAN, μόνο αν shm->verbose != 0.
 * Το "..." και το __VA_ARGS__ περνούν όσα ορίσματα δοθούν στην printf. */
#define LOG(shm, ...) \
    do { if ((shm)->verbose) printf(__VA_ARGS__); } while (0)

#define SHM_NAME "/k22_cw1"
#define MAX_TEXT 256
#define CHECKSUM_LEN 8
enum msg_type {
    MSG_DATA,//Κείμενο
    MSG_ACK,//Σωστά
    MSG_NACK,//Λάθος
    MSG_TERM
};
struct message {
    int  type;
    char text[MAX_TEXT + CHECKSUM_LEN + 1];
};
struct mailbox {
    sem_t empty;//1 = άδειο μπορεί να γράψει ο αποστολέας
    sem_t full;//1 = έχει μήνυμα, μπορεί να διαβάσει ο παραλήπτης
    struct message msg;
};

#define NUM_BOXES 8
#define BOX_P_TO_ENC(id)    (((id) - 1) * 4 + 0)
#define BOX_ENC_TO_P(id)    (((id) - 1) * 4 + 1)
#define BOX_ENC_TO_CHAN(id) (((id) - 1) * 4 + 2)
#define BOX_CHAN_TO_ENC(id) (((id) - 1) * 4 + 3)

struct shared {
    double p;
    int    n;
    int    attached[3];
    int    verbose;
    struct mailbox box[NUM_BOXES];
};

#endif