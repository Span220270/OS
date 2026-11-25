/*
 * proc.c - η διεργασία του χρήστη (P1 ή P2).
 *
 * Χρήση: ./proc 1   ή   ./proc 2
 *
 * Βήμα 1: μόνο έλεγχος της παραμέτρου.
 */
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include "ipc.h"

/* Η "συνεννόηση" των δύο threads για τις απαντήσεις ACK / NACK. */
static sem_t reply_sem;     /* ο receiver κάνει post όταν έρθει απάντηση */
static int   reply_type;    /* MSG_ACK ή MSG_NACK                        */


/* Γίνεται 1 όταν ο χρήστης πατήσει Ctrl+C (SIGINT). */
static volatile sig_atomic_t interrupted = 0;

/* Ο χειριστής του SIGINT: μόνο σημειώνει. Η κανονική ροή του sender
 * (που διακόπτεται από το σήμα) θα δει τη σημαία και θα στείλει TERM. */
static void on_sigint(int sig)
{
    (void)sig;
    interrupted = 1;
}

/* Κοιμάται μέχρι ο receiver να φέρει απάντηση· την επιστρέφει.
 * Επιστρέφει -1 αν η αναμονή διακόπηκε από Ctrl+C. */
static int wait_reply(void)
{
    while (sem_wait(&reply_sem) < 0) {
        if (errno != EINTR)
            die("sem_wait");
        if (interrupted)
            return -1;
    }
    return reply_type;
}

/* Διαβάζει γραμμές από το πληκτρολόγιο και τις στέλνει στον ENC.
 * Επιστρέφει όταν ο χρήστης γράψει TERM, πατήσει Ctrl+D ή Ctrl+C·
 * σε κάθε περίπτωση έχει σταλεί TERM. */
static void sender(struct shared *shm, int id)
{
    struct mailbox *out = &shm->box[BOX_P_TO_ENC(id)];
    char line[MAX_TEXT + 2];        /* 256 χαρακτήρες + '\n' + '\0' */
    struct message m;

    printf("P%d> type a message (TERM to quit)\n", id);
    while (!interrupted && fgets(line, sizeof(line), stdin) != NULL) {
        size_t len = strlen(line);

        if (len > 0 && line[len - 1] == '\n') {
            line[len - 1] = '\0';               /* βγάλε το '\n' του Enter */
        } else if (!feof(stdin)) {
            /* Η γραμμή δεν χώρεσε: κράτα τους πρώτους MAX_TEXT χαρακτήρες
             * και πέτα τους υπόλοιπους μέχρι το τέλος της γραμμής. */
            int c;
            while ((c = getchar()) != '\n' && c != EOF)
                ;
            line[MAX_TEXT] = '\0';
            printf("P%d: line too long, truncated to %d characters\n",
                   id, MAX_TEXT);
        }

        if (strcmp(line, "TERM") == 0)
            break;                              /* το TERM στέλνεται παρακάτω */

        m.type = MSG_DATA;
        snprintf(m.text, sizeof(m.text), "%s", line);

        /* Stop-and-wait με επαναμετάδοση: το m είναι το αντίγραφό μας.
         * Το στέλνουμε, περιμένουμε απάντηση· σε NACK ξανά, έως n φορές. */
        int attempt, reply = 0;
        for (attempt = 1; attempt <= shm->n; attempt++) {
            send_msg(out, &m);
            reply = wait_reply();
            if (reply != MSG_NACK)              /* ACK ή διακοπή (-1) */
                break;
        }

        if (reply == MSG_NACK)
            printf("P%d: message \"%s\" was NOT delivered "
                   "(%d attempts failed)\n", id, m.text, shm->n);
    }

    /* Όπως κι αν τελείωσε η είσοδος (TERM, Ctrl+D, Ctrl+C), στέλνουμε
     * TERM, ώστε να τερματίσουν και όλες οι υπόλοιπες διεργασίες. */
    if (interrupted)
        printf("\nP%d: Ctrl+C, sending TERM\n", id);
    else if (feof(stdin))
        printf("P%d: end of input, sending TERM\n", id);
    m.type = MSG_TERM;
    snprintf(m.text, sizeof(m.text), "TERM");
    send_msg(out, &m);
}

/* Λαμβάνει μηνύματα από τον ENC και τα τυπώνει, μέχρι το TERM. */
static void receiver(struct shared *shm, int id)
{
    struct mailbox *in = &shm->box[BOX_ENC_TO_P(id)];
    struct message m;

    printf("P%d: waiting for messages...\n", id);
    do {
        recv_msg(in, &m);
                if (m.type == MSG_DATA) {
            printf("P%d received: %s\n", id, m.text);
        } else if (m.type == MSG_ACK || m.type == MSG_NACK) {
            /* Απάντηση για το δικό μας μήνυμα: δεν τυπώνεται, πάει στον sender. */
            reply_type = m.type;
            if (sem_post(&reply_sem) < 0)
                die("sem_post");
        }
    } while (m.type != MSG_TERM);

    printf("P%d: got TERM, exiting\n", id);
}

/* Τα ορίσματα του thread λήψης. */
struct proc_args {
    struct shared *shm;
    int id;
};

/* Η συνάρτηση από την οποία ξεκινά το thread λήψης. */
static void *receiver_thread(void *arg)
{
    struct proc_args *a = arg;

    receiver(a->shm, a->id);

    /* Ήρθε TERM από την άλλη πλευρά: τερματίζει όλη η διεργασία,
     * ακόμη κι αν το άλλο thread περιμένει στο fgets. */
    exit(EXIT_SUCCESS);
}

int main(int argc, char *argv[])
{
    if (argc != 2 ||
        (strcmp(argv[1], "1") != 0 && strcmp(argv[1], "2") != 0)) {
        fprintf(stderr, "Usage: %s <1|2>\n", argv[0]);
        return EXIT_FAILURE;
    }
    int id = argv[1][0] - '0';     /* '1' -> 1, '2' -> 2 */

        struct shared *shm = shm_attach();

    if (shm->attached[id]) {
        fprintf(stderr, "proc: P%d is already running\n", id);
        shm_detach(shm);
        return EXIT_FAILURE;
    }
    shm->attached[id] = 1;
    printf("proc: I am P%d (p = %g, n = %d)\n", id, shm->p, shm->n);

    /* Ctrl+C: αντί να "σκοτώσει" τον proc, καλεί τον on_sigint.
     * sa_flags = 0 (χωρίς SA_RESTART): το fgets / sem_wait που κοιμάται
     * ΔΙΑΚΟΠΤΕΤΑΙ, ώστε ο sender να δει αμέσως τη σημαία. */
    struct sigaction sa;
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGINT, &sa, NULL) < 0)
        die("sigaction");
        /* Ο semaphore των απαντήσεων: pshared = 0 (μόνο ανάμεσα σε threads
     * αυτής της διεργασίας), αρχικά 0 (καμία απάντηση). */
    if (sem_init(&reply_sem, 0, 0) < 0)
        die("sem_init");

        /* Thread 2: λήψη. Το SIGINT μπλοκάρεται ΠΡΙΝ δημιουργηθεί (το νέο
     * thread κληρονομεί τη "μάσκα"), ώστε το Ctrl+C να πηγαίνει πάντα
     * στο αρχικό thread (sender) και να διακόπτει το fgets του. */
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    if ((errno = pthread_sigmask(SIG_BLOCK, &set, NULL)) != 0)
        die("pthread_sigmask");

    struct proc_args args = { shm, id };
    pthread_t tid;
    if ((errno = pthread_create(&tid, NULL, receiver_thread, &args)) != 0)
        die("pthread_create");

    if ((errno = pthread_sigmask(SIG_UNBLOCK, &set, NULL)) != 0)
        die("pthread_sigmask");

    /* Thread 1 (το αρχικό): αποστολή. Επιστρέφει όταν ο χρήστης γράψει TERM. */
    sender(shm, id);

    shm_detach(shm);
    return 0;
}