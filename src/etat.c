#include "etat.h"

#include <pthread.h>
#include <string.h>
#include <time.h>

static pthread_mutex_t verrou_clients = PTHREAD_MUTEX_INITIALIZER;
static int nb_clients = 0;
static int max_clients = 4;

typedef struct {
    const char *user;
    const char *pin;     /* en clair : acceptable pour l'exercice seulement */
    role_t      role;
    int         echecs;
    time_t      verrou_jusqua;
} compte_t;

static pthread_mutex_t verrou_etat = PTHREAD_MUTEX_INITIALIZER;
static compte_t comptes[] = {
    { "alice", "4821", ROLE_ADMIN, 0, 0 },
    { "bruno", "1379", ROLE_AGENT, 0, 0 },
    { "chloe", "5604", ROLE_AGENT, 0, 0 },
    { "david", "9250", ROLE_AGENT, 0, 0 },
    { "emma",  "3117", ROLE_ADMIN, 0, 0 },
};
#define NB_COMPTES (sizeof comptes / sizeof comptes[0])

void etat_init(int max)
{
    pthread_mutex_lock(&verrou_clients);
    max_clients = max;
    nb_clients = 0;
    pthread_mutex_unlock(&verrou_clients);
}

int etat_reserver_place(void)
{
    int ok = 0;

    pthread_mutex_lock(&verrou_clients);
    if (nb_clients < max_clients) {
        nb_clients++;
        ok = 1;
    }
    pthread_mutex_unlock(&verrou_clients);
    return ok;
}

int etat_liberer_place(void)
{
    int restants;

    pthread_mutex_lock(&verrou_clients);
    nb_clients--;
    restants = nb_clients;
    pthread_mutex_unlock(&verrou_clients);
    return restants;
}

int etat_nb_clients(void)
{
    int n;

    pthread_mutex_lock(&verrou_clients);
    n = nb_clients;
    pthread_mutex_unlock(&verrou_clients);
    return n;
}

resultat_auth_t etat_authentifier(const char *user, const char *pin,
                                  role_t *role, int *echecs)
{
    resultat_auth_t res = AUTH_DENIED;
    compte_t *c = NULL;

    *echecs = 0;
    for (size_t i = 0; i < NB_COMPTES; i++) {
        if (strcmp(comptes[i].user, user) == 0) {
            c = &comptes[i];
            break;
        }
    }
    if (c == NULL)
        return AUTH_DENIED;   /* table en lecture seule, pas besoin du verrou */

    pthread_mutex_lock(&verrou_etat);
    time_t maintenant = time(NULL);

    if (c->verrou_jusqua > maintenant) {
        res = AUTH_LOCKED;
    } else {
        if (c->verrou_jusqua != 0) {   /* verrou expire */
            c->verrou_jusqua = 0;
            c->echecs = 0;
        }
        if (strcmp(c->pin, pin) == 0) {
            c->echecs = 0;
            *role = c->role;
            res = AUTH_OK;
        } else {
            c->echecs++;
            if (c->echecs >= MAX_ECHECS)
                c->verrou_jusqua = maintenant + DUREE_VERROU_S;
            res = AUTH_DENIED;
        }
    }
    *echecs = c->echecs;
    pthread_mutex_unlock(&verrou_etat);
    return res;
}

const char *role_nom(role_t r)
{
    return r == ROLE_ADMIN ? "ADMIN" : "AGENT";
}
