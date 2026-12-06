#include "ticket_system.h"

FileJournal journal;
pthread_t thread_log;

static void *routine_journal(void *arg) {
    (void)arg;
    FILE *fichier = fopen("journal.log", "w");
    if (!fichier) {
        return NULL;
    }

    while (1) {
        sem_wait(&journal.sem_pleins);

        EntreeLog msg = journal.file[journal.tete];
        journal.tete = (journal.tete + 1) % TAILLE_LOG;

        sem_post(&journal.sem_libres);

        if (msg.est_arret == 1) {
            break;
        }

        time_t t = time(NULL);
        struct tm *info = localtime(&t);
        char date[32];
        strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", info);

        fprintf(fichier, "[%s] %s\n", date, msg.texte);
        fflush(fichier);
    }

    fclose(fichier);
    return NULL;
}

void journal_init(void) {
    journal.tete = 0;
    journal.queue = 0;
    pthread_mutex_init(&journal.mutex, NULL);
    sem_init(&journal.sem_libres, 0, TAILLE_LOG);
    sem_init(&journal.sem_pleins, 0, 0);
    pthread_create(&thread_log, NULL, routine_journal, NULL);
}

void journal_ecrire(const char *format, ...) {
    va_list args;
    char buffer[160];

    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    sem_wait(&journal.sem_libres);

    pthread_mutex_lock(&journal.mutex);
    snprintf(journal.file[journal.queue].texte,
             sizeof(journal.file[journal.queue].texte), "%s", buffer);
    journal.file[journal.queue].est_arret = 0;
    journal.queue = (journal.queue + 1) % TAILLE_LOG;
    pthread_mutex_unlock(&journal.mutex);

    sem_post(&journal.sem_pleins);
}

void journal_fermer(void) {
    sem_wait(&journal.sem_libres);

    pthread_mutex_lock(&journal.mutex);
    journal.file[journal.queue].est_arret = 1;
    journal.queue = (journal.queue + 1) % TAILLE_LOG;
    pthread_mutex_unlock(&journal.mutex);

    sem_post(&journal.sem_pleins);
    pthread_join(thread_log, NULL);

    pthread_mutex_destroy(&journal.mutex);
    sem_destroy(&journal.sem_libres);
    sem_destroy(&journal.sem_pleins);
}
