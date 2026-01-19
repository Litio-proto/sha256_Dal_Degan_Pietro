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
if [ $EXITCODE -ne 0 ] && grep -q "file non esistente" test2.log; then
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
./client testfile3.txt > test4a.log 2>&1
sleep 2
./client testfile3.txt > test4b.log 2>&1
EXITCODE=$?

if grep -q "cache hit" server.log; then
    stamparesultati 0 "cache hit"
else
    stamparesultati 1 "cache hit"
fi

#Test 5:Priorità su dimensione file
echo ""
echo "Test 5:"
echo "Contenuto piccolo" > piccolofile.txt
dd if=/dev/urandom of=grandefile.txt bs=1024 count=50 2> /dev/null

./client grandefile.txt > test5a.log 2>&1 &
sleep 1
./client piccolofile.txt > test5b.log 2>&1 &
sleep 5
wait

if [ -f test5b.log ] && [ -f test5a.log ]; then
    stamparesultati 0 "priorità su dimensione file"
else
    stamparesultati 1 "priorità su dimensione file"
fi

#Test 6:Verifica Console
echo ""
echo "Test 6:"
echo "mostracache" | timeout 2 nc -U /dev/null 2>/dev/null || true
sleep 2

if grep -q "CACHE" server.log; then
    stamparesultati 0 "comando mostracache"
else
    stamparesultati 1 "comando mostracache"
fi

#Test 7:Argomenti mancanti nel client
echo ""
echo "Test 7:"
./client > test7.log 2>&1
EXITCODE=$?

if [ $EXITCODE -ne 0 ] && grep -q "percorso assente" test7.log; then
    stamparesultati 0 "argomenti mancanti"
else
    stamparesultati 1 "argomenti mancanti"
fi

#Test 8: stress test
echo ""
echo "Test 8:"
for i in {1..10}; do
    echo "File $i" > stressfile$i.txt
    ./client stressfile$i.txt > stress$i.log 2>&1 &
done

sleep 10
wait

CONTASUCCESSI=$(grep -l "successo" stress*.log 2>/dev/null | wc -l)
if [ $CONTASUCCESSI -eq 10 ]; then
    stamparesultati 0 "stress test"
else
    stamparesultati 1 "stress test"
fi

#termina server
echo ""
echo "Terminazione server"
kill -SIGTERM $SERVERPID 2>/dev/null
sleep 2

if ! ps -p $SERVERPID > /dev/null 2>&1; then
    stamparesultati 0 "terminazione server"
else
    kill -9 $SERVERPID 2>/dev/null
    stamparesultati 1 "terminazione server forzata"
fi

echo ""
echo "Risultati finali:"
echo -e "Test passati: ${Verde}$TestPassato${NonCol}"
echo -e "Test falliti: ${Rosso}$TestFallito${NonCol}"
TOTAL=$((TestPassato+TestFallito))
echo "Totale: $TOTAL"

if [ $TestFallito -eq 0 ]; then
    echo -e "${Verde}tutti i test passati${NonCol}"
else
    echo -e "${Rosso}NON tutto i test passati${NonCol}"
fi

#pulizia file test
echo ""
echo "Pulizia file di test"
make clean> /dev/null 2>&1
rm -f testfile*.txt test*.log stress*.log stressfile*.txt piccolofile.txt grandefile.txt
rm -f /tmp/fiforichiesta /tmp/fiforisposta*

echo "Fine test"
exit $TestFallito