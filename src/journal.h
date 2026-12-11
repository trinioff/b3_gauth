#ifndef JOURNAL_H
#define JOURNAL_H

#include "contexte.h"

#define FICHIER_JOURNAL "gate-auth.log"

int  journal_ouvrir(const char *chemin);
void journal_fermer(void);

/* 2026-12-07T14:03:12 [WARN] s=12 127.0.0.1:51368 BUSY refuse
 * ctx peut etre NULL (evenement du serveur). Jamais de PIN ici. */
void journaliser(const char *niveau, const contexte_client_t *ctx,
                 const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

#endif /* JOURNAL_H */
