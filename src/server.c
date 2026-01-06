#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <signal.h>
#include <openssl/sha.h>

#define PERCORSO_MASSIMO 1024
#define NUM_THREADS 5

static int serverattivo=1;
static int fifofiledes= -1;

static pthread_mutex_t mutexcoda= PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t condizionecoda= PTHREAD_COND_INITIALIZER;
static pthread_mutex_t prenotamutex= PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t cachemutex= PTHREAD_MUTEX_INITIALIZER;
static pthread_t threadpool[NUM_THREADS];

static richiestathread *primoprenotazioni=NULL;
static richiestacoda *primocoda =NULL;
static strutcache *primacache=NULL;

typedef struct richiestathread{
    char percorso[PERCORSO_MASSIMO];
    pthread_cond_t condizione;
    struct richiestathread *successivo;
}richiestathread;

typedef struct richiestacoda{
    char percorso[PERCORSO_MASSIMO];
    char fiforisposta[PERCORSO_MASSIMO];
    pid_t pidcliente;
    off_t dimensione;
    struct richiestacoda *successivo;
}richiestacoda;

typedef struct richiestamessaggio{
    pid_t pidcliente;
    char percorsofile[PERCORSO_MASSIMO];
    char fiforisposta[PERCORSO_MASSIMO];
} richiestamessaggio;

typedef struct risposta{
    char percorso[PERCORSO_MASSIMO];
    char hash[65];
}risposta;

typedef struct strutcache{
    char percorso[PERCORSO_MASSIMO];
    char hash[65];
    off_t dimensione;
    time_t modifica;
    struct strutcache *successivo;
}strutcache;

int main(){
    //segnali per la terminazione del collegamento
    signal(SIGINT, arrestasegnale);
    signal(SIGTERM, arrestasegnale);

    //comunica l'accensione del server e pulisce lo stdout
    printf("il server è in esecuzione...\n");
    fflush(stdout);

    //crea fifo
    if(mkfifo("/tmp/fiforichiesta",0666)== -1 && errno !=EEXIST){
        printf("errore nella creazione della fifo");
        return 1;
    }

    //inizializza la pool di threads
    for(int i=0;i<NUM_THREADS;i++){
        int *id= malloc(sizeof(int));
        *id=i;
        if(pthread_create(&threadpool[i], NULL, threadattivi,id )!=0){
            printf("errore nella creazione del thread");
            return 1;
        }

    }

    //crea thread console
    pthread_t threadconsoleid;
    pthread_create(&threadconsoleid, NULL, threadattivi, NULL);

    //apertura fifo
    fifofiledes= open("/tmp/fiforichiesta", O_RDONLY| O_NONBLOCK);
    if(fifofiledes == -1){
        perror("Avvenuto un errore nell'apertura della fifo");
        return 1;
    }
    mostracomandi();

    //ciclo del server
    while(serverattivo== 1){
        richiestamessaggio msg;
        ssize_t bytesletti=read(fifofiledes, &msg, sizeof(richiestamessaggio));
        if(bytesletti ==0){
            if(serverattivo==1){
                usleep(100000);
            }
        }else if(bytesletti== -1 && errno == EAGAIN){
            usleep(100000);
        }else if(bytesletti == -1){
            if(serverattivo==1){
                perror("errore lettura fifo");
            }else{
                break;
            }
        }else if(bytesletti== sizeof(richiestamessaggio)){
            struct stat struttura;
            off_t dimensione= (stat(msg.percorsofile,&struttura)== -1) ? 0: struttura.st_size;
            printf("richiesta inviata da %d per il file %s\n",msg.pidcliente, msg.percorsofile);
            fflush(stdout);
            inserisciincoda(msg.percorsofile,msg.fiforisposta,msg.pidcliente,dimensione);
        }
    }

    //terminazione
    pthread_join(threadconsoleid,NULL);

    for(int i=0;i<NUM_THREADS;i++){
        pthread_join(threadpool[i],NULL);
    }
    if(fifofiledes!=-1){
        close(fifofiledes);
    }

    svuotacache();
    unlink("/tmp/fiforichiesta");
    printf("server terminato in modo corretto\n");
    fflush(stdout);
}


void arrestasegnale(int segnale){
    if(segnale== SIGINT ||segnale == SIGTERM){
        terminaserver();
    }
}

void terminaserver(){
    serverattivo=0;
    printf("terminazione del server\n");
    fflush(stdout);
    pthread_cond_broadcast(&condizionecoda);
    if(fifofiledes!= -1){
        close(fifofiledes);
        fifofiledes=-1;
    }

    pthread_mutex_lock(&condizionecoda);
    richiestathread *richiesta = primocoda;
    while(richiesta!= NULL){
        pthread_cond_broadcast(&richiesta->condizione);
        richiesta= richiesta->successivo;
    }

    pthread_mutex_unlock(&condizionecoda);
}

void inserisciincoda(const char *percorso, const char *fiforisposta,pid_t pidcliente, off_t dimensione){
    richiestacoda *nuovarichiesta= malloc(sizeof(richiestacoda));


    snprintf(nuovarichiesta->percorso,PERCORSO_MASSIMO, "%s", percorso);
    snprintf(nuovarichiesta->fiforisposta,PERCORSO_MASSIMO, "%s", fiforisposta);
    nuovarichiesta->pidcliente=pidcliente;
    nuovarichiesta->dimensione=dimensione;
    nuovarichiesta->successivo=NULL;

    pthread_mutex_lock(&mutexcoda);
    if(primocoda==NULL){
        primocoda= nuovarichiesta;
        nuovarichiesta->successivo=NULL;

    }else if(dimensione <=primocoda->dimensione){
        nuovarichiesta->successivo=primocoda;
        primocoda= nuovarichiesta;
    }else{
        richiestacoda *attuale=primocoda;
        while(attuale->successivo !=NULL && attuale->successivo->dimensione <= dimensione){
            attuale = attuale->successivo;
        }

        nuovarichiesta -> successivo= attuale->successivo;
        attuale->successivo=nuovarichiesta;
    }

    pthread_cond_broadcast(&condizionecoda);
    pthread_mutex_unlock(&mutexcoda);
}

richiestacoda *eliminadacoda(){
    pthread_mutex_lock(&mutexcoda);
    while(primocoda == NULL && serverattivo){
        pthread_cond_wait(&condizionecoda, &mutexcoda);
    }

    if(serverattivo == 0){
        pthread_mutex_unlock(&mutexcoda);
        return NULL;
    }
    richiestacoda *richiestatemp= primocoda;

    primocoda= primocoda->successivo;
    pthread_mutex_unlock(&mutexcoda);
    return richiestatemp;
}

static richiestathread *prenotatesta = NULL;
richiestathread *cercaprenotazione(const char *percorso){
    pthread_mutex_lock(&prenotamutex);
    for(richiestathread *preno=prenotatesta; preno!=NULL; preno = preno->successivo ){
        if(strcmp(preno->percorso, percorso)==0){
            pthread_mutex_unlock(&prenotamutex);
            return preno;
        }
    }
    richiestathread *ric=malloc(sizeof(richiestathread));

    if(ric==NULL){
        pthread_mutex_unlock(&prenotamutex);
        return NULL;
    }
    strcpy(ric->percorso, percorso);
    pthread_cond_init(&ric->condizione,NULL);
    ric->successivo=prenotatesta;

    prenotatesta=ric;
    pthread_mutex_unlock(&prenotamutex);
    return NULL;
}

void eliminaprenotazione(const char *percorso){
    pthread_mutex_lock(&prenotamutex);
    richiestathread *attuale=prenotatesta;
    richiestathread *precedente=NULL;
    
    for(richiestathread **preno =&prenotatesta; *preno!=NULL;preno=&((*preno)->successivo)){
        if(strcmp((*preno)->percorso,percorso)==0){
            richiestathread *temp= *preno;
            *preno = temp->successivo;
            pthread_cond_broadcast(&attuale->condizione);
            pthread_cond_destroy(&attuale->condizione);
            free(attuale);
            break;
        }
        precedente=attuale;
        attuale=attuale->successivo;
    }
    pthread_mutex_unlock(&prenotamutex);
}

int calcolahash(const char *percfifo, char *rishash){
    FILE *file = fopen(percfifo,"rb");
    if(file==NULL){
        return -1;
    }

    SHA256_CTX ctx;

    if(SHA256_Init(&ctx)!=1){
        fprintf(stderr, "inizializzazione SHA256 fallita\n");
        fclose(file);
        return -1;
    }
    unsigned char buffer[8192];
    size_t bytesletti;

    while((bytesletti=fread(buffer,1,8192,file))>0){
        if(SHA256_Update(&ctx, buffer, bytesletti)!=1){
            fprintf(stderr, "aggiornamento SHA256 fallito\n");
            fclose(file);
            return -1;
        }
        if(ferror(file)){
            perror("errore lettura");
            fclose(file);
            return -1;
        }
    }

    if(feof(file)==0){
        perror("errore lettura");
        fclose(file);
        return -1;
    }

    fclose(file);
    for (int i=0;i<SHA256_DIGEST_LENGTH;i++){
        sprintf(rishash+(i*2),"%02x",hash[i]);
    }

    rishash[SHA256_DIGEST_LENGTH*2]='\0';
    return 0;
}

void threadattivi(void *arg){
    int id= *((int*)arg);
    free(arg);

    richiestacoda *richiesta;
    while(serverattivo && (richiesta=eliminadacoda())){
        processionerichieste(richiesta-> percorso, richiesta->fiforisposta);
        free(richiesta);
    }

    return NULL;
}

void console(void *arg){
    char cmd[256];
    printf("thread terminato");
    fflush(stdout);

    while(serverattivo){
        fflush(stdout);
        if(fgets(cmd, sizeof(cmd), stdin)){
            cmd[strcspn(cmd,"\n")]=0;

            if(strlen(cmd)==0){
                continue;
            }else if(strcmp(cmd,"mostracache")==0){
                mostracache();
            }else if(strcmp(cmd,"svuotacache")==0){
                svuotacache();
            }else if(strcmp(cmd,"chiudi")==0){
                terminaserver();
                break;
            }else{
                printf("comando non riconosciuto\n");
            }
        }
    }

    return NULL
}

int inviarisposta(const char *fiforisposta, const risposta *risp, const char *errore){
    int fifofiledes= open(fiforisposta, O_WRONLY | O_NONBLOCK);
    if(fifofiledes==-1){
        return -1;
    }

    if(errore == NULL){
        printf("%s: %s\n",risp->percorso,risp->hash);
        fflush(stdout);

        write(fifofiledes, risp, sizeof(risposta));
        close(fifofiledes);
        return 0;
    }else{
        printf("errore\n");
        fflush(stdout);
        write(fifofiledes,errore,strlen(errore)+1);
        close(fifofiledes);
        return -1;
    }
}

int processionerichieste(const char *percorso, const char *fiforisposta){
    risposta messaggio;
    strct stat strut;

    if(stat(percorso, &strt)==-1){
        inviarisposta(fiforisposta,NULL,"file non trovato");
        return -1;
    }

    //controlla cache

    richiestathread *prenotazione= cercaprenotazione(percorso);
    if(prenotazione){
        pthread_mutex_lock(&prenotamutex);
        pthread_cond_wait(&prenotazione->condizione,&prenotamutex);
        pthread_mutex_unlock(&prenotamutex);

    }

    //trova in cache

    inviarisposta(fifofiledes, NULL,"file non elaborato");
    return -1;

    char hash[8192];
    if(calcolahash(percorso,hash)==-1){
        eliminaprenotazione(percorso);
        inviarisposta(fiforisposta,NULL,"errore calcolo hash");
        return -1;
    }

    //aggiornamento cache
    return 1;
}

void mostracache(){
    pthread_mutex_lock(&cachemutex);
    strutcache *attuale=primacache;
    int c=0;

    printf("CACHE:\n");
    
    for(strutcache *attuale=primacache, c=0; attuale!=NULL;attuale=attuale->successivo){
        printf("%d. %s->%s  %ld bytes\n", ++c, attuale->percorso, attuale->hash, attuale->dimensione);
    }

    if (c==0){
        printf("CACHE VUOTA\n");
    }
    printf("-----------------------------\n\n");
    pthread_mutex_unlock(&cachemutex);
    fflush(stdout);
}

void svuotacache(){
    pthread_mutex_lock(&cachemutex);
    for(strutcache *attuale=primacache, *successivo; attuale!=NULL; attuale=successivo){
        successivo=attuale->successivo;
        free(attuale);
    }
    primacache=NULL;
    pthread_mutex_unlock(&cachemutex);
    printf("cache svuotata\n");
    fflush(stdout);
}

strutcache *cercaincache(const char *percorso){
    pthread_mutex_lock(&cachemutex);

    for(strutcache *attuale=primacache, *precedente=NULL; attuale!=NULL; precedente=attuale, attuale=attuale->successivo){
        if(strcmp(attuale->percorso, percorso)==0){
            if(filecachemodificato(percorso, attuale->modifica)){
                if(precedente!=NULL){
                    precedente->successivo=attuale->successivo;
                }else{
                    primacache=attuale->successivo;
                }
                free(attuale);
                break;
            }else{
                pthread_mutex_unlock(&cachemutex);
                return attuale;
            }
        }
    }

    pthread_mutex_unlock(&cachemutex);
    return NULL;
}

void aggiungiacache(const char *percorso, const char *hash, off_t dimensione){
    struct stat informazionifile;
    strutcache *nuovoelemento= malloc(sizeof(strutcache));
    strcpy(nuovoelemento->percorso, percorso);
    strcpy(nuovoelemento->hash,hash);
    nuovoelemento->dimensione=dimensione;
    if(stat(percorso, &informazionifile)==-1){
        nuovoelemento->modifica=time(NULL);
    }else{
        nuovoelemento->modifica=informazionifile.st_mtime;
    }
    pthread_mutex_lock(&cachemutex);
    nuovoelemento->successivo=primacache;
    primacache=nuovoelemento;
    pthread_mutex_unlock(&cachemutex);
}

int filecachemodificato(const char *percorso, time_t tempoincache){
    struct stat informazionifile;
    if(stat(percorso,&informazionifile)==-1){
        return 1;
    }else{
        return informazionifile.st_mtime> tempoincache;
    }
}

void mostracomandi(){
    printf("\n");
    printf("COMANDI:\n");
    printf("mostracache: visualizza il contenuto della cache\n");
    printf("svuotacache: pulisce la cache completamente\n");
    printf("chiudi: chiude il server in modo sicuro\n");
    printf("-----------------------------\n\n");
    printf("\n");
    fflush(stdout);
}

