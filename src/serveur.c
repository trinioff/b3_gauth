#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "contexte.h"
#include "etat.h"
#include "journal.h"
#include "net_util.h"
#include "protocole.h"

#define PORT_DEFAUT        7000
#define MAX_CLIENTS_DEFAUT 4
#define BACKLOG            16
#define DELAI_INACTIVITE   60   /* secondes (EX-10) */
#define MAX_DEPASSEMENTS   3    /* lignes trop longues avant fermeture (EX-07) */

/* mis a 1 par SIGINT / SIGTERM : on arrete d'accepter (bonus) */
static volatile sig_atomic_t arret = 0;

static void sur_signal(int sig)
{
    (void)sig;
    arret = 1;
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

void *gerer_client(void *arg)
{
    contexte_client_t *ctx = arg;
    tampon_ligne_t tl;
    char ligne[MAX_LIGNE];
    char reponse[MAX_LIGNE];
    const char *cause = "fermeture client";
    int depassements = 0;

    tampon_init(&tl);
    journaliser("INFO", ctx, "CONNECT");

    /* recv() rend -1 / EAGAIN si rien n'arrive pendant DELAI_INACTIVITE */
    struct timeval delai = { DELAI_INACTIVITE, 0 };
    if (setsockopt(ctx->fd, SOL_SOCKET, SO_RCVTIMEO, &delai, sizeof delai) < 0) {
        perror("setsockopt SO_RCVTIMEO");
        cause = "erreur setsockopt";
        goto fin;
    }

    if (repondre(ctx->fd, "HELLO %s v1\n", SERVICE) != 0)
        goto fin;

    for (;;) {
        int ferme = 0;
        ssize_t n = lire_ligne(ctx->fd, &tl, ligne, sizeof ligne, &ferme);

        if (n == LIGNE_TROP_LONG) {
            depassements++;
            journaliser("WARN", ctx, "LINE_TOO_LONG (%d/%d)", depassements,
                        MAX_DEPASSEMENTS);
            if (repondre(ctx->fd, "ERR 413 LINE_TOO_LONG\n") != 0) {
                cause = "erreur send";
                goto fin;
            }
            if (depassements >= MAX_DEPASSEMENTS) {
                cause = "trop de lignes trop longues";
                goto fin;
            }
            continue;
        }
        if (n == LIGNE_ERREUR) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                repondre(ctx->fd, "ERR 408 TIMEOUT\n");
                cause = "TIMEOUT";
            } else {
                cause = "erreur recv";
            }
            goto fin;
        }
        if (ferme)
            goto fin;

        /* octet nul au milieu de la ligne : la commande serait tronquee */
        if ((size_t)n != strlen(ligne)) {
            if (repondre(ctx->fd, "ERR 400 BAD_ARG\n") != 0) {
                cause = "erreur send";
                goto fin;
            }
            continue;
        }

        action_t a = traiter_commande(ctx, ligne, reponse, sizeof reponse);
        if (envoyer_tout(ctx->fd, reponse, strlen(reponse)) != 0) {
            cause = "erreur send";
            goto fin;
        }
        if (a == ACTION_FERMER) {
            cause = "QUIT";
            goto fin;
        }
    }

    /* point de sortie unique (EX-12) */
fin:
    close(ctx->fd);
    int restants = etat_liberer_place();
    journaliser("INFO", ctx, "DISCONNECT (%s) actifs=%d", cause, restants);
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

    /* EX-09 : envoyer_tout() utilise deja MSG_NOSIGNAL, SIG_IGN en plus
     * au cas ou un autre appel ecrirait sur une socket fermee */
    signal(SIGPIPE, SIG_IGN);

    /* pas de SA_RESTART : accept() est interrompu (EINTR) par Ctrl+C */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = sur_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGINT, &sa, NULL) < 0 || sigaction(SIGTERM, &sa, NULL) < 0) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    if (journal_ouvrir(FICHIER_JOURNAL) != 0)
        return EXIT_FAILURE;
    etat_init((int)max_clients);

    int srv = creer_socket_ecoute((unsigned short)port);
    if (srv < 0) {
        journal_fermer();
        return EXIT_FAILURE;
    }

    journaliser("INFO", NULL, "demarrage port=%ld max_clients=%ld",
                port, max_clients);

    unsigned long prochain_id = 0;

    /* les threads clients bloquent SIGINT/SIGTERM : c'est le thread
     * principal (dans accept) qui recoit le signal */
    sigset_t bloques, ancien;
    sigemptyset(&bloques);
    sigaddset(&bloques, SIGINT);
    sigaddset(&bloques, SIGTERM);

    while (!arret) {
        struct sockaddr_in adr;
        socklen_t lg = sizeof adr;

        int cli = accept(srv, (struct sockaddr *)&adr, &lg);
        if (cli < 0) {
            if (errno != EINTR)
                perror("accept");
            continue;
        }

        contexte_client_t c;
        c.fd = cli;
        c.adr = adr;
        c.id_session = ++prochain_id;

        /* plein : BUSY et fermeture, pas de thread (EX-04) */
        if (!etat_reserver_place()) {
            repondre(cli, "BUSY\n");
            close(cli);
            journaliser("WARN", &c, "BUSY refuse");
            continue;
        }

        contexte_client_t *ctx = malloc(sizeof *ctx);
        if (ctx == NULL) {
            perror("malloc");
            close(cli);
            etat_liberer_place();
            continue;
        }
        *ctx = c;

        pthread_t th;
        pthread_sigmask(SIG_BLOCK, &bloques, &ancien);
        int rc = pthread_create(&th, NULL, gerer_client, ctx);
        pthread_sigmask(SIG_SETMASK, &ancien, NULL);
        if (rc != 0) {
            journaliser("ERROR", &c, "pthread_create (code %d)", rc);
            close(cli);
            free(ctx);
            etat_liberer_place();
            continue;
        }
        pthread_detach(th);
    }

    /* arret propre : plus d'accept, on attend la fin des sessions.
     * Au pire DELAI_INACTIVITE, le timeout ferme les clients muets. */
    close(srv);
    journaliser("INFO", NULL, "arret demande, %d session(s) en cours",
                etat_nb_clients());
    struct timespec ts = { 0, 100000000L };   /* 100 ms */
    for (int i = 0; i < (DELAI_INACTIVITE + 5) * 10 && etat_nb_clients() > 0; i++)
        nanosleep(&ts, NULL);
    journaliser("INFO", NULL, "arret termine, actifs=%d", etat_nb_clients());
    journal_fermer();
    return EXIT_SUCCESS;
}
