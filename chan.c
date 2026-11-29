#include <assert.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "ipc.h"
#include "roles.h"

//Αλλάζει κάθε χαρακτήρα του text, με πιθανότητα p και επιστρέφει πόσους χαρακτήρες άλλαξε
static int corrupt(char *text, double p, unsigned int *seed) {
    int changed = 0;

    for (size_t i = 0; text[i] != '\0'; i++) {
        //Τυχαίος αριθμός στο [0, 1) */
        if (rand_r(seed) / (RAND_MAX + 1.0) < p) {
            unsigned char orig = (unsigned char)text[i];

            if (orig >= ' ' && orig <= '~')
                text[i] = ' ' + (orig - ' ' + 1 + rand_r(seed) % 94) % 95;
            else
                text[i] = ' ' + rand_r(seed) % 95;
            changed++;
        }
    }
    return changed;
}

static void chan_forward(struct shared *shm, int from, int to) {
    assert(from != to);//Αλλιώς το μήνυμα θα γύριζε στον αποστολέα
    struct mailbox *in  = &shm->box[BOX_ENC_TO_CHAN(from)];
    struct mailbox *out = &shm->box[BOX_CHAN_TO_ENC(to)];
    struct message m;

    unsigned int seed = (unsigned int)time(NULL) ^ (unsigned int)getpid() ^ (unsigned int)(from << 16);

    do {
        recv_msg(in, &m);

        int changed = 0;
        if (m.type == MSG_DATA)
            changed = corrupt(m.text, shm->p, &seed);

        printf("[CHAN] ENC%d -> ENC%d: %s \"%s\" (%d chars corrupted)\n",
               from, to, msg_type_name(m.type), m.text, changed);
        send_msg(out, &m);
    } while (m.type != MSG_TERM);
}

//Τα ορίσματα του δεύτερου thread
struct chan_args {
    struct shared *shm;
    int from, to;
};

static void *chan_thread(void *arg) {
    struct chan_args *a = arg;

    chan_forward(a->shm, a->from, a->to);

    printf("[CHAN] got TERM, exiting\n");
    exit(EXIT_SUCCESS);
}

void run_chan(struct shared *shm) {
    printf("[CHAN] started (p = %g)\n", shm->p);

    //Thread 2: ENC2 -> ENC1
    struct chan_args args = { shm, 2, 1 };
    pthread_t tid;
    if ((errno = pthread_create(&tid, NULL, chan_thread, &args)) != 0)
        die("pthread_create");

    //Thread 1 (το αρχικό): ENC1 -> ENC2
    chan_forward(shm, 1, 2);

    printf("[CHAN] got TERM, exiting\n");
}