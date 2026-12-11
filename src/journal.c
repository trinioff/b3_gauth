#include "journal.h"

#include <arpa/inet.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

static pthread_mutex_t verrou_journal = PTHREAD_MUTEX_INITIALIZER;
static FILE *fichier = NULL;

int journal_ouvrir(const char *chemin)
{
    FILE *f = fopen(chemin, "a");
    if (f == NULL) {
        perror(chemin);
        return -1;
    }
    pthread_mutex_lock(&verrou_journal);
    fichier = f;
    pthread_mutex_unlock(&verrou_journal);
    return 0;
}

void journal_fermer(void)
{
    pthread_mutex_lock(&verrou_journal);
    if (fichier != NULL)
        fclose(fichier);
    fichier = NULL;
    pthread_mutex_unlock(&verrou_journal);
}

/* caracteres de controle et non ASCII -> \xNN : un client ne peut pas
 * fabriquer une fausse ligne de journal avec \r ou \n */
static void neutraliser(const char *src, char *dst, size_t taille)
{
    size_t j = 0;

    for (size_t i = 0; src[i] != '\0' && j + 5 < taille; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c < 0x20 || c >= 0x7f || c == '\\') {
            snprintf(dst + j, taille - j, "\\x%02x", c);
            j += 4;
        } else {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

void journaliser(const char *niveau, const contexte_client_t *ctx,
                 const char *fmt, ...)
{
    char brut[512], message[512 * 4], horodatage[32], qui[64];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(brut, sizeof brut, fmt, ap);
    va_end(ap);
    neutraliser(brut, message, sizeof message);

    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);   /* localtime() pas reentrante */
    strftime(horodatage, sizeof horodatage, "%Y-%m-%dT%H:%M:%S", &tm);

    if (ctx != NULL) {
        char ip[INET_ADDRSTRLEN] = "?";
        inet_ntop(AF_INET, &ctx->adr.sin_addr, ip, sizeof ip);
        snprintf(qui, sizeof qui, "s=%lu %s:%u", ctx->id_session, ip,
                 (unsigned)ntohs(ctx->adr.sin_port));
    } else {
        snprintf(qui, sizeof qui, "s=- serveur");
    }

    /* tout est formate avant : on ne fait que les ecritures sous verrou */
    pthread_mutex_lock(&verrou_journal);
    fprintf(stderr, "%s [%s] %s %s\n", horodatage, niveau, qui, message);
    if (fichier != NULL) {
        fprintf(fichier, "%s [%s] %s %s\n", horodatage, niveau, qui, message);
        fflush(fichier);
    }
    pthread_mutex_unlock(&verrou_journal);
}
