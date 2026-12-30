PORT=${1:-5050}; DISK=partC_test.disk; FAIL=0; N=0
cd "$(dirname "$0")/.." || exit 1
rm -f $DISK; T=$(mktemp -d)
echo "version written by alice" > $T/a.txt
echo "version written by bob"   > $T/b.txt
head -c 32769 /dev/zero | tr '\0' z > $T/big.txt
head -c 32768 /dev/zero | tr '\0' z > $T/max.txt
start(){ ./fsserver $DISK $PORT > $T/server.log 2>&1 & PID=$!; sleep 0.4; }
t(){ # t "<expected text>" user command...
  local want="$1" got; shift
  got=$(./fsclient 127.0.0.1 $PORT "$@" 2>&1); N=$((N+1))
  echo "\$ ./fsclient 127.0.0.1 $PORT ${*//$T\//}"; echo "$got" | cut -c1-90 | head -6
  case "$got" in *"$want"*) ;; *) echo "   ^^^ FAIL, wanted: $want"; FAIL=$((FAIL+1));; esac
}
start
t "OK 0 files"            alice LIST
t "OK"                    alice PUT $T/a.txt notes.txt
t "written by alice"      bob   GET notes.txt
t "OK"                    alice LOCK notes.txt
t "locked by alice"       bob   LIST
t "ERROR LOCKED by alice" bob   PUT $T/b.txt notes.txt
t "ERROR LOCKED by alice" bob   DELETE notes.txt
t "ERROR LOCKED by alice" bob   LOCK notes.txt
t "ERROR NOT_OWNER"       bob   UNLOCK notes.txt
t "written by alice"      bob   GET notes.txt
t "OK"                    alice LOCK notes.txt
t "OK"                    alice PUT $T/b.txt notes.txt
t "OK"                    alice UNLOCK notes.txt
t "ERROR NOT_OWNER"       alice UNLOCK notes.txt
t "OK"                    bob   PUT $T/b.txt notes.txt
t "written by bob"        alice GET notes.txt
t "ERROR NOT_FOUND"       bob   GET missing.txt
t "ERROR NOT_FOUND"       bob   LOCK missing.txt
t "ERROR NOT_FOUND"       bob   DELETE missing.txt
t "ERROR NAME_INVALID"    bob   PUT $T/b.txt "bad*name"
t "ERROR FILE_TOO_BIG"    bob   PUT $T/big.txt big.txt
t "OK"                    bob   PUT $T/max.txt max.txt
t "ERROR BAD_COMMAND"     bob   DANCE
t "ERROR BAD_COMMAND"     bob   GET
t "OK"                    bob   LOCK max.txt
t "OK"                    bob   DELETE max.txt
t "OK 1 files"            bob   LIST
echo "--- stop the server with Ctrl-C and start it again: files stay, locks do not"
t "OK"                    alice LOCK notes.txt
kill -INT $PID; wait $PID; start
t "written by bob"        bob   GET notes.txt
t "notes.txt"             bob   LIST
t "OK"                    bob   DELETE notes.txt
echo "--- raw lines sent without fsclient"
raw(){ local got; got=$(exec 3<>/dev/tcp/127.0.0.1/$PORT; printf "$2" >&3; timeout 8 cat <&3); N=$((N+1))
  echo "$got"; case "$got" in *"$1"*) ;; *) echo "   ^^^ FAIL, wanted: $1"; FAIL=$((FAIL+1));; esac; }
raw "ERROR LINE_TOO_LONG" "alice GET $(head -c 300 /dev/zero | tr '\0' x)\n"
raw "ERROR BAD_COMMAND" "alice PUT x -5\n"
t "OK 0 files"            alice LIST
kill -INT $PID; wait $PID
rm -rf $T $DISK trace.txt
echo; echo "$((N-FAIL)) passed, $FAIL failed"; [ $FAIL -eq 0 ]
