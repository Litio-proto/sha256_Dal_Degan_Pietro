#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <pthread.h>

#define PERCORSO_MASSIMO 1024

typedef struct richiestamessaggio{
    pid_t pidcliente;
    char percorsofile[PERCORSO_MASSIMO];
    char fiforisposta[PERCORSO_MASSIMO];
} richiestamessaggio;

int main(int argucount, char  *arguvect[] ){
    //controllo segnale per stoppare cliente in maniera sicura

    //controllo di avere almeno due argomenti di cui primo il nome, altrimenti errore
    if(argucount!=2){
        fprintf(stderr, "file: %s, percorso file: percorso assente", arguvect[0]);
        return 1;
    }

    //verificare l'esistenza di un file
    struct stat struttura;
    if(stat(arguvect[1],&struttura)==0){
        printf("file esistente");
        return 0;
    }else if (stat(arguvect[1],&struttura)==-1){
        perror("file non trovato");
        return 1;
    }

    //crea fifo di ricezione
    char fifo_ricezione[PERCORSO_MASSIMO];
    pid_t pid_personale= getpid();
    snprintf(fifo_ricezione, sizeof(fifo_ricezione),"/tmp/fiforisposta%d",pid_personale);
    
    //creazione della risposta fifo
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

    //inserire attesa

    close(rispostafifodes);
    unlink(fifo_ricezione);

    //risultato dell'azione
    if(risultato==1){

    }else if(result==0){

    }else{

    }
}



// ferma il cliente
// void arrestaCliente();