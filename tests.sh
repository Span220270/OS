#!/bin/bash
#
# tests.sh - αυτόματες δοκιμές της εργασίας.
#
# Χρήση:  ./tests.sh        (ή: make test)
#
# Κάθε δοκιμή ξεκινά start, proc 1, proc 2 στο παρασκήνιο. Οι proc παίρνουν
# την "πληκτρολόγηση" από ονομασμένους σωλήνες (FIFO), ώστε το script να
# γράφει γραμμές σε αυτούς σαν να ήταν ο χρήστης. Στο τέλος ελέγχει την
# έξοδο κάθε προγράμματος και ότι δεν έμειναν διεργασίες ή κοινή μνήμη.

cd "$(dirname "$0")" || exit 1
make -s || exit 1

TMP=$(mktemp -d)
SHM=/dev/shm/k22_cw1
PASS=0
FAIL=0
START_PID= P1_PID= P2_PID=

cleanup_all() {
    kill -9 $START_PID $P1_PID $P2_PID 2>/dev/null
    pkill -9 -P "${START_PID:-0}" 2>/dev/null
    exec 3>&- 4>&- 2>/dev/null
    rm -f "$SHM"
}
trap 'cleanup_all; rm -rf "$TMP"' EXIT

check() {               # check "περιγραφή" εντολή...
    local what=$1; shift
    if "$@"; then
        echo "  [PASS] $what"; PASS=$((PASS + 1))
    else
        echo "  [FAIL] $what"; FAIL=$((FAIL + 1))
    fi
}

has() { grep -q -- "$2" "$TMP/$1.out"; }        # has <αρχείο> <κείμενο>
count() { grep -c -- "$2" "$TMP/$1.out"; }      # count <αρχείο> <κείμενο>

# setup <p> <n> <ποιοι proc: "1 2", "1", ...>
setup() {
    rm -f "$SHM" "$TMP"/*
    mkfifo "$TMP/in1" "$TMP/in2"
    ./start -p "$1" -n "$2" > "$TMP/s.out" 2>&1 &
    START_PID=$!
    sleep 0.3
    P1_PID= P2_PID=
    for id in $3; do
        ./proc "$id" < "$TMP/in$id" > "$TMP/p$id.out" 2>&1 &
        eval "P${id}_PID=\$!"
    done
    # <> (ανάγνωση+εγγραφή): δεν περιμένει αναγνώστη, ώστε να μην κολλάει
    # όταν κάποιος proc δεν έχει ξεκινήσει (δοκιμή 6).
    exec 3<>"$TMP/in1" 4<>"$TMP/in2"
    sleep 0.3
}

say1() { echo "$1" >&3; sleep 0.2; }            # ο χρήστης του P1 γράφει
say2() { echo "$1" >&4; sleep 0.2; }            # ο χρήστης του P2 γράφει

# finish: περιμένει (έως 5s) να τελειώσει ο start, μετά ελέγχει καθαριότητα
finish() {
    exec 3>&- 4>&-
    for _ in $(seq 50); do
        kill -0 "$START_PID" 2>/dev/null || break
        sleep 0.1
    done
    sleep 0.3
    check "όλες οι διεργασίες τερμάτισαν" \
        bash -c "! kill -0 $START_PID 2>/dev/null && ! kill -0 ${P1_PID:-999999} 2>/dev/null && ! kill -0 ${P2_PID:-999999} 2>/dev/null"
    check "η κοινή μνήμη αφαιρέθηκε" test ! -e "$SHM"
    cleanup_all
}

echo "== 1. Λάθος παράμετροι"
for args in "" "-p 0.5" "-p 2 -n 3" "-p -0.1 -n 3" "-p 0.5 -n 0" \
            "-p abc -n 3" "-p 0.5 -n 3x" "-p nan -n 2" "-p 0.5 -n 3 extra" \
            "-p 0.5 -n 3 -q"; do
    ./start $args > /dev/null 2>&1
    rc=$?
    check "./start $args -> usage, χωρίς IPC" \
        bash -c "[ $rc -ne 0 ] && [ ! -e $SHM ]"
done
for args in "" "3" "12" "x" "1 2"; do
    ./proc $args > /dev/null 2>&1
    check "./proc $args -> usage" test $? -ne 0
done

echo "== 2. p = 0: αμφίδρομη επικοινωνία, TERM από τον P1"
setup 0 3 "1 2"
say1 "hello from P1"
say2 "hello from P2"
say1 "γεια σου κόσμε"
say1 ""
say1 "TERM"
finish
check "ο P2 έλαβε το μήνυμα του P1"     has p2 "P2 received: hello from P1"
check "ο P1 έλαβε το μήνυμα του P2"     has p1 "P1 received: hello from P2"
check "ελληνικά"                        has p2 "P2 received: γεια σου κόσμε"
check "δεν φαίνονται ACK στον χρήστη"   bash -c "! grep -q ACK $TMP/p1.out $TMP/p2.out"
check "ο P2 τερμάτισε με TERM"          has p2 "P2: got TERM"

echo "== 3. TERM από τον P2"
setup 0 3 "1 2"
say2 "x"
say2 "TERM"
finish
check "ο P1 τερμάτισε με TERM"          has p1 "P1: got TERM"

echo "== 4. p = 1: όλα αλλοιώνονται, N = 3 προσπάθειες"
setup 1 3 "1 2"
say1 "hello"
sleep 0.3
say1 "TERM"
finish
check "ακριβώς 3 checksum BAD"          test "$(count s 'checksum BAD')" -eq 3
check "ο P1 ενημερώθηκε: NOT delivered" has p1 'NOT delivered (3 attempts failed)'
check "ο P2 δεν έλαβε τίποτα"           bash -c "! grep -q 'P2 received' $TMP/p2.out"
check "τα NACK δεν αλλοιώνονται"        has s 'NACK "" (0 chars corrupted)'

echo "== 5. p = 0.05: επαναμεταδόσεις, ο P2 παίρνει μόνο καθαρό κείμενο"
setup 0.05 10 "1 2"
for i in 1 2 3 4 5; do say1 "The quick brown fox jumps over the lazy dog $i"; done
sleep 0.5
say1 "TERM"
finish
check "υπήρξαν αλλοιώσεις και NACK"     has s 'checksum BAD'
check "ο P2 πήρε μόνο σωστά κείμενα" \
    bash -c "[ \$(grep 'P2 received' $TMP/p2.out | grep -vc 'The quick brown fox jumps over the lazy dog [1-5]\$') -eq 0 ]"

echo "== 6. Ο P2 δεν τρέχει"
setup 0 2 "1"
say1 "anyone there?"
say1 "TERM"
finish
check "NOT delivered"                   has p1 'NOT delivered (2 attempts failed)'

echo "== 7. Ctrl+D στον P1"
setup 0 3 "1 2"
say1 "bye"
exec 3>&-                               # κλείνει η είσοδος του P1 = Ctrl+D
sleep 0.5
finish
check "ο P1 έστειλε TERM"               has p1 "end of input, sending TERM"
check "ο P2 τερμάτισε"                  has p2 "P2: got TERM"

echo "== 8. Ctrl+C στον P1"
setup 0 3 "1 2"
say1 "before ctrl+c"
kill -INT "$P1_PID"
sleep 0.5
finish
check "ο P1 έστειλε TERM"               has p1 "Ctrl+C, sending TERM"
check "ο P2 τερμάτισε"                  has p2 "P2: got TERM"

echo "== 9. Δεύτερος ./proc 1"
setup 0 3 "1 2"
./proc 1 < /dev/null > "$TMP/dup.out" 2>&1
rc=$?
say1 "TERM"
finish
check "απορρίφθηκε (already running)" \
    bash -c "[ $rc -ne 0 ] && grep -q 'already running' $TMP/dup.out"

echo "== 10. Γραμμή 300 χαρακτήρων"
setup 0 3 "1 2"
say1 "$(printf 'A%.0s' $(seq 300))"
say1 "TERM"
finish
check "ενημέρωση για περικοπή"          has p1 "truncated to 256"
check "έφτασαν ακριβώς 256 χαρακτήρες" \
    bash -c "grep 'P2 received' $TMP/p2.out | grep -qE 'received: A{256}\$'"

echo "== 11. Ctrl+C στον start"
rm -f "$SHM"
setsid ./start -p 0 -n 3 > "$TMP/s.out" 2>&1 &
sleep 0.4
SPID=$(pgrep -n -x start)
kill -INT -- -"$(ps -o pgid= -p "$SPID" | tr -d ' ')" 2>/dev/null
sleep 0.6
check "ο start καθάρισε"                has s "shared memory removed"
check "η κοινή μνήμη αφαιρέθηκε"        test ! -e "$SHM"

echo
echo "Αποτέλεσμα: $PASS PASS, $FAIL FAIL"
[ "$FAIL" -eq 0 ]
