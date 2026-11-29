#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "ipc.h"

struct shared *shm_create(double p, int n)
{
    /* 1. Δημιουργία του αντικειμένου. Το O_EXCL κάνει την κλήση να
     *    αποτύχει αν υπάρχει ήδη (π.χ. ξεχάστηκε από προηγούμενη εκτέλεση). */
    int fd = shm_open(SHM_NAME, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) {
        if (errno == EEXIST)
            fprintf(stderr, "start: %s already exists. Is another ./start running? If not, remove it with: rm /dev/shm%s\n",SHM_NAME, SHM_NAME);
        die("shm_open");
    }

    if (ftruncate(fd, sizeof(struct shared)) < 0)
        die("ftruncate");

    struct shared *shm = mmap(NULL, sizeof(struct shared),PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shm == MAP_FAILED)
        die("mmap");

    close(fd);

    shm->p = p;
    shm->n = n;

    // Αρχικοποίηση semaphores.Κάθε κουτί ξεκινά άδειο: empty=1, full=0.
    for (int i = 0; i < NUM_BOXES; i++) {
        if (sem_init(&shm->box[i].empty, 1, 1) < 0)
            die("sem_init empty");
        if (sem_init(&shm->box[i].full, 1, 0) < 0)
            die("sem_init full");
    }

    return shm;
}

struct shared *shm_attach(void) {
    int fd = shm_open(SHM_NAME, O_RDWR, 0);
    if (fd < 0) {
        if (errno == ENOENT)
            fprintf(stderr, "proc: shared memory not found, run ./start first.\n");
        die("shm_open");
    }

    struct shared *shm = mmap(NULL, sizeof(struct shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shm == MAP_FAILED)
        die("mmap");
    close(fd);

    return shm;
}

void shm_detach(struct shared *shm) {
    munmap(shm, sizeof(struct shared));
}

void shm_destroy(struct shared *shm) {
    for (int i = 0; i < NUM_BOXES; i++) {
        sem_destroy(&shm->box[i].empty);
        sem_destroy(&shm->box[i].full);
    }
    munmap(shm, sizeof(struct shared));
    shm_unlink(SHM_NAME);
}

/* P: μείωσε τον semaphore κατά 1. Αν είναι 0, κοιμήσου μέχρι να γίνει > 0.
 * Αν ο ύπνος διακοπεί από σήμα (EINTR), ξαναπροσπάθησε. */
static void P(sem_t *s) {
    while (sem_wait(s) < 0)
        if (errno != EINTR)
            die("sem_wait");
}

/* V: αύξησε τον semaphore κατά 1 (και ξύπνα όποιον περιμένει). */
static void V(sem_t *s) {
    if (sem_post(s) < 0)
        die("sem_post");
}

/* ------------------------------------------------------------------ */
/* Αποστολή / λήψη μηνύματος                                            */
/* ------------------------------------------------------------------ */

void send_msg(struct mailbox *b, const struct message *m) {
    P(&b->empty);       /* περίμενε να υπάρχει ελεύθερη θέση */
    b->msg = *m;        /* αντέγραψε το μήνυμα μέσα στο κουτί */
    V(&b->full);        /* ειδοποίησε: υπάρχει μήνυμα        */
}


void recv_msg(struct mailbox *b, struct message *m) {
    P(&b->full);//Ππερίμενε να υπάρχει μήνυμα
    *m = b->msg;//Αντέγραψέ το έξω από το κουτί
    V(&b->empty);//Ειδοποίησε: η θέση είναι ελεύθερη
}

const char *msg_type_name(int type) {
    switch (type) {
    case MSG_DATA: return "DATA";
    case MSG_ACK:  return "ACK";
    case MSG_NACK: return "NACK";
    case MSG_TERM: return "TERM";
    default:       return "?";
    }
}