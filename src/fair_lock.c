#include "ticket_system.h"

typedef struct {
    pthread_mutex_t mutex_lecteurs;
    sem_t ressource;
    int nb_lecteurs;
} VerrouPriorite;

typedef struct {
    int mode;
    VerrouPriorite priorite;
    VerrouEquitable equitable;
    pthread_rwlock_t rwlock;
    int valeur;
} VerrouComparaison;

typedef struct {
    VerrouComparaison *verrou;
    int est_lecteur;
    int nb_iterations;
    long long attente_us;
} InfoLecteurRedacteur;

static void verrou_priorite_init(VerrouPriorite *v) {
    pthread_mutex_init(&v->mutex_lecteurs, NULL);
    sem_init(&v->ressource, 0, 1);
    v->nb_lecteurs = 0;
}

static void verrou_priorite_detruire(VerrouPriorite *v) {
    pthread_mutex_destroy(&v->mutex_lecteurs);
    sem_destroy(&v->ressource);
}

static void verrou_priorite_lecture(VerrouPriorite *v) {
    pthread_mutex_lock(&v->mutex_lecteurs);
    v->nb_lecteurs++;
    if (v->nb_lecteurs == 1) {
        sem_wait(&v->ressource);
    }
    pthread_mutex_unlock(&v->mutex_lecteurs);
}

static void deverrou_priorite_lecture(VerrouPriorite *v) {
    pthread_mutex_lock(&v->mutex_lecteurs);
    v->nb_lecteurs--;
    if (v->nb_lecteurs == 0) {
        sem_post(&v->ressource);
    }
    pthread_mutex_unlock(&v->mutex_lecteurs);
}

static void verrou_priorite_ecriture(VerrouPriorite *v) {
    sem_wait(&v->ressource);
}

static void deverrou_priorite_ecriture(VerrouPriorite *v) {
    sem_post(&v->ressource);
}

void verrou_equitable_init(VerrouEquitable *v) {
    pthread_mutex_init(&v->mutex, NULL);
    pthread_cond_init(&v->condition, NULL);
    v->prochain_ticket = 0;
    v->ticket_service = 0;
    v->lecteurs_actifs = 0;
    v->redacteur_actif = 0;
}

void verrou_equitable_detruire(VerrouEquitable *v) {
    pthread_mutex_destroy(&v->mutex);
    pthread_cond_destroy(&v->condition);
}

void verrou_equitable_lecture(VerrouEquitable *v) {
    pthread_mutex_lock(&v->mutex);
    unsigned long ticket = v->prochain_ticket++;
    while (ticket != v->ticket_service || v->redacteur_actif) {
        pthread_cond_wait(&v->condition, &v->mutex);
    }
    v->ticket_service++;
    v->lecteurs_actifs++;
    pthread_cond_broadcast(&v->condition);
    pthread_mutex_unlock(&v->mutex);
}

void deverrou_equitable_lecture(VerrouEquitable *v) {
    pthread_mutex_lock(&v->mutex);
    v->lecteurs_actifs--;
    pthread_cond_broadcast(&v->condition);
    pthread_mutex_unlock(&v->mutex);
}

void verrou_equitable_ecriture(VerrouEquitable *v) {
    pthread_mutex_lock(&v->mutex);
    unsigned long ticket = v->prochain_ticket++;
    while (ticket != v->ticket_service || v->redacteur_actif || v->lecteurs_actifs > 0) {
        pthread_cond_wait(&v->condition, &v->mutex);
    }
    v->ticket_service++;
    v->redacteur_actif = 1;
    pthread_mutex_unlock(&v->mutex);
}

int verrou_equitable_try_ecriture(VerrouEquitable *v) {
    if (pthread_mutex_trylock(&v->mutex) != 0) {
        return 0;
    }

    if (v->prochain_ticket != v->ticket_service || v->redacteur_actif || v->lecteurs_actifs > 0) {
        pthread_mutex_unlock(&v->mutex);
        return 0;
    }

    v->prochain_ticket++;
    v->ticket_service++;
    v->redacteur_actif = 1;
    pthread_mutex_unlock(&v->mutex);
    return 1;
}

void deverrou_equitable_ecriture(VerrouEquitable *v) {
    pthread_mutex_lock(&v->mutex);
    v->redacteur_actif = 0;
    pthread_cond_broadcast(&v->condition);
    pthread_mutex_unlock(&v->mutex);
}

static void verrou_comparaison_lecture(VerrouComparaison *v) {
    if (v->mode == 0) {
        verrou_priorite_lecture(&v->priorite);
    } else if (v->mode == 1) {
        verrou_equitable_lecture(&v->equitable);
    } else {
        pthread_rwlock_rdlock(&v->rwlock);
    }
}

static void deverrou_comparaison_lecture(VerrouComparaison *v) {
    if (v->mode == 0) {
        deverrou_priorite_lecture(&v->priorite);
    } else if (v->mode == 1) {
        deverrou_equitable_lecture(&v->equitable);
    } else {
        pthread_rwlock_unlock(&v->rwlock);
    }
}

static void verrou_comparaison_ecriture(VerrouComparaison *v) {
    if (v->mode == 0) {
        verrou_priorite_ecriture(&v->priorite);
    } else if (v->mode == 1) {
        verrou_equitable_ecriture(&v->equitable);
    } else {
        pthread_rwlock_wrlock(&v->rwlock);
    }
}

static void deverrou_comparaison_ecriture(VerrouComparaison *v) {
    if (v->mode == 0) {
        deverrou_priorite_ecriture(&v->priorite);
    } else if (v->mode == 1) {
        deverrou_equitable_ecriture(&v->equitable);
    } else {
        pthread_rwlock_unlock(&v->rwlock);
    }
}

static long long temps_microsecondes(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void *thread_lecteur_redacteur_test(void *arg) {
    InfoLecteurRedacteur *info = (InfoLecteurRedacteur *)arg;

    for (int i = 0; i < info->nb_iterations; i++) {
        if (info->est_lecteur) {
            verrou_comparaison_lecture(info->verrou);
            int valeur = info->verrou->valeur;
            (void)valeur;
            usleep(100);
            deverrou_comparaison_lecture(info->verrou);
        } else {
            long long debut = temps_microsecondes();
            verrou_comparaison_ecriture(info->verrou);
            info->attente_us += temps_microsecondes() - debut;
            info->verrou->valeur++;
            usleep(100);
            deverrou_comparaison_ecriture(info->verrou);
        }
    }

    return NULL;
}

static long long tester_verrou_lecteurs_redacteurs(int mode) {
    VerrouComparaison verrou;
    pthread_t lecteurs[6];
    pthread_t redacteurs[2];
    InfoLecteurRedacteur infos_lecteurs[6];
    InfoLecteurRedacteur infos_redacteurs[2];

    verrou.mode = mode;
    verrou.valeur = 0;
    if (mode == 0) {
        verrou_priorite_init(&verrou.priorite);
    } else if (mode == 1) {
        verrou_equitable_init(&verrou.equitable);
    } else {
        pthread_rwlock_init(&verrou.rwlock, NULL);
    }

    for (int i = 0; i < 6; i++) {
        infos_lecteurs[i].verrou = &verrou;
        infos_lecteurs[i].est_lecteur = 1;
        infos_lecteurs[i].nb_iterations = 500;
        infos_lecteurs[i].attente_us = 0;
        pthread_create(&lecteurs[i], NULL, thread_lecteur_redacteur_test, &infos_lecteurs[i]);
    }

    for (int i = 0; i < 2; i++) {
        infos_redacteurs[i].verrou = &verrou;
        infos_redacteurs[i].est_lecteur = 0;
        infos_redacteurs[i].nb_iterations = 50;
        infos_redacteurs[i].attente_us = 0;
        pthread_create(&redacteurs[i], NULL, thread_lecteur_redacteur_test, &infos_redacteurs[i]);
    }

    for (int i = 0; i < 6; i++) {
        pthread_join(lecteurs[i], NULL);
    }
    for (int i = 0; i < 2; i++) {
        pthread_join(redacteurs[i], NULL);
    }

    long long attente_totale = infos_redacteurs[0].attente_us + infos_redacteurs[1].attente_us;
    if (mode == 0) {
        verrou_priorite_detruire(&verrou.priorite);
    } else if (mode == 1) {
        verrou_equitable_detruire(&verrou.equitable);
    } else {
        pthread_rwlock_destroy(&verrou.rwlock);
    }

    return attente_totale / 100;
}

void partie3_demo(void) {
    printf("\nPARTIE 3 : attente moyenne des reservations sous charge de consultations\n");
    printf(" - Priorite lecteurs  : %lld us\n", tester_verrou_lecteurs_redacteurs(0));
    printf(" - Variante equitable : %lld us\n", tester_verrou_lecteurs_redacteurs(1));
    printf(" - pthread_rwlock_t   : %lld us\n", tester_verrou_lecteurs_redacteurs(2));
}
