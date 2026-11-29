#include <limits.h>
#include <math.h>
#include <sys/wait.h>
#include <unistd.h>
#include "ipc.h"
#include "roles.h"
#include <signal.h>

static void usage(const char *prog) {
        fprintf(stderr, "Usage: %s -p <probability 0..1> -n <attempts >= 1>\n",
            prog);
    exit(EXIT_FAILURE);
}

//Οι τρεις διεργασίες-παιδιά που γεννά ο start
enum role { ROLE_ENC1, ROLE_ENC2, ROLE_CHAN };

//Γεννά ένα παιδί που εκτελεί τον ρόλο role.Ο γονιός επιστρέφει αμέσως
//Το παιδί ΔΕΝ επιστρέφει ποτέ,τερματίζει με exit() όταν τελειώσει.
static void spawn(struct shared *shm, enum role role) {
    pid_t pid = fork();
    if (pid < 0)
        die("fork");

    if (pid > 0)
        return;

    signal(SIGINT, SIG_DFL);

    switch (role) {
    case ROLE_ENC1: run_enc(shm, 1); break;
    case ROLE_ENC2: run_enc(shm, 2); break;
    case ROLE_CHAN: run_chan(shm);   break;
    }
    shm_detach(shm);
    exit(EXIT_SUCCESS);
}

static int parse_double(const char *s, double *out) {
    char *end;

    errno = 0;
    double v = strtod(s, &end);//strtod για να βρίσκω τυχόν λάθη όπως γράμματα αντί για αριθμό.
    if (errno != 0 || end == s || *end != '\0' || !isfinite(v))
        return -1;
    *out = v;
    return 0;
}

static int parse_int(const char *s, int *out) {
    char *end;

    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < INT_MIN || v > INT_MAX)
        return -1;
    *out = (int)v;
    return 0;
}

int main(int argc, char *argv[]) {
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
        default:
            usage(argv[0]);
        }
    }

    if (!have_p || !have_n || optind != argc)
        usage(argv[0]);
    if (p < 0.0 || p > 1.0 || n < 1)
        usage(argv[0]);

    struct shared *shm = shm_create(p, n);

    shm->verbose = !quiet;

    printf("Shared memory created, p = %g, n = %d\n", shm->p, shm->n);

    fflush(stdout);

    spawn(shm, ROLE_ENC1);
    spawn(shm, ROLE_ENC2);
    spawn(shm, ROLE_CHAN);

    signal(SIGINT, SIG_IGN);

    //Περιμένει να τερματίσουν και τα 3 παιδιά
    for (int i = 0; i < 3; i++)
        while (wait(NULL) < 0)
            if (errno != EINTR)
                die("wait");

    printf("\nAll children finished\n");


    shm_destroy(shm);
    printf("\nShared memory removed\n");

    return 0;
}