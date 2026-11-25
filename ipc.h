#ifndef IPC_H
#define IPC_H

#include "common.h"

/* (start) Δημιουργεί την κοινή μνήμη, γράφει p και n, αρχικοποιεί τους
 * semaphores. Επιστρέφει δείκτη στην κοινή μνήμη. */
struct shared *shm_create(double p, int n);

/* (proc) Συνδέεται σε κοινή μνήμη που έχει ήδη φτιάξει ο start. */
struct shared *shm_attach(void);

/* (όλοι) Αποσυνδέει την κοινή μνήμη από αυτή τη διεργασία. */
void shm_detach(struct shared *shm);

/* (start, στο τέλος) Καταστρέφει semaphores, αποσυνδέει και σβήνει
 * την κοινή μνήμη από το σύστημα. */
void shm_destroy(struct shared *shm);

/* Βάζει το μήνυμα *m στο γραμματοκιβώτιο b.
 * Αν το κουτί είναι γεμάτο, η διεργασία κοιμάται μέχρι να αδειάσει. */
void send_msg(struct mailbox *b, const struct message *m);

/* Βγάζει το μήνυμα από το γραμματοκιβώτιο b και το γράφει στο *m.
 * Αν το κουτί είναι άδειο, η διεργασία κοιμάται μέχρι να έρθει μήνυμα. */
void recv_msg(struct mailbox *b, struct message *m);

/* Το όνομα ενός είδους μηνύματος ("DATA", "ACK", ...), για εκτυπώσεις. */
const char *msg_type_name(int type);

#endif