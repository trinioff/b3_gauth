# Gate-Auth

Workshop serveur TCP multithread en C (thème C : contrôle d'accès).

```sh
make                      # bin/serveur et bin/client
./bin/serveur [port] [max_clients]          # 7000 et 4 par défaut
./bin/client 127.0.0.1 7000 [-frag n]
make tsan                 # puis : setarch -R ./bin/serveur_tsan
tests/scenario.sh         # recette T1 à T10 (~2 min 30) -> tests/resultats.txt
tests/mesures.sh          # mesures de capacité -> tests/mesures.txt
```

Le journal est écrit dans `gate-auth.log`, dans le dossier où le serveur est lancé.
Ctrl+C arrête le serveur proprement : il n'accepte plus de clients et attend la fin des sessions.

Comptes de test : alice/4821 et emma/3117 (ADMIN), bruno/1379, chloe/5604 et david/9250 (AGENT).

| Fichier | Contenu |
|---|---|
| `src/serveur.c` | main, socket d'écoute, accept, threads, MAX_CLIENTS, `gerer_client` |
| `src/net_util.c` | `lire_ligne`, `envoyer_tout`, `repondre` |
| `src/protocole.c` | `traiter_commande` : LOGIN, WHOAMI, OPEN, LOGOUT, QUIT |
| `src/etat.c` | nb_clients, comptes et compteurs d'échecs + mutex (ordre des verrous dans `etat.h`) |
| `src/journal.c` | `journaliser` thread-safe, neutralisation des caractères de contrôle |
| `src/client.c` | client interactif et mode fragmenté |
| `RAPPORT.md` | analyse sécurité et note de synthèse |

La session (connecté ou non, user, rôle) est une variable `_Thread_local` dans `protocole.c`.
Le contrat impose un `ctx` const, et comme il y a un thread par client, chaque client a sa propre
session sans mutex.

Fait : J0, J1, J2, J3, J4 (39/39 dans `tests/resultats.txt`), J5 (`RAPPORT.md`).
