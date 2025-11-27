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
static pthread_mutex_t condizionecoda= PTHREAD_MUTEX_INITIALIZER;
static richiestathread *primocoda=NULL;

typedef struct richiestathread{
    char percorso[PERCORSO_MASSIMO];
    pthread_cond_t condizione;
    struct richiestathread *successivo;
}richiestathread;
typedef struct richiestamessaggio{
    pid_t pidcliente;
    char percorsofile[PERCORSO_MASSIMO];
    char fiforisposta[PERCORSO_MASSIMO];
} richiestamessaggio;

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
        if(pthread_create(&poolthread[i], NULL, threadattivi,id )!=0){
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
    listacomandi();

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
        pthread_join(poolthread[i],NULL);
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