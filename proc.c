#include <pthread.h>
#include <signal.h>
#include <string.h>
#include "ipc.h"

//Η "συνεννόηση" των δύο threads για τις απαντήσεις ACK / NACK
static sem_t reply_sem;//Ο receiver κάνει post όταν έρθει απάντηση
static int   reply_type;//MSG_ACK ή MSG_NACK


//Γίνεται 1 όταν ο χρήστης πατήσει Ctrl+C
static volatile sig_atomic_t interrupted = 0;

static void on_sigint(int sig) {
    (void)sig;
    interrupted = 1;
}

static int wait_reply(void) {
    while (sem_wait(&reply_sem) < 0) {
        if (errno != EINTR)
            die("sem_wait");
        if (interrupted)
            return -1;
    }
    return reply_type;
}

//Διαβάζει γραμμές από το πληκτρολόγιο και τις στέλνει στον ENC
//Επιστρέφει όταν ο χρήστης γράψει TERM, πατήσει Ctrl+D ή Ctrl+C
//Σε κάθε περίπτωση έχει σταλεί TERM
static void sender(struct shared *shm, int id) {
    struct mailbox *out = &shm->box[BOX_P_TO_ENC(id)];
    char line[MAX_TEXT + 2];//'\n' και '\0'
    struct message m;

    printf("P%d> type a message (TERM to quit)\n", id);
    while (!interrupted && fgets(line, sizeof(line), stdin) != NULL) {
        size_t len = strlen(line);

        if (len > 0 && line[len - 1] == '\n') {
            line[len - 1] = '\0';//Βγάζω το '\n' του Enter
        } else if (!feof(stdin)) {//Η γραμμή δεν χώρεσε οπότε κρατά τους πρώτους MAX_TEXT χαρακτήρες
            int c;
            while ((c = getchar()) != '\n' && c != EOF);//Διαβάζει όσους χαρακτήρες έμειναν εκτός fgets για να μην τους ξαναδιαβάσει
            line[MAX_TEXT] = '\0';
            printf("P%d: line too long, truncated to %d characters\n", id, MAX_TEXT);
        }

        if (strcmp(line, "TERM") == 0)
            break;

        m.type = MSG_DATA;
        snprintf(m.text, sizeof(m.text), "%s", line);

        int attempt, reply = 0;
        for (attempt = 1; attempt <= shm->n; attempt++) {
            send_msg(out, &m);
            reply = wait_reply();
            if (reply != MSG_NACK)
                break;
        }

        if (reply == MSG_NACK)
            printf("P%d: message \"%s\" was NOT delivered (%d attempts failed)\n", id, m.text, shm->n);
    }

    //Όπως κι αν τελείωσε η είσοδος (TERM, Ctrl+D, Ctrl+C) στέλνουμε
    //TERM ώστε να τερματίσουν και όλες οι υπόλοιπες διεργασίες
    if (interrupted)
        printf("\nP%d: Ctrl+C,terminating\n", id);
    else if (feof(stdin))
        printf("P%d: Ctrl+D,terminating\n", id);
    m.type = MSG_TERM;
    snprintf(m.text, sizeof(m.text), "TERM");
    send_msg(out, &m);
}

//Λαμβάνει μηνύματα από τον ENC και τα τυπώνει, μέχρι το TERM
static void receiver(struct shared *shm, int id) {
    struct mailbox *in = &shm->box[BOX_ENC_TO_P(id)];
    struct message m;

    do {
        recv_msg(in, &m);
                if (m.type == MSG_DATA) {
            printf("P%d received: %s\n", id, m.text);
        } else if (m.type == MSG_ACK || m.type == MSG_NACK) {
            reply_type = m.type;
            if (sem_post(&reply_sem) < 0)
                die("sem_post");
        }
    } while (m.type != MSG_TERM);

}

//Τα ορίσματα του thread λήψης
struct proc_args {
    struct shared *shm;
    int id;
};

//Η συνάρτηση από την οποία ξεκινά το thread λήψης
static void *receiver_thread(void *arg) {
    struct proc_args *a = arg;

    receiver(a->shm, a->id);

    exit(EXIT_SUCCESS);
}

int main(int argc, char *argv[]) {
    if (argc != 2 || (strcmp(argv[1], "1") != 0 && strcmp(argv[1], "2") != 0)) {
        fprintf(stderr, "Usage: %s <1|2>\n", argv[0]);
        return EXIT_FAILURE;
    }
    int id = argv[1][0] - '0';// '0' = 48 , 1 = '1' - '0' = 49 - 48 

    struct shared *shm = shm_attach();

    //Έλεγχος αν τρέχει ήδη άλλος P με τον ίδιο αριθμό
    if (shm->attached[id]) {
        fprintf(stderr, "proc: P%d is already running\n", id);
        shm_detach(shm);
        return EXIT_FAILURE;
    }
    shm->attached[id] = 1;

    /* ---------- 2. Ctrl+C: να μη σκοτώνει τον proc, αλλά να καλεί τον on_sigint ---------- */
    struct sigaction sa;
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGINT, &sa, NULL) < 0)
        die("sigaction");

    /* ---------- 3. Semaphore για τα ACK / NACK (sender <-> receiver) ---------- */
    if (sem_init(&reply_sem, 0, 0) < 0)
        die("sem_init");

    /* ---------- 4. Thread λήψης, με το Ctrl+C μπλοκαρισμένο σε αυτό ---------- */
    sigset_t set;//Ένα σύνολο σημάτων */
    sigemptyset(&set);//Άδειασέ το */
    sigaddset(&set, SIGINT);//Βάλε μέσα μόνο το SIGINT
    if ((errno = pthread_sigmask(SIG_BLOCK, &set, NULL)) != 0)
        die("pthread_sigmask");

    struct proc_args args = { shm, id };//Ορίσματα για το νέο thread
    pthread_t tid;
    if ((errno = pthread_create(&tid, NULL, receiver_thread, &args)) != 0)
        die("pthread_create");

    if ((errno = pthread_sigmask(SIG_UNBLOCK, &set, NULL)) != 0)
        die("pthread_sigmask");

    sender(shm, id);

    shm_detach(shm);
    return 0;
}