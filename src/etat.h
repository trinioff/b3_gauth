#ifndef ETAT_H
#define ETAT_H

/*
 * Ordre de verrouillage (EX-14) :
 *     verrou_clients -> verrou_etat -> verrou_journal
 *
 * En pratique on ne tient jamais deux verrous en meme temps : chaque
 * fonction d'etat.c prend son verrou, travaille en memoire et le rend.
 * La journalisation est faite par l'appelant, apres.
 * Pas de recv/send/sleep sous verrou.
 *
 * verrou_clients : nb_clients, max_clients
 * verrou_etat    : comptes (echecs, verrouillage)
 * verrou_journal : fichier journal (journal.c)
 */

void etat_init(int max_clients);

/* test + increment dans la meme section critique.
 * 1 : place reservee, 0 : serveur plein (BUSY) */
int etat_reserver_place(void);

/* decrement, retourne le nombre de clients restants */
int etat_liberer_place(void);

int etat_nb_clients(void);

#define MAX_ECHECS     3    /* echecs consecutifs avant verrouillage */
#define DUREE_VERROU_S 60

typedef enum { ROLE_AGENT, ROLE_ADMIN } role_t;

typedef enum { AUTH_OK, AUTH_DENIED, AUTH_LOCKED } resultat_auth_t;

/* verrouillage, comparaison du PIN et mise a jour du compteur dans une
 * seule section critique : 4 connexions en parallele = 3 essais max.
 * Compte inconnu ou PIN faux : AUTH_DENIED dans les deux cas.
 * *echecs : compteur apres l'essai (pour le journal) */
resultat_auth_t etat_authentifier(const char *user, const char *pin,
                                  role_t *role, int *echecs);

const char *role_nom(role_t r);

#endif /* ETAT_H */
