#include "protocole.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "etat.h"
#include "journal.h"
#include "net_util.h"

#define MAX_USER 16
#define MIN_PIN  4
#define MAX_PIN  8

/* Le contrat donne un ctx const, mais LOGIN/LOGOUT doivent changer l'etat
 * de la session. Un thread = un client, donc la session est une variable
 * propre au thread (_Thread_local) : jamais partagee, pas de mutex. */
typedef struct {
    int    connecte;
    char   user[MAX_USER + 1];
    role_t role;
} session_t;

static _Thread_local session_t session;

static const char *portes[] = { "HALL", "ATELIER", "SERVEUR" };
#define NB_PORTES (sizeof portes / sizeof portes[0])

/* 1 a MAX_USER caracteres alphanumeriques */
static int user_valide(const char *s)
{
    size_t lg = strlen(s);

    if (lg == 0 || lg > MAX_USER)
        return 0;
    for (size_t i = 0; i < lg; i++)
        if (!isalnum((unsigned char)s[i]))
            return 0;
    return 1;
}

/* MIN_PIN a MAX_PIN chiffres (pas de strtol : "0042" doit rester "0042") */
static int pin_valide(const char *s)
{
    size_t lg = strlen(s);

    if (lg < MIN_PIN || lg > MAX_PIN)
        return 0;
    for (size_t i = 0; i < lg; i++)
        if (!isdigit((unsigned char)s[i]))
            return 0;
    return 1;
}

static int porte_existe(const char *p)
{
    for (size_t i = 0; i < NB_PORTES; i++)
        if (strcmp(portes[i], p) == 0)
            return 1;
    return 0;
}

static void cmd_login(const contexte_client_t *ctx, const char *user,
                      const char *pin, char *reponse, size_t taille)
{
    role_t role = ROLE_AGENT;
    int echecs = 0;

    if (!user_valide(user) || !pin_valide(pin)) {
        snprintf(reponse, taille, "ERR 400 BAD_ARG\n");
        return;
    }

    /* un nouveau LOGIN ferme la session en cours */
    session.connecte = 0;

    switch (etat_authentifier(user, pin, &role, &echecs)) {
    case AUTH_OK:
        session.connecte = 1;
        snprintf(session.user, sizeof session.user, "%s", user);
        session.role = role;
        journaliser("INFO", ctx, "LOGIN OK user=%s role=%s", user,
                    role_nom(role));
        snprintf(reponse, taille, "OK WELCOME %s %s\n", user, role_nom(role));
        break;
    case AUTH_LOCKED:
        journaliser("WARN", ctx, "LOGIN LOCKED user=%s", user);
        snprintf(reponse, taille, "ERR 423 LOCKED\n");
        break;
    default:
        if (echecs >= MAX_ECHECS)
            journaliser("WARN", ctx, "LOGIN DENIED user=%s echecs=%d -> "
                        "compte verrouille %d s", user, echecs, DUREE_VERROU_S);
        else
            journaliser("WARN", ctx, "LOGIN DENIED user=%s echecs=%d",
                        user, echecs);
        snprintf(reponse, taille, "ERR 401 DENIED\n");
        break;
    }
}

static void cmd_open(const contexte_client_t *ctx, const char *porte,
                     char *reponse, size_t taille)
{
    if (!session.connecte) {
        snprintf(reponse, taille, "ERR 403 NOT_AUTH\n");
        return;
    }
    if (!porte_existe(porte)) {
        snprintf(reponse, taille, "ERR 404 UNKNOWN_DOOR\n");
        return;
    }
    if (strcmp(porte, "SERVEUR") == 0 && session.role != ROLE_ADMIN) {
        journaliser("WARN", ctx, "OPEN %s refuse user=%s role=%s", porte,
                    session.user, role_nom(session.role));
        snprintf(reponse, taille, "ERR 403 FORBIDDEN\n");
        return;
    }
    journaliser("INFO", ctx, "OPEN %s user=%s", porte, session.user);
    snprintf(reponse, taille, "OK OPEN %s\n", porte);
}

action_t traiter_commande(const contexte_client_t *ctx,
                          const char *ligne,
                          char *reponse, size_t taille)
{
    char copie[MAX_LIGNE];
    char *svg = NULL;
    char *args[3];
    int nb = 0;

    /* strtok_r modifie la chaine : on travaille sur une copie */
    snprintf(copie, sizeof copie, "%s", ligne);

    char *cmd = strtok_r(copie, " ", &svg);
    if (cmd == NULL) {
        snprintf(reponse, taille, "ERR 400 UNKNOWN_CMD\n");
        return ACTION_CONTINUER;
    }
    char *mot;
    while ((mot = strtok_r(NULL, " ", &svg)) != NULL) {
        if (nb == 3)
            break;
        args[nb++] = mot;
    }

    int attendus;
    if (strcmp(cmd, "LOGIN") == 0)
        attendus = 2;
    else if (strcmp(cmd, "OPEN") == 0)
        attendus = 1;
    else if (strcmp(cmd, "WHOAMI") == 0 || strcmp(cmd, "LOGOUT") == 0 ||
             strcmp(cmd, "QUIT") == 0)
        attendus = 0;
    else {
        /* seulement le 1er mot : "login bruno 1234" ne doit pas mettre
         * le PIN dans le journal */
        journaliser("WARN", ctx, "commande inconnue : %.40s", cmd);
        snprintf(reponse, taille, "ERR 400 UNKNOWN_CMD\n");
        return ACTION_CONTINUER;
    }

    if (nb < attendus) {
        snprintf(reponse, taille, "ERR 400 MISSING_ARG\n");
        return ACTION_CONTINUER;
    }
    if (nb > attendus) {
        snprintf(reponse, taille, "ERR 400 TOO_MANY_ARGS\n");
        return ACTION_CONTINUER;
    }

    if (strcmp(cmd, "LOGIN") == 0) {
        cmd_login(ctx, args[0], args[1], reponse, taille);
    } else if (strcmp(cmd, "OPEN") == 0) {
        cmd_open(ctx, args[0], reponse, taille);
    } else if (strcmp(cmd, "WHOAMI") == 0) {
        if (session.connecte)
            snprintf(reponse, taille, "OK %s %s\n", session.user,
                     role_nom(session.role));
        else
            snprintf(reponse, taille, "ERR 403 NOT_AUTH\n");
    } else if (strcmp(cmd, "LOGOUT") == 0) {
        if (session.connecte)
            journaliser("INFO", ctx, "LOGOUT user=%s", session.user);
        session.connecte = 0;
        snprintf(reponse, taille, "OK BYE_SESSION\n");
    } else {
        snprintf(reponse, taille, "BYE\n");
        return ACTION_FERMER;
    }
    return ACTION_CONTINUER;
}
