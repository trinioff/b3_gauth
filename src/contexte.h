#ifndef CONTEXTE_H
#define CONTEXTE_H

#include <netinet/in.h>

#define SERVICE "GATE-AUTH"

typedef struct {
    int                fd;
    struct sockaddr_in adr;
    unsigned long      id_session;
} contexte_client_t;

#endif /* CONTEXTE_H */
