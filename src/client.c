#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "net_util.h"

#define PAUSE_FRAG_MS 100

static void usage(const char *prog)
{
    fprintf(stderr, "Usage : %s <ip> <port> [-frag <n>]\n", prog);
}

static int lire_entier(const char *s, long min, long max, long *res)
{
    char *fin = NULL;

    errno = 0;
    long v = strtol(s, &fin, 10);
    if (errno != 0 || fin == s || *fin != '\0' || v < min || v > max)
        return -1;
    *res = v;
    return 0;
}

static void pause_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
        ;
}

static int envoyer_fragmente(int fd, const char *buf, size_t len, size_t frag)
{
    if (frag == 0)
        return envoyer_tout(fd, buf, len);

    for (size_t off = 0; off < len; off += frag) {
        size_t morceau = (len - off < frag) ? len - off : frag;
        if (off > 0)
            pause_ms(PAUSE_FRAG_MS);
        if (envoyer_tout(fd, buf + off, morceau) != 0)
            return -1;
    }
    return 0;
}

/* 1 ligne affichee, 0 serveur ferme, -1 erreur */
static int afficher_reponse(int fd, tampon_ligne_t *tl, char *ligne,
                            size_t taille)
{
    int ferme = 0;
    ssize_t n = lire_ligne(fd, tl, ligne, taille, &ferme);

    if (n == LIGNE_TROP_LONG) {
        fprintf(stderr, "[client] reponse trop longue ignoree\n");
        return 1;
    }
    if (n < 0) {
        perror("recv");
        return -1;
    }
    if (ferme) {
        printf("[client] connexion fermee par le serveur\n");
        return 0;
    }
    printf("%s\n", ligne);
    fflush(stdout);
    return 1;
}

int main(int argc, char *argv[])
{
    long port = 0, frag = 0;
    struct sockaddr_in adr;

    if (argc != 3 && argc != 5) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (lire_entier(argv[2], 1, 65535, &port) != 0) {
        fprintf(stderr, "Port invalide : %s\n", argv[2]);
        return EXIT_FAILURE;
    }
    if (argc == 5) {
        if (strcmp(argv[3], "-frag") != 0 ||
            lire_entier(argv[4], 1, MAX_LIGNE, &frag) != 0) {
            usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    memset(&adr, 0, sizeof adr);
    adr.sin_family = AF_INET;
    adr.sin_port = htons((unsigned short)port);
    if (inet_pton(AF_INET, argv[1], &adr.sin_addr) != 1) {
        fprintf(stderr, "Adresse IPv4 invalide : %s\n", argv[1]);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }
    if (connect(fd, (struct sockaddr *)&adr, sizeof adr) < 0) {
        perror("connect");
        close(fd);
        return EXIT_FAILURE;
    }

    tampon_ligne_t tl;
    char rep[MAX_LIGNE];
    char *saisie = NULL;
    size_t cap = 0;
    int code = EXIT_SUCCESS;

    tampon_init(&tl);

    int r = afficher_reponse(fd, &tl, rep, sizeof rep);
    if (r <= 0 || strcmp(rep, "BUSY") == 0) {
        code = (r < 0) ? EXIT_FAILURE : EXIT_SUCCESS;
        goto fin;
    }

    for (;;) {
        ssize_t lu = getline(&saisie, &cap, stdin);
        if (lu < 0)
            break;
        if (lu > 0 && saisie[lu - 1] == '\n')
            lu--;

        char *paquet = malloc((size_t)lu + 1);
        if (paquet == NULL) {
            perror("malloc");
            code = EXIT_FAILURE;
            break;
        }
        memcpy(paquet, saisie, (size_t)lu);
        paquet[lu] = '\n';
        int e = envoyer_fragmente(fd, paquet, (size_t)lu + 1, (size_t)frag);
        free(paquet);
        if (e != 0) {
            perror("send");
            code = EXIT_FAILURE;
            break;
        }

        r = afficher_reponse(fd, &tl, rep, sizeof rep);
        if (r < 0) {
            code = EXIT_FAILURE;
            break;
        }
        if (r == 0 || strcmp(rep, "BYE") == 0)
            break;
    }

fin:
    free(saisie);
    close(fd);
    return code;
}
