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

#define PERCORSO_MASSIMO 1024

char fifo[PERCORSO_MASSIMO]= {0};

typedef struct richiestamessaggio{
    pid_t pidcliente;
    char percorsofile[PERCORSO_MASSIMO];
    char fiforisposta[PERCORSO_MASSIMO];
} richiestamessaggio;

typedef struct risposta{
    char percorso[PERCORSO_MASSIMO];
    char hash[65];
}risposta;

int controllaNumArgomenti(int argucount, char *arguvec[]);
int esistenzaFile(char *arguvec);
int creaFifoRisposta(char *fifo_ricezione,pid_t pid_personale);
int prepInviaRichiesta(char *fifo_ricezione,char *arguvec,pid_t pid_personale);
void arrestaCliente(char *fifo_ricezione);
void arrestactrl(int com);

int main(int argucount, char  *arguvect[] ){
    //controllo di avere almeno due argomenti di cui primo il nome, altrimenti errore
    if(controllaNumArgomenti(argucount,arguvect)){
        return 1;
    }

    //verificare l'esistenza di un file
    if(esistenzaFile(arguvect[1])){
        return 1;
    }

    //crea fifo di ricezione
    char fifo_ricezione[PERCORSO_MASSIMO];
    pid_t pid_personale= getpid();

    //crea la FIFO risposta
    if(creaFifoRisposta(fifo_ricezione,pid_personale)){
        return 1;
    }

    strncpy(fifo, fifo_ricezione, sizeof(fifo)-1);
    fifo[sizeof(fifo)-1]='\0';
    signal(SIGINT, arrestactrl);
    signal(SIGTERM,arrestactrl);

    //preparazione e invio della richiesta
    if(prepInviaRichiesta(fifo_ricezione,arguvect[1],pid_personale)){
        //arresta client
        return 1;
    }
    

    //attesa e apertura della risposta fifo
    int rispostafifodes =open(fifo_ricezione,O_RDONLY);
    if(rispostafifodes ==-1){
        perror("errore apertura fifo per la risposta");
        unlink(fifo_ricezione);
        return 1;
    }

    int risultato=attesarisposta(rispostafifodes,arguvect[1],26);

    close(rispostafifodes);
    unlink(fifo_ricezione);

    //risultato dell'azione
    if(risultato==1){
        printf("successo");
        return 0;
    }else if(risultato==0){
        printf("richiesta eseguita con errore");
        return 1;
    }else{
        printf("errore con il server");
        return 1;
    }
}

int attesarisposta(int rispostafifodes,char *percorso ,int attesa){
    struct timespec tempoinizio;
    struct timespec tempoattuale;
    struct timeval tempovalore;

    gettimeofday(&tempovalore,NULL);
    tempoinizio.tv_sec=tempovalore.tv_sec;
    tempoinizio.tv_nsec=tempovalore.tv_usec *1000;

    int flags= fcntl(rispostafifodes,F_GETFL,0);
    fcntl(rispostafifodes,F_SETFL, flags|O_NONBLOCK);

    while(1){
        gettimeofday(&tempovalore,NULL);
        tempoattuale.tv_sec= tempovalore.tv_sec;
        tempoattuale.tv_nsec=tempovalore.tv_usec*1000;
        double tempotrascorso= (tempoattuale.tv_sec-tempoinizio.tv_sec)+(tempoattuale.tv_nsec-tempoinizio.tv_nsec)/(1e9);
        
        if(tempotrascorso>= attesa){
            return -1;
        }

        char mem[8192];
        ssize_t bytesletti= read(rispostafifodes,mem,sizeof(mem)-1);

        if(bytesletti>0){
            mem[bytesletti]='\0';
        }

        if(strncmp(mem,"ERRORE:",7)==0){
            printf("errore server");
            return 0;
        }

        if(bytesletti>= sizeof(risposta)){
            risposta *risp =(risposta*) mem;
            if(strcmp(risp->percorso,percorso)== 0){
                return 1;
            }else{
                continue;
            }
        }else if(bytesletti==0){
            return -1;
        }else if(errno== EAGAIN|| errno==EWOULDBLOCK){
            usleep(20000);
            continue;
        }else{
            return -1;
        }
    }
}

int controllaNumArgomenti(int argucount, char *arguvec[]){
    if(argucount!=2){
        fprintf(stderr, "file: %s, percorso file: percorso assente", arguvec[0]);
        return 1;
    }
    return 0;
}

int esistenzaFile(char *arguvec){
    struct stat struttura;
    if(stat(arguvec,&struttura)==-1){
        printf("file non trovato");
        return 1;
    }
    return 0;
}

int creaFifoRisposta(char *fifo_ricezione,pid_t pid_personale){
    snprintf(fifo_ricezione, sizeof(fifo_ricezione),"/tmp/fiforisposta%d",pid_personale);
    if(mkfifo(fifo_ricezione,0666)== -1 && errno !=EEXIST){
        printf("errore nella creazione della fifo");
        return 1;
    }
    return 0;
}

int prepInviaRichiesta(char *fifo_ricezione,char *arguvec,pid_t pid_personale){
    //preparazione del messaggio di richiesta
    richiestamessaggio msg;

    strncpy(msg.fiforisposta,fifo_ricezione, PERCORSO_MASSIMO-1);
    msg.fiforisposta[PERCORSO_MASSIMO-1]='\0';

    strncpy(msg.percorsofile, arguvec, PERCORSO_MASSIMO-1);
    msg.percorsofile[PERCORSO_MASSIMO-1]= '\0';

    msg.pidcliente=pid_personale;

    //invio richiesta
    int richiestafifodes= open("/tmp/fiforichiesta", O_WRONLY);
    if(richiestafifodes == -1){
        perror("errore nell'apertura della richiesta");
        unlink(fifo_ricezione);
        return 1;
    }


    ssize_t bytesscritti= write(richiestafifodes, &msg,sizeof(richiestamessaggio));
    if (bytesscritti== -1){
        perror("errore nella scrittura dei byte");
        close(richiestafifodes);
        unlink(fifo_ricezione);
        return 1;
    }

    printf("richiesta avvenuta con successo con PID:%d, e file: %s", pid_personale, arguvec[1]);
    close(richiestafifodes);
    return 0;
}

void arrestaCliente(char *fifo_ricezione){
    if(fifo_ricezione!= NULL){
        unlink(fifo_ricezione);
    }
    printf("arresto completato");
    exit(1);
}

void arrestactrl(int com){
    (void) com;
    arrestaCliente(fifo);
}