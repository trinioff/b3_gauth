#include "net_util.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

void tampon_init(tampon_ligne_t *tl)
{
    memset(tl, 0, sizeof *tl);
}

/* -3 : il faut lire plus d'octets */
static ssize_t extraire_ligne(tampon_ligne_t *tl, char *ligne, size_t taille)
{
    char *nl = memchr(tl->buf, '\n', tl->len);

    if (tl->en_rejet) {
        if (nl == NULL) {
            tl->len = 0;
            return -3;
        }
        size_t reste = tl->len - (size_t)(nl - tl->buf) - 1;
        memmove(tl->buf, nl + 1, reste);
        tl->len = reste;
        tl->en_rejet = 0;
        nl = memchr(tl->buf, '\n', tl->len);
    }

    if (nl == NULL) {
        if (tl->len >= MAX_LIGNE) {
            tl->len = 0;
            tl->en_rejet = 1;
            return LIGNE_TROP_LONG;
        }
        return -3;
    }

    size_t lg = (size_t)(nl - tl->buf);
    size_t consomme = lg + 1;
    if (lg > 0 && tl->buf[lg - 1] == '\r')
        lg--;

    if (lg >= taille) {
        memmove(tl->buf, tl->buf + consomme, tl->len - consomme);
        tl->len -= consomme;
        return LIGNE_TROP_LONG;
    }

    memcpy(ligne, tl->buf, lg);
    ligne[lg] = '\0';
    memmove(tl->buf, tl->buf + consomme, tl->len - consomme);
    tl->len -= consomme;
    return (ssize_t)lg;
}

ssize_t lire_ligne(int fd, tampon_ligne_t *tl,
                   char *ligne, size_t taille, int *ferme)
{
    *ferme = 0;
    if (taille == 0)
        return LIGNE_ERREUR;

    for (;;) {
        ssize_t r = extraire_ligne(tl, ligne, taille);
        if (r != -3)
            return r;

        ssize_t n = recv(fd, tl->buf + tl->len, MAX_LIGNE - tl->len, 0);
        if (n == 0) {
            *ferme = 1;
            return 0;
        }
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return LIGNE_ERREUR;
        }
        tl->len += (size_t)n;
    }
}

int envoyer_tout(int fd, const char *buf, size_t len)
{
    size_t envoye = 0;

    while (envoye < len) {
        ssize_t n = send(fd, buf + envoye, len - envoye, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        envoye += (size_t)n;
    }
    return 0;
}

int repondre(int fd, const char *fmt, ...)
{
    char tampon[MAX_LIGNE * 2];
    va_list ap;

    va_start(ap, fmt);
    int n = vsnprintf(tampon, sizeof tampon, fmt, ap);
    va_end(ap);

    if (n < 0 || (size_t)n >= sizeof tampon)
        return -1;
    return envoyer_tout(fd, tampon, (size_t)n);
}
