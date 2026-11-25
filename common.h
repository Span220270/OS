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
    MSG_DATA,       /* κείμενο του χρήστη                    */
    MSG_ACK,        /* "το έλαβα σωστά"                      */
    MSG_NACK,       /* "το έλαβα χαλασμένο, ξαναστείλ' το"   */
    MSG_TERM        /* "τερματίζουμε όλοι"                   */
};
struct message {
    int  type;                                  /* ένα από τα enum msg_type */
    char text[MAX_TEXT + CHECKSUM_LEN + 1];     /* κείμενο + checksum + '\0' */
};
struct mailbox {
    sem_t empty;            /* 1 = άδειο, μπορεί να γράψει ο αποστολέας   */
    sem_t full;             /* 1 = έχει μήνυμα, μπορεί να διαβάσει ο παραλήπτης */
    struct message msg;     /* η μία θέση                                  */
};

#define NUM_BOXES 8
#define BOX_P_TO_ENC(id)    (((id) - 1) * 4 + 0)
#define BOX_ENC_TO_P(id)    (((id) - 1) * 4 + 1)
#define BOX_ENC_TO_CHAN(id) (((id) - 1) * 4 + 2)
#define BOX_CHAN_TO_ENC(id) (((id) - 1) * 4 + 3)

struct shared {
    double p;                           /* πιθανότητα αλλοίωσης (για τον CHAN) */
    int    n;                           /* μέγιστες αποστολές (για τους P1/P2)  */
    int    attached[3];                 /* attached[id] = 1: ο Pid τρέχει       */
    int    verbose;                 /* 1: οι ENC/CHAN τυπώνουν ίχνος       */
    struct mailbox box[NUM_BOXES];      /* τα 8 γραμματοκιβώτια                 */
};

#endif