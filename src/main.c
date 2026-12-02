#include "ticket_system.h"

static void afficher_trajets(void) {
    printf("\nTrajets disponibles :\n");
    for (int i = 0; i < NB_TRAJETS; i++) {
        int libres = consulter(i);
        printf("  [%d] %-10s -> %-10s : %2d / %d places libres\n",
               i, base.trajets[i].depart, base.trajets[i].arrivee, libres, NB_PLACES);
    }
}

static void verifier_bilan(void) {
    int places_occupees = 0;
    int doublons = 0;

    printf("\nOccupation par trajet :\n");
    for (int t = 0; t < NB_TRAJETS; t++) {
        int occ_trajet = 0;
        for (int p = 0; p < NB_PLACES; p++) {
            int client = base.trajets[t].places[p];
            if (client != 0) {
                places_occupees++;
                occ_trajet++;
                for (int p2 = p + 1; p2 < NB_PLACES; p2++) {
                    if (base.trajets[t].places[p2] == client) {
                        doublons++;
                    }
                }
            }
        }
        printf("  [%d] %-10s -> %-10s : %2d / %d occupees\n",
               t, base.trajets[t].depart, base.trajets[t].arrivee, occ_trajet, NB_PLACES);
    }

    int solde = base.billets_vendus - base.annulations;
    int total_operations = TOTAL_RESERVATIONS + TOTAL_ANNULATIONS + TOTAL_CONSULTATIONS + TOTAL_ALLER_RETOUR;

    int lignes_journal = 0;
    FILE *f = fopen("journal.log", "r");
    if (f) {
        char ligne[256];
        while (fgets(ligne, sizeof(ligne), f)) {
            lignes_journal++;
        }
        fclose(f);
    }

    printf("\n======================================================\n");
    printf("           BILAN DU SYSTEME DE RESERVATION            \n");
    printf("======================================================\n");
    printf(" - Places en double detectees  : %d\n", doublons);
    printf(" - Billets vendus au total     : %d\n", base.billets_vendus);
    printf(" - Billets annules             : %d\n", base.annulations);
    printf(" - Solde (vendus - annulations): %d\n", solde);
    printf(" - Places occupees en memoire  : %d\n", places_occupees);
    printf(" - Lignes dans journal.log     : %d / %d\n", lignes_journal, total_operations);
    printf("------------------------------------------------------\n");

    if (doublons == 0 && solde == places_occupees && lignes_journal == total_operations) {
        printf("synchronisation valide !\n");
    } else {
        printf("erreur dans le systeme !\n");
    }
    printf("======================================================\n\n");
}

static void mode_interactif(void) {
    base_init(&base);
    journal_init();

    int choix = -1;
    while (choix != 0) {
        printf("\n--- Mode Interactif ---\n");
        printf("1. Lister les trajets\n");
        printf("2. Reserver une place\n");
        printf("3. Annuler une place\n");
        printf("4. Transferer une place\n");
        printf("5. Reserver aller-retour\n");
        printf("6. Afficher passagers d'un trajet\n");
        printf("7. Afficher statistiques globales\n");
        printf("8. Rechercher reservations d'un client\n");
        printf("0. Quitter\n");
        printf("Choix : ");

        if (scanf("%d", &choix) != 1) {
            int c;
            while ((c = getchar()) != '\n' && c != EOF) {}
            choix = -1;
            continue;
        }

        if (choix == 1) {
            afficher_trajets();
        } else if (choix == 2) {
            int trajet, client;
            printf("Trajet ID (0-%d) et Client ID : ", NB_TRAJETS - 1);
            if (scanf("%d %d", &trajet, &client) == 2) {
                int p = reserver(trajet, client);
                if (p >= 0) {
                    printf("Place %d reservee sur trajet %d.\n", p, trajet);
                    journal_ecrire("interactif : client %d a reserve place %d sur trajet %d", client, p, trajet);
                } else {
                    printf("Echec de la reservation.\n");
                }
            }
        } else if (choix == 3) {
            int trajet, client;
            printf("Trajet ID (0-%d) et Client ID : ", NB_TRAJETS - 1);
            if (scanf("%d %d", &trajet, &client) == 2) {
                int p = annuler(trajet, client);
                if (p >= 0) {
                    printf("Place %d annulee sur trajet %d.\n", p, trajet);
                    journal_ecrire("interactif : client %d a annule place %d sur trajet %d", client, p, trajet);
                } else {
                    printf("Reservation introuvable.\n");
                }
            }
        } else if (choix == 4) {
            int src, dst, client;
            printf("Trajet source, destination, et Client ID : ");
            if (scanf("%d %d %d", &src, &dst, &client) == 3) {
                int p = transferer_place(src, dst, client);
                if (p >= 0) {
                    printf("Client %d transfere vers trajet %d (place %d).\n", client, dst, p);
                    journal_ecrire("interactif : client %d transfere de %d vers %d (place %d)", client, src, dst, p);
                } else {
                    printf("Echec du transfert.\n");
                }
            }
        } else if (choix == 5) {
            int t1, t2, client;
            printf("Trajet aller, retour, et Client ID : ");
            if (scanf("%d %d %d", &t1, &t2, &client) == 3) {
                if (reserver_aller_retour(t1, t2, client) == 0) {
                    printf("Aller-retour (%d, %d) reserve.\n", t1, t2);
                    journal_ecrire("interactif : client %d aller-retour (%d, %d)", client, t1, t2);
                } else {
                    printf("Echec de l'aller-retour.\n");
                }
            }
        } else if (choix == 6) {
            int trajet;
            printf("Trajet ID (0-%d) : ", NB_TRAJETS - 1);
            if (scanf("%d", &trajet) == 1) {
                afficher_passagers(trajet);
            }
        } else if (choix == 7) {
            afficher_stats();
        } else if (choix == 8) {
            int client;
            printf("Client ID : ");
            if (scanf("%d", &client) == 1) {
                rechercher_client(client);
            }
        }
    }

    journal_fermer();
    base_detruire(&base);
}

static void executer_simulation(void) {
    printf("Lancement du scenario complet...\n");

    base_init(&base);
    for (int a = 0; a < NB_AGENCES; a++) {
        tampon_init(&tampons[a]);
    }
    journal_init();

    pthread_t receptions[NB_AGENCES];
    int id_agences[NB_AGENCES];
    for (int a = 0; a < NB_AGENCES; a++) {
        id_agences[a] = a + 1;
        pthread_create(&receptions[a], NULL, thread_reception, &id_agences[a]);
    }

    pthread_t guichets[TOTAL_GUICHETS];
    InfoGuichet infos[TOTAL_GUICHETS];
    int idx = 0;
    for (int a = 0; a < NB_AGENCES; a++) {
        for (int g = 0; g < GUICHETS_PAR_AGENCE; g++) {
            infos[idx].agence_id = a + 1;
            infos[idx].guichet_id = g + 1;
            pthread_create(&guichets[idx], NULL, thread_guichet, &infos[idx]);
            idx++;
        }
    }

    for (int a = 0; a < NB_AGENCES; a++) {
        pthread_join(receptions[a], NULL);
    }
    for (int i = 0; i < TOTAL_GUICHETS; i++) {
        pthread_join(guichets[i], NULL);
    }

    journal_fermer();
    verifier_bilan();

    for (int a = 0; a < NB_AGENCES; a++) {
        tampon_detruire(&tampons[a]);
    }
    base_detruire(&base);
}

static void afficher_aide(const char *prog) {
    printf("Usage: %s [options]\n", prog);
    printf("  --no-demos      Ignore les demonstrations (parties 1, 2, 3, 5)\n");
    printf("  --seed <n>      Definit la graine aleatoire (defaut: 42)\n");
    printf("  --interactive   Lance le mode interactif en ligne de commande\n");
    printf("  --help          Affiche cette aide\n");
}

int main(int argc, char **argv) {
    unsigned int seed = 42;
    int run_demos = 1;
    int interactive = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-demos") == 0) {
            run_demos = 0;
        } else if (strcmp(argv[i], "--interactive") == 0) {
            interactive = 1;
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            seed = (unsigned int)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--help") == 0) {
            afficher_aide(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Option inconnue : %s\n", argv[i]);
            afficher_aide(argv[0]);
            return 1;
        }
    }

    srand(seed);

    if (interactive) {
        mode_interactif();
        return 0;
    }

    printf("\n======================================================\n");
    printf("      SYSTEME MULTI-AGENCES (THREADS & SYNCHRO)       \n");
    printf("======================================================\n");

    if (run_demos) {
        partie1_demo();
        partie2_demo();
        partie3_demo();
        partie5_demo();
    }

    executer_simulation();
    return 0;
}
