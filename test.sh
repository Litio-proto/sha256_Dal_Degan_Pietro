#!/bin/bash

#colori per gli output
Verde='\033[0;32m'
Giallo='\033[1;33m'
Rosso='\033[0;31m'
NonCol='\033[0m'

TestPassato=0
TestFallito=0

stamparesultati(){
    if [ $1 -eq 0 ]; then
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
if [ $? -ne 0 ]; then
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

rm .f serverinput 2>/dev/null
mkfifo serverinput

#avvio server
echo ""
echo "Avvio server"
tail -f serverinput | ./server > server.log 2>&1 &
SERVERPID=$!
sleep 2

#verifica server attivo
if ! ps -p $SERVERPID > /dev/null; then
    echo -e "${Rosso}Errore avvio server${NonCol}"
    cat server.log
    rm -f serverinput
    exit 1
fi

echo -e "${Verde}Server avviato, PID: $SERVERPID${NonCol}"

#Test 1: richiesta singola
echo ""
echo "Test 1:"
./client testfile1.txt >test1.log 2>&1 &
CLIENTPID=$!
sleep 3
wait $CLIENTPID
EXITCODE=$?
if [ $EXITCODE -eq 0 ] && grep -q "successo" test1.log; then
    stamparesultati 0 "file esistente"
else
    stamparesultati 1 "file esistente"
    cat test1.log
fi

#Test 2:File non esistente
echo ""
echo "Test 2:"
./client fileinesistente.txt > test2.log 2>&1 &
CLIENTPID=$!
sleep 3
wait $CLIENTPID
EXITCODE=$?
if [ $EXITCODE -ne 0 ] && grep -q "file non trovato" test2.log; then
    stamparesultati 0 "file non esistente"
else
    stamparesultati 1 "file non esistente"
    cat test2.log
fi

#Test 3:richieste multiple simultanee
echo ""
echo "Test 3:"
./client testfile1.txt >test3a.log 2>&1 & PID1=$!
./client testfile2.txt >test3b.log 2>&1 & PID2=$!
./client testfile3.txt >test3c.log 2>&1 & PID3=$!
sleep 5
wait $PID1; EXIT1=$?
wait $PID2; EXIT2=$?
wait $PID3; EXIT3=$?

if [ $EXIT1 -eq 0 ] && [ $EXIT2 -eq 0 ] && [ $EXIT3 -eq 0 ]; then
    stamparesultati 0 "richieste multiple"
else
    stamparesultati 1 "richieste multiple"
    echo "EXIT: $EXIT1, $EXIT2, $EXIT2"
fi

#Test 4: Chace hit
echo ""
echo "Test 4:"
./client testfile4.txt > test4a.log 2>&1
sleep 2
./client testfile4.txt > test4b.log 2>&1
EXITCODE=$?

if grep -q "cache hit" server.log; then
    stamparesultati 0 "cache hit"
else
    stamparesultati 1 "cache hit"
fi

#Test 5:Verifica Console
echo ""
echo "Test 5:"
CACHEPRIMA=$(grep -c "CACHE" server.log 2>/dev/null)
if [ -z "$CACHEPRIMA" ];then
    CACHEPRIMA=0
fi
echo "mostracache" >> serverinput
sleep 3
CACHEDOPO=$(grep -c "CACHE" server.log 2>/dev/null)
if [ -z "$CACHEDOPO" ]; then
    CACHEDOPO=0
fi


if [ "$CACHEDOPO" -gt "$CACHEPRIMA" ]; then
    stamparesultati 0 "comando mostracache"
else
    stamparesultati 1 "comando mostracache"
    echo "debug: prima=$CACHEPRIMA dopo=$CACHEDOPO"
fi

#Test 6:Argomenti mancanti nel client
echo ""
echo "Test 6:"
./client > test6.log 2>&1
EXITCODE=$?

if [ $EXITCODE -ne 0 ] && grep -q "percorso assente" test6.log; then
    stamparesultati 0 "argomenti mancanti"
else
    stamparesultati 1 "argomenti mancanti"
    cat test6.log
fi

#termina server
echo ""
echo "Termina server"
echo "chiudi" >> serverinput
sleep 2
if ! ps -p $SERVERPID > /dev/null 2>&1; then
    stamparesultati 0 "terminazione server"
else
    kill -SIGTERM $SERVERPID 2>/dev/null
    sleep 1
    if ! ps -p $SERVERPID > /dev/null 2>&1; then
        stamparesultati 0 "terminazione server"
    else
        stamparesultati 1 "terminazione server"
    fi
fi

#pulizia file test
echo ""
echo "Pulizia file di test"
make clean > /dev/null 2>&1
rm -f testfile*.txt test*.log stress*.log stressfile*.txt piccolofile.txt grandefile.txt
rm -f /tmp/fiforichiesta /tmp/fiforisposta*
rm -f serverinput

echo "Fine test"
exit $TestFallito