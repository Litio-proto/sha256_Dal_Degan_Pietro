#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>

#define PERCORSO_MASSIMO 1024

typedef struct richiestamessaggio{
    pid_t pidcliente;
    char percorsofile[PERCORSO_MASSIMO];
    char fiforisposta[PERCORSO_MASSIMO];
} richiestamessaggio;

typedef struct risposta{
    char percorso[PERCORSO_MASSIMO];
    char hash[65];
}risposta;

int main(int argucount, char  *arguvect[] ){
    //controllo segnale per stoppare cliente in maniera sicura

    //controllo di avere almeno due argomenti di cui primo il nome, altrimenti errore
    if(argucount!=2){
        fprintf(stderr, "file: %s, percorso file: percorso assente", arguvect[0]);
        return 1;
    }

    //verificare l'esistenza di un file
    struct stat struttura;
    if(stat(arguvect[1],&struttura)==-1){
        printf("file non trovato");
        return 1;
    }

    //crea fifo di ricezione
    char fifo_ricezione[PERCORSO_MASSIMO];
    pid_t pid_personale= getpid();
    snprintf(fifo_ricezione, sizeof(fifo_ricezione),"/tmp/fiforisposta%d",pid_personale);
    
    //crea la FIFO risposta
    if(mkfifo(fifo_ricezione,0666)== -1 && errno !=EEXIST){
        printf("errore nella creazione della fifo");
        return 1;
    }

    //messaggio di richiesta
    richiestamessaggio msg;

    strncpy(msg.fiforisposta,fifo_ricezione, PERCORSO_MASSIMO-1);
    msg.fiforisposta[PERCORSO_MASSIMO-1]='\0';

    strncpy(msg.percorsofile, arguvect[1], PERCORSO_MASSIMO-1);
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

    printf("richiesta avvenuta con successo con PID:%d, e file: %s", pid_personale, arguvect[1]);
    close(richiestafifodes);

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
    clock_gettime(CLOCK_,&tempoinizio);

    int flags= fcntl(rispostafifodes,F_GETFL,0);
    fcntl(rispostafifodes,F_SETFL, flags|O_NONBLOCK);

    while(1){
        clock_gettime(CLOCK_MONOTONIC,&tempoattuale);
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



// ferma il cliente
// void arrestaCliente();