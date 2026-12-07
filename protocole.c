#include "protocole.h"

#include <stdio.h>
#include <string.h>

/* TODO J3 : LOGIN, WHOAMI, OPEN, LOGOUT */
action_t traiter_commande(const contexte_client_t *ctx,
                          const char *ligne,
                          char *reponse, size_t taille)
{
    (void)ctx;

    if (strcmp(ligne, "QUIT") == 0) {
        snprintf(reponse, taille, "BYE\n");
        return ACTION_FERMER;
    }
    snprintf(reponse, taille, "ERR 400 UNKNOWN_CMD\n");
    return ACTION_CONTINUER;
}
