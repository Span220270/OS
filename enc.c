/*
 * enc.c - η διεργασία ENC1 / ENC2.
 *
 * Δύο κατευθύνσεις:
 *   εξερχόμενα: P -> ENC -> CHAN   (στο Βήμα 6 θα προσθέτει checksum)
 *   εισερχόμενα: CHAN -> ENC -> P  (στο Βήμα 6 θα ελέγχει checksum)
 *
 * Βήμα 4: απλή προώθηση, μόνο προς μία κατεύθυνση (P1 -> P2):
 * ο ENC1 κάνει τα εξερχόμενα, ο ENC2 τα εισερχόμενα.
 */
#include <pthread.h>
#include "hash.h"
#include "ipc.h"
#include "roles.h"


/* P -> ENC -> CHAN: ό,τι στέλνει ο χρήστης, παίρνει checksum και πάει
 * στο κανάλι. */
static void enc_outgoing(struct shared *shm, int id)
{
    struct mailbox *in  = &shm->box[BOX_P_TO_ENC(id)];
    struct mailbox *out = &shm->box[BOX_ENC_TO_CHAN(id)];
    struct message m;

    do {
        recv_msg(in, &m);
        if (m.type == MSG_DATA)
            checksum_add(m.text, sizeof(m.text));
        printf("[ENC%d] P%d -> CHAN: %s \"%s\"\n",
               id, id, msg_type_name(m.type), m.text);
        send_msg(out, &m);
    } while (m.type != MSG_TERM);
}

/* Στέλνει ένα μήνυμα χωρίς κείμενο (ACK ή NACK) στο κουτί b. */
static void send_reply(struct mailbox *b, int type)
{
    struct message r;

    r.type = type;
    r.text[0] = '\0';
    send_msg(b, &r);
}

/* CHAN -> ENC -> P: ό,τι έρχεται από το κανάλι.
 *   DATA      : έλεγχος checksum. Σωστό -> κείμενο στον P + ACK στο κανάλι.
 *                                  Λάθος -> NACK στο κανάλι (το κείμενο χάνεται).
 *               Αν ο P δεν τρέχει -> NACK (δεν υπάρχει παραλήπτης).
 *   ACK, NACK : απάντηση για μήνυμα του ΔΙΚΟΥ μας P -> προώθηση σε αυτόν.
 *   TERM      : προώθηση στον P και τέλος. */
static void enc_incoming(struct shared *shm, int id)
{
    struct mailbox *in   = &shm->box[BOX_CHAN_TO_ENC(id)];
    struct mailbox *to_p = &shm->box[BOX_ENC_TO_P(id)];
    struct mailbox *back = &shm->box[BOX_ENC_TO_CHAN(id)];
    struct message m;

    do {
        recv_msg(in, &m);

                if (m.type == MSG_DATA) {
            if (!shm->attached[id]) {
                printf("[ENC%d] P%d is not running -> NACK -> CHAN\n", id, id);
                send_reply(back, MSG_NACK);
            } else if (checksum_check(m.text)) {
                printf("[ENC%d] checksum OK  -> P%d: \"%s\", ACK -> CHAN\n",
                       id, id, m.text);
                send_msg(to_p, &m);
                send_reply(back, MSG_ACK);
            } else {
                printf("[ENC%d] checksum BAD -> NACK -> CHAN\n", id);
                send_reply(back, MSG_NACK);
            }
                } else if (m.type == MSG_TERM && !shm->attached[id]) {
            /* Κανείς δεν θα το διάβαζε· αν το στέλναμε, θα κολλούσαμε
             * σε ένα κουτί που δεν αδειάζει ποτέ. */
            printf("[ENC%d] TERM, P%d is not running\n", id, id);
        } else {
            printf("[ENC%d] CHAN -> P%d: %s\n", id, id,
                   msg_type_name(m.type));
            send_msg(to_p, &m);
        }   
    } while (m.type != MSG_TERM);
}

/* Τα ορίσματα του δεύτερου thread. */
struct enc_args {
    struct shared *shm;
    int id;
};

/* Η συνάρτηση από την οποία ξεκινά το δεύτερο thread (εισερχόμενα). */
static void *incoming_thread(void *arg)
{
    struct enc_args *a = arg;

    enc_incoming(a->shm, a->id);

    /* Το TERM ήρθε από το κανάλι και προωθήθηκε στον P: τερματίζει
     * όλη η διεργασία (και το thread των εξερχομένων). */
    printf("[ENC%d] got TERM, exiting\n", a->id);
    exit(EXIT_SUCCESS);
}

void run_enc(struct shared *shm, int id)
{
    printf("[ENC%d] started\n", id);

    /* Thread 2: CHAN -> ENC -> P. */
    struct enc_args args = { shm, id };
    pthread_t tid;
    if ((errno = pthread_create(&tid, NULL, incoming_thread, &args)) != 0)
        die("pthread_create");

    /* Thread 1 (το αρχικό): P -> ENC -> CHAN. */
    enc_outgoing(shm, id);

    printf("[ENC%d] got TERM, exiting\n", id);
}