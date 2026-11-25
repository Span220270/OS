/*
 * start.c - εκκινεί το σύστημα.
 *
 * Χρήση: ./start -p <πιθανότητα> -n <προσπάθειες>
 *   p : πραγματικός αριθμός στο [0, 1]
 *   n : θετικός ακέραιος (>= 1)
 *
 * Βήμα 1: μόνο έλεγχος παραμέτρων. Αν κάτι είναι λάθος, τυπώνουμε
 * μήνυμα χρήσης και τερματίζουμε ΠΡΙΝ δημιουργηθεί οποιαδήποτε δομή IPC.
 */
#include <limits.h>
#include <math.h>
#include <sys/wait.h>
#include <unistd.h>
#include "ipc.h"
#include "roles.h"
#include <signal.h>

static void usage(const char *prog)
{
        fprintf(stderr, "Usage: %s -p <probability 0..1> -n <attempts >= 1>\n",
            prog);
    exit(EXIT_FAILURE);
}

/* Οι τρεις διεργασίες-παιδιά που γεννά ο start. */
enum role { ROLE_ENC1, ROLE_ENC2, ROLE_CHAN };

/* Γεννά ένα παιδί που εκτελεί τον ρόλο role. Ο γονιός επιστρέφει αμέσως.
 * Το παιδί ΔΕΝ επιστρέφει ποτέ: τερματίζει με exit() όταν τελειώσει. */
static void spawn(struct shared *shm, enum role role)
{
    pid_t pid = fork();
    if (pid < 0)
        die("fork");

    if (pid > 0)            /* γονιός: το pid είναι του παιδιού */
        return;

    /* ---- από εδώ και κάτω τρέχει ΜΟΝΟ το παιδί (pid == 0) ---- */
    
    /* Ctrl+C (SIGINT) τερματίζει το παιδί. Το ορίζουμε ρητά, γιατί αν ο
     * start ξεκίνησε με το SIGINT ήδη αγνοημένο (π.χ. από script με &),
     * το παιδί θα το κληρονομούσε. */
    signal(SIGINT, SIG_DFL);

    switch (role) {
    case ROLE_ENC1: run_enc(shm, 1); break;
    case ROLE_ENC2: run_enc(shm, 2); break;
    case ROLE_CHAN: run_chan(shm);   break;
    }
    shm_detach(shm);
    exit(EXIT_SUCCESS);
}

/* Μετατρέπει το s σε double. Επιστρέφει 0 αν πέτυχε, -1 αν όχι. */
static int parse_double(const char *s, double *out)
{
    char *end;

    errno = 0;
    double v = strtod(s, &end);//Γιατί όχι απλώς atof(s): η atof δεν έχει τρόπο να αναφέρει λάθος.
    // Η atof("abc") επιστρέφει 0.0, και το ./start -p abc -n 3 θα έτρεχε σαν να έγραψες -p 0.
    // Αυτό θα ήταν bug.
    if (errno != 0 || end == s || *end != '\0' || !isfinite(v))
        return -1;
    *out = v;
    return 0;
}

/* Μετατρέπει το s σε int. Επιστρέφει 0 αν πέτυχε, -1 αν όχι. */
static int parse_int(const char *s, int *out)
{
    char *end;

    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < INT_MIN || v > INT_MAX)
        return -1;
    *out = (int)v;
    return 0;
}

int main(int argc, char *argv[])
{
    double p = -1.0;
    int n = 0;
    int have_p = 0, have_n = 0;
    int opt;
    int quiet = 0;
        while ((opt = getopt(argc, argv, "p:n:q")) != -1) {
        switch (opt) {
    
        case 'p':
            if (parse_double(optarg, &p) < 0)
                usage(argv[0]);
            have_p = 1;
            break;
        case 'n':
            if (parse_int(optarg, &n) < 0)
                usage(argv[0]);
            have_n = 1;
            break;
        default:                    /* άγνωστη επιλογή ή λείπει τιμή */
            usage(argv[0]);
        }
    }

    if (!have_p || !have_n || optind != argc)
        usage(argv[0]);
    if (p < 0.0 || p > 1.0 || n < 1)
        usage(argv[0]);

        /* --- Από εδώ και κάτω οι παράμετροι είναι σίγουρα σωστές. --- */
    struct shared *shm = shm_create(p, n);

    shm->verbose = !quiet;

    printf("start: shared memory %s created (%zu bytes), p = %g, n = %d\n",
           SHM_NAME, sizeof(struct shared), shm->p, shm->n);
            /* Πριν το fork: άδειασε ό,τι έχει μείνει στον buffer του printf,
     * αλλιώς μπορεί να τυπωθεί μία φορά από κάθε παιδί. */
    fflush(stdout);

    spawn(shm, ROLE_ENC1);
    spawn(shm, ROLE_ENC2);
    spawn(shm, ROLE_CHAN);

        /* Ctrl+C στο τερματικό του start στέλνει SIGINT σε ΟΛΗ την ομάδα:
     * στον start και στα 3 παιδιά. Τα παιδιά πεθαίνουν (προεπιλογή),
     * ο start το αγνοεί, ώστε να φτάσει στο wait() και να καθαρίσει.
     * Μπαίνει ΜΕΤΑ τα fork, για να μην το κληρονομήσουν τα παιδιά. */
    signal(SIGINT, SIG_IGN);

    printf("start: ENC1, ENC2, CHAN started. Run ./proc 2 and ./proc 1 "
           "in other terminals.\n");

    /* Περίμενε να τερματίσουν και τα 3 παιδιά. */
    for (int i = 0; i < 3; i++)
        while (wait(NULL) < 0)
            if (errno != EINTR)
                die("wait");

    printf("start: all children finished.\n");


    shm_destroy(shm);
    printf("start: shared memory removed.\n");

    return 0;
}