CC     = gcc
CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g -pthread

all: serveur client

serveur: serveur.c net_util.c protocole.c
	$(CC) $(CFLAGS) -o $@ $^

client: client.c net_util.c
	$(CC) $(CFLAGS) -o $@ $^

tsan:
	$(CC) $(CFLAGS) -fsanitize=thread -o serveur_tsan serveur.c net_util.c protocole.c
	$(CC) $(CFLAGS) -fsanitize=thread -o client_tsan client.c net_util.c

clean:
	rm -f serveur client serveur_tsan client_tsan

.PHONY: all tsan clean
