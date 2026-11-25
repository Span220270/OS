/*
 * chan.c - η διεργασία CHAN (το "κανάλι").
 *
 * Παίρνει μηνύματα από τη μία πλευρά και τα δίνει στην άλλη.
 * Στο Βήμα 7 θα αλλοιώνει χαρακτήρες με πιθανότητα p.
 *
 * Βήμα 4: απλή προώθηση, μόνο ENC1 -> ENC2.
 */
#include <assert.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "ipc.h"
#include "roles.h"

/* Αλλάζει κάθε χαρακτήρα του text, με πιθανότητα p, σε έναν ΔΙΑΦΟΡΕΤΙΚΟ
 * τυχαίο εκτυπώσιμο χαρακτήρα (' ' .. '~', 95 επιλογές).
 * Επιστρέφει πόσους χαρακτήρες άλλαξε. */
static int corrupt(char *text, double p, unsigned int *seed)
{
    int changed = 0;

    for (size_t i = 0; text[i] != '\0'; i++) {
        /* rand_r / (RAND_MAX + 1.0): τυχαίος αριθμός στο [0, 1) */
        if (rand_r(seed) / (RAND_MAX + 1.0) < p) {
            unsigned char orig = (unsigned char)text[i];

            if (orig >= ' ' && orig <= '~')
                /* μετακίνηση κατά 1..94 θέσεις, κυκλικά στους 95:
                 * δεν πέφτει ποτέ ξανά στον ίδιο χαρακτήρα */
                text[i] = ' ' + (orig - ' ' + 1 + rand_r(seed) % 94) % 95;
            else
                /* μη εκτυπώσιμος (π.χ. byte ελληνικού): οποιοσδήποτε
                 * εκτυπώσιμος είναι σίγουρα διαφορετικός */
                text[i] = ' ' + rand_r(seed) % 95;
            changed++;
        }
    }
    return changed;
}

/* Προωθεί μηνύματα από την πλευρά from στην πλευρά to. */
static void chan_forward(struct shared *shm, int from, int to)
{
    assert(from != to);         /* αλλιώς το μήνυμα θα γύριζε στον αποστολέα */
    struct mailbox *in  = &shm->box[BOX_ENC_TO_CHAN(from)];
    struct mailbox *out = &shm->box[BOX_CHAN_TO_ENC(to)];
        struct message m;

    /* Δικός του seed για κάθε thread: διαφορετικός σε κάθε εκτέλεση (time),
     * σε κάθε διεργασία (getpid) και σε κάθε κατεύθυνση (from). */
    unsigned int seed = (unsigned int)time(NULL) ^ (unsigned int)getpid()
                        ^ (unsigned int)(from << 16);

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

/* Τα ορίσματα του δεύτερου thread (ένας pointer χωράει μόνο ένα πράγμα,
 * οπότε τα μαζεύουμε σε ένα struct). */
struct chan_args {
    struct shared *shm;
    int from, to;
};

/* Η συνάρτηση από την οποία ξεκινά το δεύτερο thread. */
static void *chan_thread(void *arg)
{
    struct chan_args *a = arg;

    chan_forward(a->shm, a->from, a->to);

    /* Το TERM πέρασε από αυτή την κατεύθυνση: τερματίζει ΟΛΗ η διεργασία
     * (και το άλλο thread, που κοιμάται σε κάποιον semaphore). */
    printf("[CHAN] got TERM, exiting\n");
    exit(EXIT_SUCCESS);
}

void run_chan(struct shared *shm)
{
    printf("[CHAN] started (p = %g)\n", shm->p);

    /* Thread 2: ENC2 -> ENC1. */
    struct chan_args args = { shm, 2, 1 };
    pthread_t tid;
    if ((errno = pthread_create(&tid, NULL, chan_thread, &args)) != 0)
        die("pthread_create");

    /* Thread 1 (το αρχικό): ENC1 -> ENC2. */
    chan_forward(shm, 1, 2);

    printf("[CHAN] got TERM, exiting\n");
}