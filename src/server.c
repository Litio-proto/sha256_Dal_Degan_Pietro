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

static volatile int serverattivo=1;
static int fifofiledes= -1;

static pthread_mutex_t mutexcoda= PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t condizionecoda= PTHREAD_COND_INITIALIZER;
static pthread_mutex_t prenotamutex= PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t cachemutex= PTHREAD_MUTEX_INITIALIZER;
static pthread_t threadpool[NUM_THREADS];

static richiestacoda *primocoda =NULL;
static strutcache *primacache=NULL;
static richiestathread *prenotatesta = NULL;
static pthread_t threadconsoleid;

void arrestasegnale(int segnale);
void terminaserver();
void inserisciincoda(const char *percorso, const char *fiforisposta,pid_t pidcliente, off_t dimensione);
richiestacoda *eliminadacoda();
richiestathread *cercaprenotazione(const char *percorso);
void eliminaprenotazione(const char *percorso);
int calcolahash(const char *percfifo, char *rishash);
void *threadattivi(void *arg);
void *console(void *arg);
int inviarisposta(const char *fiforisposta, const risposta *risp, const char *errore);
int processionerichieste(const char *percorso, const char *fiforisposta);
void mostracache();
void svuotacache();
strutcache *cercaincache(const char *percorso);
void aggiungiacache(const char *percorso, const char *hash, off_t dimensione);
int filecachemodificato(const char *percorso, time_t tempoincache);
void mostracomandi();
void gestiscisigterm(int sig);


int main(){
    //segnali per la terminazione del collegamento
    signal(SIGINT, arrestasegnale);
    signal(SIGTERM, arrestasegnale);
    signal(SIGUSR1, gestiscisigterm);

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

    if(pthread_create(&threadconsoleid, NULL, console, NULL)!=0){
        printf("errore nella creazioen della console\n");
        return 1;
    }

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

    return 0;
}

void gestiscisigterm(int sig){
    (void)sig;
}


void arrestasegnale(int segnale){
    if(segnale== SIGINT ||segnale == SIGTERM){
        terminaserver();
    }
}

void terminaserver(){
    printf("terminazione del server\n");
    fflush(stdout);
    serverattivo=0;
    pthread_cond_broadcast(&condizionecoda);
    pthread_mutex_lock(&prenotamutex);
    richiestathread *preno = prenotatesta;

    while(preno!= NULL){
        pthread_cond_broadcast(&preno->condizione);
        preno= preno->successivo;
    }

    pthread_mutex_unlock(&prenotamutex);

    if(fifofiledes!= -1){
        close(fifofiledes);
        fifofiledes=-1;
    }

    pthread_kill(threadconsoleid,SIGUSR1);
    close(STDIN_FILENO);
}

void inserisciincoda(const char *percorso, const char *fiforisposta,pid_t pidcliente, off_t dimensione){
    richiestacoda *nuovarichiesta= malloc(sizeof(richiestacoda));
    if(!nuovarichiesta){
        fprintf(stderr, "errore malloc\n");
        return;
    }

    snprintf(nuovarichiesta->percorso,PERCORSO_MASSIMO, "%s", percorso);
    snprintf(nuovarichiesta->fiforisposta,PERCORSO_MASSIMO, "%s", fiforisposta);
    nuovarichiesta->pidcliente=pidcliente;
    nuovarichiesta->dimensione=dimensione;
    nuovarichiesta->successivo=NULL;

    pthread_mutex_lock(&mutexcoda);
    if(!primocoda|| dimensione <primocoda->dimensione){
        nuovarichiesta->successivo=primocoda;
        primocoda= nuovarichiesta;

    }else{
        richiestacoda *attuale=primocoda;
        while(attuale->successivo && attuale->successivo->dimensione <= dimensione){
            attuale = attuale->successivo;
        }

        nuovarichiesta -> successivo= attuale->successivo;
        attuale->successivo=nuovarichiesta;
    }

    pthread_cond_signal(&condizionecoda);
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

richiestathread *cercaprenotazione(const char *percorso){
    pthread_mutex_lock(&prenotamutex);
    richiestathread *attuale= prenotatesta;
    while(attuale!=NULL){
        if(strcmp(attuale->percorso, percorso)==0){
            pthread_mutex_unlock(&prenotamutex);
            return attuale;
        }
        attuale=attuale->successivo;
    }

    richiestathread *ric=malloc(sizeof(richiestathread));

    if(ric==NULL){
        fprintf(stderr, "errore malloc in cercaprenotazione");
        fflush(stderr);
        pthread_mutex_unlock(&prenotamutex);
        return (richiestathread*)-1;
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
    
    while(attuale!=NULL){
        if(strcmp(attuale->percorso,percorso)==0){
            if(precedente!=NULL){
                precedente->successivo=attuale->successivo;
            }else{
                prenotatesta= attuale->successivo;
            }
            pthread_cond_broadcast(&attuale->condizione);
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
    }

    if(ferror(file)){
            perror("errore lettura");
            fclose(file);
            return -1;
        }

    unsigned char hash[SHA256_DIGEST_LENGTH];
    if(SHA256_Final(hash,&ctx)!=1){
        fprintf(stderr, "SHA256 fallimento\n");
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

void *threadattivi(void *arg){
    int id= *((int*)arg);
    free(arg);

    while(serverattivo){
        richiestacoda *richiesta=eliminadacoda();
        if(richiesta==NULL){
            break;
        }
        processionerichieste(richiesta-> percorso, richiesta->fiforisposta);
        free(richiesta);
    }

    return NULL;
}

void *console(void *arg){
    char cmd[256];
    printf("server attivo:\n");
    fflush(stdout);

    while(serverattivo){
        if(fgets(cmd, sizeof(cmd), stdin)){
            cmd[strcspn(cmd,"\n")]=0;

            if(strcmp(cmd,"mostracomandi")==0){
                mostracomandi();
            }else if(strcmp(cmd,"mostracache")==0){
                mostracache();
            }else if(strcmp(cmd,"svuotacache")==0){
                svuotacache();
            }else if(strcmp(cmd,"chiudi")==0){
                terminaserver();
                break;
            }else if(strlen(cmd)>0){
                printf("comando non riconosciuto\n");
            }
        }else{
            if(feof(stdin)){
                printf("EOF rilevato, terminazione console\n");
            }
            if(!serverattivo){
                break;
            }
        }
    }
    printf("console terminata\n");
    fflush(stdout);
    return NULL;
}

int inviarisposta(const char *fiforisposta, const risposta *risp, const char *errore){
    int filedes= open(fiforisposta, O_WRONLY | O_NONBLOCK);
    if(filedes==-1){
        return -1;
    }

    if(errore == NULL){
        printf("%s: hash -> %s\n",risp->percorso,risp->hash);
        fflush(stdout);

        write(filedes, risp, sizeof(risposta));
        close(filedes);
        return 0;
    }else{
        printf("errore\n");
        fflush(stdout);
        write(filedes,errore,strlen(errore));
        close(filedes);
        return -1;
    }
}

int processionerichieste(const char *percorso, const char *fiforisposta){
    risposta messaggio;
    struct stat strut;

    if(stat(percorso, &strut)==-1){
        inviarisposta(fiforisposta,NULL,"file non trovato");
        return -1;
    }

    //controlla cache
    strutcache *incache= cercaincache(percorso);
    if(incache!=NULL){
        printf("cache hit per %s\n",percorso);
        fflush(stdout);
        strcpy(messaggio.hash, incache->hash);
        strcpy(messaggio.percorso, percorso);
        inviarisposta(fiforisposta, &messaggio,NULL);
        return 1;
    }

    richiestathread *prenotazione= cercaprenotazione(percorso);
    if(prenotazione == (richiestathread*)-1){
        inviarisposta(fiforisposta,NULL,"errore interno server");
        return -1;
    }
    if(prenotazione !=NULL){
        pthread_mutex_lock(&prenotamutex);
        pthread_cond_wait(&prenotazione->condizione,&prenotamutex);
        pthread_mutex_unlock(&prenotamutex);
        
        incache= cercaincache(percorso);
        if(incache!=NULL){
            printf("cache hit per %s\n",percorso);
            fflush(stdout);
            strcpy(messaggio.hash, incache->hash);
            strcpy(messaggio.percorso, percorso);
            inviarisposta(fiforisposta, &messaggio,NULL);
            return 1;
        }
        inviarisposta(fiforisposta, NULL,"file non elaborato");
        return -1;
    }

    char hash[65];
    if(calcolahash(percorso,hash)==-1){
        eliminaprenotazione(percorso);
        inviarisposta(fiforisposta,NULL,"errore calcolo hash");
        return -1;
    }

    strcpy(messaggio.hash, hash);
    strcpy(messaggio.percorso, percorso);
    aggiungiacache(percorso,hash,strut.st_size);
    eliminaprenotazione(percorso);
    inviarisposta(fiforisposta,&messaggio,NULL);
    return 1;
}

void mostracache(){
    pthread_mutex_lock(&cachemutex);
    strutcache *attuale=primacache;
    int c=0;

    printf("CACHE:\n");
    
    for(strutcache *attuale=primacache; attuale!=NULL;attuale=attuale->successivo){
        printf("%d. %s->%s  %ld bytes\n", ++c, attuale->percorso, attuale->hash, attuale->dimensione);
    }

    if (c==0){
        printf("CACHE VUOTA\n");
    }else{
        printf("elementi nella cache: %d\n",c);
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
    printf("mostracomandi: visualizza i comandi disponibili\n");
    printf("mostracache: visualizza il contenuto della cache\n");
    printf("svuotacache: pulisce la cache completamente\n");
    printf("chiudi: chiude il server in modo sicuro\n");
    printf("-----------------------------\n\n");
    printf("\n");
    fflush(stdout);
}

