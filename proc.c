/*
 * proc.c - η διεργασία του χρήστη (P1 ή P2).
 *
 * Χρήση: ./proc 1   ή   ./proc 2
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
            while ((c = getchar()) != '\n' && c != EOF);//Διαβάζει όσους χαρακτήρες έμειναν εκτός fgets για να μην τους ξαναδιαβάσει
            line[MAX_TEXT] = '\0';
            printf("P%d: line too long, truncated to %d characters\n", id, MAX_TEXT);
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
            printf("P%d: message \"%s\" was NOT delivered (%d attempts failed)\n", id, m.text, shm->n);
    }

    /* Όπως κι αν τελείωσε η είσοδος (TERM, Ctrl+D, Ctrl+C), στέλνουμε
     * TERM, ώστε να τερματίσουν και όλες οι υπόλοιπες διεργασίες. */
    if (interrupted)
        printf("\nP%d: Ctrl+C,terminating\n", id);
    else if (feof(stdin))
        printf("P%d: Ctrl+D,terminating\n", id);
    m.type = MSG_TERM;
    snprintf(m.text, sizeof(m.text), "TERM");
    send_msg(out, &m);
}

/* Λαμβάνει μηνύματα από τον ENC και τα τυπώνει, μέχρι το TERM. */
static void receiver(struct shared *shm, int id)
{
    struct mailbox *in = &shm->box[BOX_ENC_TO_P(id)];
    struct message m;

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
    if (argc != 2 || (strcmp(argv[1], "1") != 0 && strcmp(argv[1], "2") != 0)) {
        fprintf(stderr, "Usage: %s <1|2>\n", argv[0]);
        return EXIT_FAILURE;
    }
    int id = argv[1][0] - '0';     //* '0' = 48 , 1 = '1' - '0' = 49 - 48 

    struct shared *shm = shm_attach();

       /* ---------- 1. Έλεγχος: τρέχει ήδη άλλος P με τον ίδιο αριθμό; ---------- */
    if (shm->attached[id]) {
        fprintf(stderr, "proc: P%d is already running\n", id);
        shm_detach(shm);
        return EXIT_FAILURE;
    }
    shm->attached[id] = 1;

    /* ---------- 2. Ctrl+C: να μη σκοτώνει τον proc, αλλά να καλεί τον on_sigint ---------- */
    struct sigaction sa;                              /* "φόρμα" ρυθμίσεων για ένα σήμα */
    sa.sa_handler = on_sigint;                        /* η συνάρτηση που θα καλείται με το Ctrl+C */
    sigemptyset(&sa.sa_mask);                         /* κανένα επιπλέον σήμα δεν μπλοκάρεται όσο τρέχει ο χειριστής */
    sa.sa_flags = 0;                                  /* ΧΩΡΙΣ SA_RESTART: η fgets / sem_wait που κοιμάται διακόπτεται */
    if (sigaction(SIGINT, &sa, NULL) < 0)             /* εφάρμοσε τη ρύθμιση για το SIGINT (Ctrl+C) */
        die("sigaction");                             /* αν απέτυχε: τύπωσε την αιτία και τερμάτισε */

    /* ---------- 3. Semaphore για τα ACK / NACK (sender <-> receiver) ---------- */
    if (sem_init(&reply_sem, 0, 0) < 0)               /* pshared = 0: μόνο για threads αυτής της διεργασίας,
                                                         αρχική τιμή 0: καμία απάντηση ακόμη */
        die("sem_init");                              /* αν απέτυχε: τέλος */

    /* ---------- 4. Thread λήψης, με το Ctrl+C μπλοκαρισμένο σε αυτό ---------- */
    sigset_t set;                                     /* ένα σύνολο σημάτων */
    sigemptyset(&set);                                /* άδειασέ το */
    sigaddset(&set, SIGINT);                          /* βάλε μέσα μόνο το SIGINT */
    if ((errno = pthread_sigmask(SIG_BLOCK, &set, NULL)) != 0)   /* το αρχικό thread μπλοκάρει ΠΡΟΣΩΡΙΝΑ το SIGINT */
        die("pthread_sigmask");                       /* οι pthread_* επιστρέφουν τον κωδικό λάθους → τον βάζουμε στο errno */

    struct proc_args args = { shm, id };              /* "πακέτο" ορισμάτων για το νέο thread */
    pthread_t tid;                                    /* εδώ γράφεται το αναγνωριστικό του νέου thread */
    if ((errno = pthread_create(&tid, NULL, receiver_thread, &args)) != 0)  /* ΝΕΟ thread: receiver_thread(&args).
                                                         Κληρονομεί τη μάσκα → γεννιέται με το SIGINT μπλοκαρισμένο */
        die("pthread_create");                        /* αν απέτυχε: τέλος */

    if ((errno = pthread_sigmask(SIG_UNBLOCK, &set, NULL)) != 0) /* το αρχικό thread ξαναδέχεται SIGINT
                                                         → το Ctrl+C πηγαίνει ΠΑΝΤΑ στον sender */
        die("pthread_sigmask");                       /* αν απέτυχε: τέλος */

    /* ---------- 5. Αρχικό thread: αποστολή ---------- */
    sender(shm, id);                                  /* διαβάζει, στέλνει, περιμένει ACK/NACK, ξαναστέλνει.
                                                         Επιστρέφει αφού στείλει TERM (TERM, Ctrl+D ή Ctrl+C) */

    /* ---------- 6. Τέλος ---------- */
    shm_detach(shm);                                  /* αποσύνδεση από την κοινή μνήμη (την καταστρέφει ο start) */
    return 0;                                         /* = exit(0): τέλος ΟΛΗΣ της διεργασίας, μαζί και του receiver */
}