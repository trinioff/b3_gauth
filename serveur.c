#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "contexte.h"
#include "net_util.h"
#include "protocole.h"

#define PORT_DEFAUT        7000
#define MAX_CLIENTS_DEFAUT 4
#define BACKLOG            16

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

void *gerer_client(void *arg)
{
    contexte_client_t *ctx = arg;
    tampon_ligne_t tl;
    char ligne[MAX_LIGNE];
    char reponse[MAX_LIGNE];

    tampon_init(&tl);
    fprintf(stderr, "session %lu : connexion\n", ctx->id_session);

    if (repondre(ctx->fd, "HELLO %s v1\n", SERVICE) != 0)
        goto fin;

    for (;;) {
        int ferme = 0;
        ssize_t n = lire_ligne(ctx->fd, &tl, ligne, sizeof ligne, &ferme);

        if (n == LIGNE_TROP_LONG) {
            if (repondre(ctx->fd, "ERR 413 LINE_TOO_LONG\n") != 0)
                goto fin;
            continue;
        }
        if (n == LIGNE_ERREUR || ferme)
            goto fin;

        action_t a = traiter_commande(ctx, ligne, reponse, sizeof reponse);
        if (envoyer_tout(ctx->fd, reponse, strlen(reponse)) != 0)
            goto fin;
        if (a == ACTION_FERMER)
            goto fin;
    }

fin:
    close(ctx->fd);
    fprintf(stderr, "session %lu : deconnexion\n", ctx->id_session);
    free(ctx);
    return NULL;
}

static int creer_socket_ecoute(unsigned short port)
{
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        perror("socket");
        return -1;
    }

    int oui = 1;
    if (setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &oui, sizeof oui) < 0) {
        perror("setsockopt");
        close(srv);
        return -1;
    }

    struct sockaddr_in adr;
    memset(&adr, 0, sizeof adr);
    adr.sin_family = AF_INET;
    adr.sin_addr.s_addr = htonl(INADDR_ANY);
    adr.sin_port = htons(port);

    if (bind(srv, (struct sockaddr *)&adr, sizeof adr) < 0) {
        perror("bind");
        close(srv);
        return -1;
    }
    if (listen(srv, BACKLOG) < 0) {
        perror("listen");
        close(srv);
        return -1;
    }
    return srv;
}

int main(int argc, char *argv[])
{
    long port = PORT_DEFAUT, max_clients = MAX_CLIENTS_DEFAUT;

    if (argc > 3 ||
        (argc >= 2 && lire_entier(argv[1], 1024, 65535, &port) != 0) ||
        (argc >= 3 && lire_entier(argv[2], 1, 1000, &max_clients) != 0)) {
        fprintf(stderr, "Usage : %s [port 1024-65535] [max_clients 1-1000]\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    int srv = creer_socket_ecoute((unsigned short)port);
    if (srv < 0)
        return EXIT_FAILURE;

    fprintf(stderr, "serveur sur le port %ld (max_clients=%ld)\n",
            port, max_clients);

    unsigned long prochain_id = 0;

    for (;;) {
        struct sockaddr_in adr;
        socklen_t lg = sizeof adr;

        int cli = accept(srv, (struct sockaddr *)&adr, &lg);
        if (cli < 0) {
            if (errno != EINTR)
                perror("accept");
            continue;
        }

        contexte_client_t *ctx = malloc(sizeof *ctx);
        if (ctx == NULL) {
            perror("malloc");
            close(cli);
            continue;
        }
        ctx->fd = cli;
        ctx->adr = adr;
        ctx->id_session = ++prochain_id;

        gerer_client(ctx);   /* J2 : pthread_create + pthread_detach */
    }

    close(srv);
    return EXIT_SUCCESS;
}
