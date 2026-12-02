#ifndef TICKET_SYSTEM_H
#define TICKET_SYSTEM_H

#include <pthread.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define NB_TRAJETS 5
#define NB_PLACES 40
#define NB_AGENCES 3
#define GUICHETS_PAR_AGENCE 4
#define TOTAL_GUICHETS (NB_AGENCES * GUICHETS_PAR_AGENCE)

#define TAILLE_TAMPON 8
#define TAILLE_LOG 64

#define TOTAL_RESERVATIONS 300
#define TOTAL_ANNULATIONS 50
#define TOTAL_CONSULTATIONS 500
#define TOTAL_ALLER_RETOUR 20

enum {
    REQ_RESERVATION,
    REQ_ANNULATION,
    REQ_CONSULTATION,
    REQ_ALLER_RETOUR,
    REQ_ARRET
};

typedef struct {
    int type;
    int agence_id;
    int guichet_id;
    int client_id;
    int trajet_aller;
    int trajet_retour;
} Requete;

typedef struct {
    Requete file[TAILLE_TAMPON];
    int tete;
    int queue;
    int count;
    pthread_mutex_t mutex;
    pthread_cond_t pas_plein;
    pthread_cond_t pas_vide;
} TamponAgence;

typedef struct {
    char texte[160];
    int est_arret;
} EntreeLog;

typedef struct {
    EntreeLog file[TAILLE_LOG];
    int tete;
    int queue;
    pthread_mutex_t mutex;
    sem_t sem_libres;
    sem_t sem_pleins;
} FileJournal;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t condition;
    unsigned long prochain_ticket;
    unsigned long ticket_service;
    int lecteurs_actifs;
    int redacteur_actif;
} VerrouEquitable;

typedef struct {
    int id;
    char depart[32];
    char arrivee[32];
    int places[NB_PLACES];
    int places_libres;
    pthread_mutex_t verrou;
    VerrouEquitable verrou_equitable;
} Trajet;

typedef struct {
    Trajet trajets[NB_TRAJETS];
    int billets_vendus;
    int annulations;
    pthread_mutex_t verrou_stats;
} BaseDonnees;

typedef struct {
    int agence_id;
    int guichet_id;
} InfoGuichet;

extern BaseDonnees base;
extern TamponAgence tampons[NB_AGENCES];
extern FileJournal journal;
extern pthread_t thread_log;

void tampon_init(TamponAgence *t);
void tampon_deposer(TamponAgence *t, Requete r);
Requete tampon_retirer(TamponAgence *t);
void tampon_detruire(TamponAgence *t);

void journal_init(void);
void journal_ecrire(const char *format, ...);
void journal_fermer(void);

void base_init(BaseDonnees *b);
void base_detruire(BaseDonnees *b);
int reserver(int trajet_id, int client_id);
int annuler(int trajet_id, int client_id);
int consulter(int trajet_id);
int transferer_place(int trajet_src, int trajet_dst, int client_id);
void afficher_passagers(int trajet_id);
void afficher_stats(void);
void rechercher_client(int client_id);

int reserver_aller_retour(int t1, int t2, int client_id);
int reserver_aller_retour_trylock(int t1, int t2, int client_id);

void verrou_equitable_init(VerrouEquitable *v);
void verrou_equitable_detruire(VerrouEquitable *v);
void verrou_equitable_lecture(VerrouEquitable *v);
void verrou_equitable_ecriture(VerrouEquitable *v);
int verrou_equitable_try_ecriture(VerrouEquitable *v);
void deverrou_equitable_lecture(VerrouEquitable *v);
void deverrou_equitable_ecriture(VerrouEquitable *v);

void partie1_demo(void);
void partie2_demo(void);
void partie3_demo(void);
void partie5_demo(void);

void *thread_guichet(void *arg);
void *thread_reception(void *arg);

#endif
