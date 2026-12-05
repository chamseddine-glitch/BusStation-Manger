#include "ticket_system.h"

#include <errno.h>

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t condition;
    int arrives;
    int total;
} BarriereInterblocage;

typedef struct {
    pthread_mutex_t *trajets;
    BarriereInterblocage *barriere;
    int id;
    int blocage_observe;
} InfoInterblocage;

typedef struct {
    int trajet_aller;
    int trajet_retour;
    int client_id;
    int resultat;
} InfoAllerRetourTest;

static void barriere_interblocage_attendre(BarriereInterblocage *b) {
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

static void *thread_interblocage_test(void *arg) {
    InfoInterblocage *info = (InfoInterblocage *)arg;
    int premier = info->id;
    int second = 1 - info->id;

    pthread_mutex_lock(&info->trajets[premier]);
    barriere_interblocage_attendre(info->barriere);
    usleep(300);

    struct timespec limite;
    clock_gettime(CLOCK_REALTIME, &limite);
    limite.tv_nsec += 100000000;
    if (limite.tv_nsec >= 1000000000) {
        limite.tv_sec++;
        limite.tv_nsec -= 1000000000;
    }

    int resultat = pthread_mutex_timedlock(&info->trajets[second], &limite);
    if (resultat == ETIMEDOUT) {
        info->blocage_observe = 1;
    } else if (resultat == 0) {
        pthread_mutex_unlock(&info->trajets[second]);
    }

    barriere_interblocage_attendre(info->barriere);
    pthread_mutex_unlock(&info->trajets[premier]);
    return NULL;
}

int reserver_aller_retour(int t1, int t2, int client_id) {
    if (t1 == t2 || t1 < 0 || t1 >= NB_TRAJETS || t2 < 0 || t2 >= NB_TRAJETS || client_id <= 0) {
        return -1;
    }

    /* Global lock ordering prevents circular wait across concurrent round-trips. */
    int premier = t1 < t2 ? t1 : t2;
    int second = t1 < t2 ? t2 : t1;

    verrou_equitable_ecriture(&base.trajets[premier].verrou_equitable);
    verrou_equitable_ecriture(&base.trajets[second].verrou_equitable);
    pthread_mutex_lock(&base.trajets[premier].verrou);
    pthread_mutex_lock(&base.trajets[second].verrou);

    int p1 = -1;
    int p2 = -1;

    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[t1].places[i] == 0) {
            p1 = i;
            break;
        }
    }

    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[t2].places[i] == 0) {
            p2 = i;
            break;
        }
    }

    int succes = 0;
    if (p1 != -1 && p2 != -1) {
        usleep(300);
        base.trajets[t1].places[p1] = client_id;
        base.trajets[t1].places_libres--;
        base.trajets[t2].places[p2] = client_id;
        base.trajets[t2].places_libres--;
        succes = 1;
    }

    pthread_mutex_unlock(&base.trajets[second].verrou);
    pthread_mutex_unlock(&base.trajets[premier].verrou);
    deverrou_equitable_ecriture(&base.trajets[second].verrou_equitable);
    deverrou_equitable_ecriture(&base.trajets[premier].verrou_equitable);

    if (succes == 1) {
        pthread_mutex_lock(&base.verrou_stats);
        base.billets_vendus += 2;
        pthread_mutex_unlock(&base.verrou_stats);
        return 0;
    }

    return -1;
}

int reserver_aller_retour_trylock(int t1, int t2, int client_id) {
    if (t1 == t2 || t1 < 0 || t1 >= NB_TRAJETS || t2 < 0 || t2 >= NB_TRAJETS || client_id <= 0) {
        return -1;
    }

    while (1) {
        if (!verrou_equitable_try_ecriture(&base.trajets[t1].verrou_equitable)) {
            usleep(300);
            continue;
        }
        if (pthread_mutex_trylock(&base.trajets[t1].verrou) != 0) {
            deverrou_equitable_ecriture(&base.trajets[t1].verrou_equitable);
            usleep(300);
            continue;
        }

        if (!verrou_equitable_try_ecriture(&base.trajets[t2].verrou_equitable)) {
            pthread_mutex_unlock(&base.trajets[t1].verrou);
            deverrou_equitable_ecriture(&base.trajets[t1].verrou_equitable);
            usleep(300);
            continue;
        }
        if (pthread_mutex_trylock(&base.trajets[t2].verrou) != 0) {
            deverrou_equitable_ecriture(&base.trajets[t2].verrou_equitable);
            pthread_mutex_unlock(&base.trajets[t1].verrou);
            deverrou_equitable_ecriture(&base.trajets[t1].verrou_equitable);
            usleep(300);
            continue;
        }
        break;
    }

    int p1 = -1;
    int p2 = -1;

    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[t1].places[i] == 0) {
            p1 = i;
            break;
        }
    }
    for (int i = 0; i < NB_PLACES; i++) {
        if (base.trajets[t2].places[i] == 0) {
            p2 = i;
            break;
        }
    }

    if (p1 != -1 && p2 != -1) {
        usleep(300);
        base.trajets[t1].places[p1] = client_id;
        base.trajets[t1].places_libres--;
        base.trajets[t2].places[p2] = client_id;
        base.trajets[t2].places_libres--;
    }

    pthread_mutex_unlock(&base.trajets[t2].verrou);
    pthread_mutex_unlock(&base.trajets[t1].verrou);
    deverrou_equitable_ecriture(&base.trajets[t2].verrou_equitable);
    deverrou_equitable_ecriture(&base.trajets[t1].verrou_equitable);

    if (p1 != -1 && p2 != -1) {
        pthread_mutex_lock(&base.verrou_stats);
        base.billets_vendus += 2;
        pthread_mutex_unlock(&base.verrou_stats);
        return 0;
    }

    return -1;
}

static void *thread_aller_retour_trylock(void *arg) {
    InfoAllerRetourTest *info = (InfoAllerRetourTest *)arg;
    info->resultat = reserver_aller_retour_trylock(
        info->trajet_aller, info->trajet_retour, info->client_id);
    return NULL;
}

void partie5_demo(void) {
    InfoInterblocage info[2];
    pthread_t guichets[2];
    pthread_mutex_t trajets[2];
    BarriereInterblocage barriere;
    int blocages = 0;

    printf("\nPARTIE 5 : demonstration de l'interblocage et solution trylock\n");
    for (int i = 0; i < 2; i++) {
        pthread_mutex_init(&trajets[i], NULL);
    }
    pthread_mutex_init(&barriere.mutex, NULL);
    pthread_cond_init(&barriere.condition, NULL);
    barriere.arrives = 0;
    barriere.total = 2;

    for (int i = 0; i < 2; i++) {
        info[i].id = i;
        info[i].blocage_observe = 0;
        info[i].trajets = trajets;
        info[i].barriere = &barriere;
        pthread_create(&guichets[i], NULL, thread_interblocage_test, &info[i]);
    }
    for (int i = 0; i < 2; i++) {
        pthread_join(guichets[i], NULL);
        blocages += info[i].blocage_observe;
    }
    printf(" - Verrous inverses : attente circulaire observee (%d guichets)\n", blocages);
    printf(" - Conditions de Coffman : exclusion mutuelle, detention et attente, absence de preemption, attente circulaire\n");
    printf(" - L'ordre global supprime l'attente circulaire; trylock peut provoquer un livelock\n");

    pthread_cond_destroy(&barriere.condition);
    pthread_mutex_destroy(&barriere.mutex);
    for (int i = 0; i < 2; i++) {
        pthread_mutex_destroy(&trajets[i]);
    }

    base_init(&base);
    InfoAllerRetourTest demandes[2] = {
        {0, 1, 90001, -1},
        {1, 0, 90002, -1}
    };
    for (int i = 0; i < 2; i++) {
        pthread_create(&guichets[i], NULL, thread_aller_retour_trylock, &demandes[i]);
    }
    for (int i = 0; i < 2; i++) {
        pthread_join(guichets[i], NULL);
    }
    printf(" - Aller-retour avec trylock/reprise : %s\n",
           demandes[0].resultat == 0 && demandes[1].resultat == 0 ? "2 reservations reussies" : "echec");
    base_detruire(&base);
}
