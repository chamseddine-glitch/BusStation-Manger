#include "ticket_system.h"

BaseDonnees base;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t condition;
    int arrives;
    int total;
} BarriereDemo;

typedef struct {
    int *place;
    int client_id;
    int *reservation;
    BarriereDemo *barriere;
} InfoReservationSansVerrou;

typedef struct {
    int id;
    int nb_iterations;
    int verrou_global;
} InfoReservationTest;

static pthread_mutex_t mutex_global;

static void barriere_demo_attendre(BarriereDemo *b) {
    pthread_mutex_lock(&b->mutex);
    b->arrives++;
    if (b->arrives == b->total) {
        pthread_cond_broadcast(&b->condition);
    } else {
        while (b->arrives < b->total) {
            pthread_cond_wait(&b->condition, &b->mutex);
        }
    }
    pthread_mutex_unlock(&b->mutex);
}

static void *reserver_sans_verrou(void *arg) {
    InfoReservationSansVerrou *info = (InfoReservationSansVerrou *)arg;
    int place_libre = (*info->place == 0);

    barriere_demo_attendre(info->barriere);

    if (place_libre) {
        usleep(300);
        *info->place = info->client_id;
        *info->reservation = 1;
    }

    return NULL;
}

void partie1_demo(void) {
    printf("\nPARTIE 1 : reservations sans synchronisation\n");
    printf("Essai | Reservations reussies | Places occupees | Doubles\n");

    for (int essai = 1; essai <= 5; essai++) {
        int place = 0;
        int reservations[TOTAL_GUICHETS] = {0};
        pthread_t guichets[TOTAL_GUICHETS];
        InfoReservationSansVerrou infos[TOTAL_GUICHETS];
        BarriereDemo barriere;
        pthread_mutex_init(&barriere.mutex, NULL);
        pthread_cond_init(&barriere.condition, NULL);
        barriere.arrives = 0;
        barriere.total = TOTAL_GUICHETS;

        for (int i = 0; i < TOTAL_GUICHETS; i++) {
            infos[i].place = &place;
            infos[i].client_id = (i / GUICHETS_PAR_AGENCE + 1) * 100 + (i % GUICHETS_PAR_AGENCE) + 1;
            infos[i].reservation = &reservations[i];
            infos[i].barriere = &barriere;
            pthread_create(&guichets[i], NULL, reserver_sans_verrou, &infos[i]);
        }

        int reussies = 0;
        for (int i = 0; i < TOTAL_GUICHETS; i++) {
            pthread_join(guichets[i], NULL);
            reussies += reservations[i];
        }

        int occupees = place != 0;
        printf(" %d    | %d                    | %d               | %d\n",
               essai, reussies, occupees, reussies - occupees);

        pthread_mutex_destroy(&barriere.mutex);
        pthread_cond_destroy(&barriere.condition);
    }
}

void base_init(BaseDonnees *b) {
    b->billets_vendus = 0;
    b->annulations = 0;
    pthread_mutex_init(&b->verrou_stats, NULL);

    const char *villes[NB_TRAJETS][2] = {
        {"Alger", "Bejaia"},
        {"Bejaia", "Setif"},
        {"Setif", "Alger"},
        {"Alger", "Oran"},
        {"Oran", "Tlemcen"}
    };

    for (int i = 0; i < NB_TRAJETS; i++) {
        b->trajets[i].id = i;
        b->trajets[i].places_libres = NB_PLACES;
        snprintf(b->trajets[i].depart, sizeof(b->trajets[i].depart), "%s", villes[i][0]);
        snprintf(b->trajets[i].arrivee, sizeof(b->trajets[i].arrivee), "%s", villes[i][1]);
        pthread_mutex_init(&b->trajets[i].verrou, NULL);
        verrou_equitable_init(&b->trajets[i].verrou_equitable);
        for (int p = 0; p < NB_PLACES; p++) {
            b->trajets[i].places[p] = 0;
        }
    }
}

void base_detruire(BaseDonnees *b) {
    pthread_mutex_destroy(&b->verrou_stats);
    for (int i = 0; i < NB_TRAJETS; i++) {
        verrou_equitable_detruire(&b->trajets[i].verrou_equitable);
        pthread_mutex_destroy(&b->trajets[i].verrou);
    }
}

static int reserver_global(int trajet_id, int client_id) {
    if (trajet_id < 0 || trajet_id >= NB_TRAJETS) {
        return -1;
    }

    pthread_mutex_lock(&mutex_global);
    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[trajet_id].places[i] == 0) {
            usleep(3000);
            base.trajets[trajet_id].places[i] = client_id;
            base.trajets[trajet_id].places_libres--;
            base.billets_vendus++;
            pthread_mutex_unlock(&mutex_global);
            return i;
        }
    }
    pthread_mutex_unlock(&mutex_global);
    return -1;
}

static int reserver_par_trajet_test(int trajet_id, int client_id) {
    if (trajet_id < 0 || trajet_id >= NB_TRAJETS) {
        return -1;
    }

    pthread_mutex_lock(&base.trajets[trajet_id].verrou);
    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[trajet_id].places[i] == 0) {
            usleep(3000);
            base.trajets[trajet_id].places[i] = client_id;
            base.trajets[trajet_id].places_libres--;
            pthread_mutex_unlock(&base.trajets[trajet_id].verrou);

            pthread_mutex_lock(&base.verrou_stats);
            base.billets_vendus++;
            pthread_mutex_unlock(&base.verrou_stats);
            return i;
        }
    }
    pthread_mutex_unlock(&base.trajets[trajet_id].verrou);
    return -1;
}

static void *thread_reservations_test(void *arg) {
    InfoReservationTest *info = (InfoReservationTest *)arg;
    for (int i = 0; i < info->nb_iterations; i++) {
        int trajet_id = (info->id + i) % NB_TRAJETS;
        int client_id = (info->id * 100000) + i + 1;
        if (info->verrou_global) {
            reserver_global(trajet_id, client_id);
        } else {
            reserver_par_trajet_test(trajet_id, client_id);
        }
    }
    return NULL;
}

static int lancer_reservations_test(int iterations, int verrou_global) {
    pthread_t guichets[TOTAL_GUICHETS];
    InfoReservationTest infos[TOTAL_GUICHETS];
    int crees = 0;
    int succes = 1;

    for (int i = 0; i < TOTAL_GUICHETS; i++) {
        infos[i].id = i + 1;
        infos[i].nb_iterations = iterations;
        infos[i].verrou_global = verrou_global;
        if (pthread_create(&guichets[i], NULL, thread_reservations_test, &infos[i]) != 0) {
            succes = 0;
            break;
        }
        crees++;
    }

    for (int i = 0; i < crees; i++) {
        if (pthread_join(guichets[i], NULL) != 0) {
            succes = 0;
        }
    }

    return succes;
}

static long long mesurer_reservations_test(int verrou_global) {
    struct timespec debut;
    struct timespec fin;
    base_init(&base);

    clock_gettime(CLOCK_MONOTONIC, &debut);
    int succes = lancer_reservations_test(100, verrou_global);
    clock_gettime(CLOCK_MONOTONIC, &fin);

    base_detruire(&base);
    if (!succes) {
        return -1;
    }

    return ((long long)(fin.tv_sec - debut.tv_sec) * 1000000000LL
            + fin.tv_nsec - debut.tv_nsec) / 1000000;
}

void partie2_demo(void) {
    int executions_valides = 0;
    pthread_mutex_init(&mutex_global, NULL);
    printf("\nPARTIE 2 : verification sur 20 executions successives\n");

    for (int essai = 0; essai < 20; essai++) {
        base_init(&base);
        int succes = lancer_reservations_test(TOTAL_RESERVATIONS / TOTAL_GUICHETS, 0);
        int places_occupees = 0;
        int doublons = 0;

        for (int t = 0; t < NB_TRAJETS; t++) {
            for (int p = 0; p < NB_PLACES; p++) {
                if (base.trajets[t].places[p] != 0) {
                    places_occupees++;
                    for (int p2 = p + 1; p2 < NB_PLACES; p2++) {
                        if (base.trajets[t].places[p2] == base.trajets[t].places[p]) {
                            doublons++;
                        }
                    }
                }
            }
        }

        if (succes && doublons == 0 && places_occupees == base.billets_vendus) {
            executions_valides++;
        }
        base_detruire(&base);
    }

    printf(" - Executions sans surreservation : %d / 20\n", executions_valides);
    printf(" - Temps avec mutex global        : %lld ms\n", mesurer_reservations_test(1));
    printf(" - Temps avec mutex par trajet    : %lld ms\n", mesurer_reservations_test(0));
    pthread_mutex_destroy(&mutex_global);
}

int reserver(int trajet_id, int client_id) {
    if (trajet_id < 0 || trajet_id >= NB_TRAJETS || client_id <= 0) {
        return -1;
    }

    verrou_equitable_ecriture(&base.trajets[trajet_id].verrou_equitable);
    pthread_mutex_lock(&base.trajets[trajet_id].verrou);

    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[trajet_id].places[i] == 0) {
            usleep(300);
            base.trajets[trajet_id].places[i] = client_id;
            base.trajets[trajet_id].places_libres--;
            pthread_mutex_unlock(&base.trajets[trajet_id].verrou);

            pthread_mutex_lock(&base.verrou_stats);
            base.billets_vendus++;
            pthread_mutex_unlock(&base.verrou_stats);

            deverrou_equitable_ecriture(&base.trajets[trajet_id].verrou_equitable);
            return i;
        }
    }

    pthread_mutex_unlock(&base.trajets[trajet_id].verrou);
    deverrou_equitable_ecriture(&base.trajets[trajet_id].verrou_equitable);
    return -1;
}

int annuler(int trajet_id, int client_id) {
    if (trajet_id < 0 || trajet_id >= NB_TRAJETS || client_id <= 0) {
        return -1;
    }

    verrou_equitable_ecriture(&base.trajets[trajet_id].verrou_equitable);
    pthread_mutex_lock(&base.trajets[trajet_id].verrou);

    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[trajet_id].places[i] == client_id) {
            base.trajets[trajet_id].places[i] = 0;
            base.trajets[trajet_id].places_libres++;
            pthread_mutex_unlock(&base.trajets[trajet_id].verrou);

            pthread_mutex_lock(&base.verrou_stats);
            base.annulations++;
            pthread_mutex_unlock(&base.verrou_stats);

            deverrou_equitable_ecriture(&base.trajets[trajet_id].verrou_equitable);
            return i;
        }
    }

    pthread_mutex_unlock(&base.trajets[trajet_id].verrou);
    deverrou_equitable_ecriture(&base.trajets[trajet_id].verrou_equitable);
    return -1;
}

int consulter(int trajet_id) {
    if (trajet_id < 0 || trajet_id >= NB_TRAJETS) {
        return -1;
    }

    verrou_equitable_lecture(&base.trajets[trajet_id].verrou_equitable);
    int libres = base.trajets[trajet_id].places_libres;
    deverrou_equitable_lecture(&base.trajets[trajet_id].verrou_equitable);

    return libres;
}

int transferer_place(int trajet_src, int trajet_dst, int client_id) {
    if (trajet_src == trajet_dst || trajet_src < 0 || trajet_src >= NB_TRAJETS ||
        trajet_dst < 0 || trajet_dst >= NB_TRAJETS || client_id <= 0) {
        return -1;
    }

    /* Global lock ordering prevents circular wait between concurrent transfers. */
    int premier = trajet_src < trajet_dst ? trajet_src : trajet_dst;
    int second = trajet_src < trajet_dst ? trajet_dst : trajet_src;

    verrou_equitable_ecriture(&base.trajets[premier].verrou_equitable);
    verrou_equitable_ecriture(&base.trajets[second].verrou_equitable);
    pthread_mutex_lock(&base.trajets[premier].verrou);
    pthread_mutex_lock(&base.trajets[second].verrou);

    int pos_src = -1;
    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[trajet_src].places[i] == client_id) {
            pos_src = i;
            break;
        }
    }

    int pos_dst = -1;
    if (pos_src != -1) {
        for (int i = 0; i < NB_PLACES; i++) {
            if (base.trajets[trajet_dst].places[i] == 0) {
                pos_dst = i;
                break;
            }
        }
    }

    if (pos_src != -1 && pos_dst != -1) {
        base.trajets[trajet_src].places[pos_src] = 0;
        base.trajets[trajet_src].places_libres++;
        base.trajets[trajet_dst].places[pos_dst] = client_id;
        base.trajets[trajet_dst].places_libres--;
    }

    pthread_mutex_unlock(&base.trajets[second].verrou);
    pthread_mutex_unlock(&base.trajets[premier].verrou);
    deverrou_equitable_ecriture(&base.trajets[second].verrou_equitable);
    deverrou_equitable_ecriture(&base.trajets[premier].verrou_equitable);

    return (pos_src != -1 && pos_dst != -1) ? pos_dst : -1;
}

void afficher_passagers(int trajet_id) {
    if (trajet_id < 0 || trajet_id >= NB_TRAJETS) {
        printf("Trajet invalide.\n");
        return;
    }

    verrou_equitable_lecture(&base.trajets[trajet_id].verrou_equitable);
    printf("\nPassagers trajet [%d] %s -> %s :\n",
           trajet_id, base.trajets[trajet_id].depart, base.trajets[trajet_id].arrivee);
    int count = 0;
    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[trajet_id].places[i] != 0) {
            printf("  Place %2d : Client %d\n", i, base.trajets[trajet_id].places[i]);
            count++;
        }
    }
    if (count == 0) {
        printf("  (aucune reservation)\n");
    }
    deverrou_equitable_lecture(&base.trajets[trajet_id].verrou_equitable);
}

void afficher_stats(void) {
    pthread_mutex_lock(&base.verrou_stats);
    int vendus = base.billets_vendus;
    int annules = base.annulations;
    pthread_mutex_unlock(&base.verrou_stats);

    int solde = vendus - annules;
    int capacite = NB_TRAJETS * NB_PLACES;
    double taux = capacite > 0 ? (100.0 * solde / capacite) : 0.0;

    printf("\nStatistiques globales :\n");
    printf("  Billets vendus : %d\n", vendus);
    printf("  Annulations    : %d\n", annules);
    printf("  Actifs         : %d / %d (%.1f%%)\n", solde, capacite, taux);
}

void rechercher_client(int client_id) {
    if (client_id <= 0) {
        printf("Client ID invalide.\n");
        return;
    }

    int trouve = 0;
    printf("\nReservations du client %d :\n", client_id);
    for (int t = 0; t < NB_TRAJETS; t++) {
        verrou_equitable_lecture(&base.trajets[t].verrou_equitable);
        for (int p = 0; p < NB_PLACES; p++) {
            if (base.trajets[t].places[p] == client_id) {
                printf("  Trajet [%d] %s -> %s : place %d\n",
                       t, base.trajets[t].depart, base.trajets[t].arrivee, p);
                trouve++;
            }
        }
        deverrou_equitable_lecture(&base.trajets[t].verrou_equitable);
    }

    if (trouve == 0) {
        printf("  (aucune reservation trouvee)\n");
    }
}
