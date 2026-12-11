CC     = gcc
CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g -pthread

all: bin/serveur bin/client

bin/serveur: src/serveur.c src/net_util.c src/protocole.c src/etat.c src/journal.c
	$(CC) $(CFLAGS) -o $@ $^

bin/client: src/client.c src/net_util.c
	$(CC) $(CFLAGS) -o $@ $^

# lancer avec : setarch -R ./bin/serveur_tsan (sinon "unexpected memory mapping")
tsan:
	$(CC) $(CFLAGS) -fsanitize=thread -o bin/serveur_tsan src/serveur.c src/net_util.c src/protocole.c src/etat.c src/journal.c
	$(CC) $(CFLAGS) -fsanitize=thread -o bin/client_tsan src/client.c src/net_util.c

clean:
	rm -rf bin/serveur bin/client bin/serveur_tsan bin/client_tsan bin/*.dSYM

.PHONY: all tsan clean
