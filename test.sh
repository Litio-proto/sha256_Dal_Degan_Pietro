#!/bin/bash

#colori per gli output
Verde='\033[0;32m'
Giallo='\033[1;33m'
Rosso='\033[0;31m'
NonCol='\033[0m'

TestPassato=0
TestFallito=0

stamparesultati(){
    if [$1 -eq 0 ]; then
        echo -e "${Verde} Passato ${NonCol}: $2"
        ((TestPassato++))
    else
        echo -e "${Rosso} Fallito ${NonCol}: $2"
        ((TestFallito++))
    fi
}

echo ""
echo "Pulizia file iniziali:"
make all
if [ $? -ne 0]; then
    echo -e "${Rosso}Errore compilazione${Noncol}"
    exit 1
fi
echo -e "${Verde}Compilazione avvenuta${NonCol}"

#creazione test
echo ""
echo "Contenuto test1"> testfile1.txt
echo "Contenuto test2"> testfile2.txt
dd if=/dev/urandom of=testfile3.txt bs=1024 count=10 2> /dev/null
echo "file:"> testfile3.txt

#avvio server
echo ""
echo "Avvio server"
./server > server.log 2>&1 &
SERVERPID=$!
sleep 2

#verifica server attivo
if ! ps -p $SERVERPID > /dev/null; then
    echo -e "${Rosso}Errore avvio server${NonCol}"
    cat server.log
    exit 1
fi

echo -e "${Verde}Server avviato, PID: $SERVERPID${NonCol}"

#Test 1: richiesta singola

#Test 2:File non esistente

#Test 3:richieste multiple simultanee

#Test 4: Chace hit

#Test 5:Priorità su dimensione file

#Test 6:Verifica Console

#Test 7:Argomenti mancanti nel client

#Test 8: stress test

#termina server

#pulizia file test