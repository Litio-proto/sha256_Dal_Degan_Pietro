#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <pthread.h>

int main(int argucount, char  *arguvect[] ){
    //controllo segnale per stoppare cliente in maniera sicura

    //controllo di avere almeno due argomenti di cui primo il nome, altrimenti errore

    //creazione della risposta fifo

    //invio richiesta

    //apertura della risposta fifo

    //lettura della risposta

    //pulizia e terminazione
}

// ferma il cliente
// void arrestaCliente();

//invia una richiesta alla fifo del server

//leggi risposta dalla fifo del server

//crea un processo peer unico per le risposte fifo