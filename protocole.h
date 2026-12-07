#ifndef PROTOCOLE_H
#define PROTOCOLE_H

#include <stddef.h>

#include "contexte.h"

typedef enum { ACTION_CONTINUER, ACTION_FERMER } action_t;

/* Ecrit la reponse (terminee par '\n') dans reponse, sans depasser taille. */
action_t traiter_commande(const contexte_client_t *ctx,
                          const char *ligne,
                          char *reponse, size_t taille);

#endif /* PROTOCOLE_H */
