#ifndef NET_UTIL_H
#define NET_UTIL_H

#include <stddef.h>
#include <sys/types.h>

#define MAX_LIGNE 256 /* '\n' compris */

typedef struct {
    char   buf[MAX_LIGNE];
    size_t len;
    int    en_rejet;
} tampon_ligne_t;

#define LIGNE_ERREUR    (-1)
#define LIGNE_TROP_LONG (-2)

void tampon_init(tampon_ligne_t *tl);

/* Retour : >= 0 longueur de la ligne, 0 + *ferme = 1 si le client a ferme,
 * LIGNE_ERREUR, ou LIGNE_TROP_LONG (le reste est jete jusqu'au '\n'). */
ssize_t lire_ligne(int fd, tampon_ligne_t *tl,
                   char *ligne, size_t taille, int *ferme);

int envoyer_tout(int fd, const char *buf, size_t len);

int repondre(int fd, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

#endif /* NET_UTIL_H */
