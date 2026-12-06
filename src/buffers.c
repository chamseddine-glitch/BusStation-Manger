#include "ticket_system.h"

TamponAgence tampons[NB_AGENCES];

void tampon_init(TamponAgence *t) {
    t->tete = 0;
    t->queue = 0;
    t->count = 0;
    pthread_mutex_init(&t->mutex, NULL);
    pthread_cond_init(&t->pas_plein, NULL);
    pthread_cond_init(&t->pas_vide, NULL);
}

void tampon_deposer(TamponAgence *t, Requete r) {
    pthread_mutex_lock(&t->mutex);

    while (t->count == TAILLE_TAMPON) {
        pthread_cond_wait(&t->pas_plein, &t->mutex);
    }

    t->file[t->queue] = r;
    t->queue = (t->queue + 1) % TAILLE_TAMPON;
    t->count++;

    pthread_cond_signal(&t->pas_vide);
    pthread_mutex_unlock(&t->mutex);
}

Requete tampon_retirer(TamponAgence *t) {
    pthread_mutex_lock(&t->mutex);

    while (t->count == 0) {
        pthread_cond_wait(&t->pas_vide, &t->mutex);
    }

    Requete r = t->file[t->tete];
    t->tete = (t->tete + 1) % TAILLE_TAMPON;
    t->count--;

    pthread_cond_signal(&t->pas_plein);
    pthread_mutex_unlock(&t->mutex);

    return r;
}

void tampon_detruire(TamponAgence *t) {
    pthread_mutex_destroy(&t->mutex);
    pthread_cond_destroy(&t->pas_plein);
    pthread_cond_destroy(&t->pas_vide);
}

static void traiter_requete(Requete r) {
    if (r.type == REQ_RESERVATION) {
        int place = reserver(r.trajet_aller, r.client_id);
        if (place >= 0) {
            journal_ecrire("agence %d guichet %d : client %d a reserve la place %d sur trajet %d",
                           r.agence_id, r.guichet_id, r.client_id, place, r.trajet_aller);
        } else {
            journal_ecrire("agence %d guichet %d : echec reservation client %d sur trajet %d (complet)",
                           r.agence_id, r.guichet_id, r.client_id, r.trajet_aller);
        }
    } else if (r.type == REQ_ANNULATION) {
        int place = annuler(r.trajet_aller, r.client_id);
        if (place >= 0) {
            journal_ecrire("agence %d guichet %d : client %d a annule la place %d sur trajet %d",
                           r.agence_id, r.guichet_id, r.client_id, place, r.trajet_aller);
        } else {
            journal_ecrire("agence %d guichet %d : echec annulation client %d sur trajet %d (introuvable)",
                           r.agence_id, r.guichet_id, r.client_id, r.trajet_aller);
        }
    } else if (r.type == REQ_CONSULTATION) {
        int dispo = consulter(r.trajet_aller);
        journal_ecrire("agence %d guichet %d : consultation trajet %d (%d places libres)",
                       r.agence_id, r.guichet_id, r.trajet_aller, dispo);
    } else if (r.type == REQ_ALLER_RETOUR) {
        int res = reserver_aller_retour(r.trajet_aller, r.trajet_retour, r.client_id);
        if (res == 0) {
            journal_ecrire("agence %d guichet %d : client %d a reserve aller-retour (%d, %d)",
                           r.agence_id, r.guichet_id, r.client_id, r.trajet_aller, r.trajet_retour);
        } else {
            journal_ecrire("agence %d guichet %d : echec aller-retour client %d (%d, %d)",
                           r.agence_id, r.guichet_id, r.client_id, r.trajet_aller, r.trajet_retour);
        }
    }
}

void *thread_guichet(void *arg) {
    InfoGuichet *info = (InfoGuichet *)arg;
    TamponAgence *tampon = &tampons[info->agence_id - 1];

    while (1) {
        Requete r = tampon_retirer(tampon);
        if (r.type == REQ_ARRET) {
            break;
        }

        r.guichet_id = info->guichet_id;
        traiter_requete(r);
    }

    return NULL;
}

void *thread_reception(void *arg) {
    int agence_id = *(int *)arg;

    int nb_res = TOTAL_RESERVATIONS / NB_AGENCES;
    int nb_ann = TOTAL_ANNULATIONS / NB_AGENCES;
    int nb_cons = TOTAL_CONSULTATIONS / NB_AGENCES;
    int nb_ar = TOTAL_ALLER_RETOUR / NB_AGENCES;

    if (agence_id == 1) {
        nb_res += TOTAL_RESERVATIONS % NB_AGENCES;
        nb_ann += TOTAL_ANNULATIONS % NB_AGENCES;
        nb_cons += TOTAL_CONSULTATIONS % NB_AGENCES;
        nb_ar += TOTAL_ALLER_RETOUR % NB_AGENCES;
    }

    int total = nb_res + nb_ann + nb_cons + nb_ar;
    int cpmt_res = 0;
    int cpmt_ann = 0;
    int cpmt_cons = 0;

    for (int i = 0; i < total; i++) {
        Requete r;
        r.agence_id = agence_id;
        r.guichet_id = 0;
        r.client_id = (agence_id * 10000) + (i + 1);

        if (cpmt_res < nb_res) {
            r.type = REQ_RESERVATION;
            r.trajet_aller = rand() % NB_TRAJETS;
            r.trajet_retour = -1;
            cpmt_res++;
        } else if (cpmt_ann < nb_ann) {
            r.type = REQ_ANNULATION;
            r.trajet_aller = rand() % NB_TRAJETS;
            r.trajet_retour = -1;
            if (cpmt_res > 0) {
                r.client_id = (agence_id * 10000) + 1 + (rand() % cpmt_res);
            }
            cpmt_ann++;
        } else if (cpmt_cons < nb_cons) {
            r.type = REQ_CONSULTATION;
            r.trajet_aller = rand() % NB_TRAJETS;
            r.trajet_retour = -1;
            cpmt_cons++;
        } else {
            r.type = REQ_ALLER_RETOUR;
            r.trajet_aller = rand() % NB_TRAJETS;
            r.trajet_retour = (r.trajet_aller + 1 + (rand() % (NB_TRAJETS - 1))) % NB_TRAJETS;
        }

        tampon_deposer(&tampons[agence_id - 1], r);
    }

    for (int g = 0; g < GUICHETS_PAR_AGENCE; g++) {
        Requete arret;
        arret.type = REQ_ARRET;
        arret.agence_id = agence_id;
        tampon_deposer(&tampons[agence_id - 1], arret);
    }

    return NULL;
}
