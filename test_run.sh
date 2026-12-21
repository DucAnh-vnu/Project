MOD=${MOD:-./sbpipe.ko}
DUR=${DUR:-60}

gcc -Wall -o sbpipe_test sbpipe_test.c || exit 1
rmmod sbpipe 2>/dev/null
dmesg -C
insmod "$MOD" || exit 1
sleep 1

./sbpipe_test "$DUR" 2>&1 | tee test_run.log

echo
echo "=== T15  rmmod while a file is open"
echo "  EXPECT: first rmmod is refused (in use), second works"
exec 3</dev/sbpipe0
rmmod sbpipe && echo "  rmmod #1 succeeded  <-- WRONG" || echo "  rmmod #1 refused (good)"
exec 3<&-
rmmod sbpipe && echo "  rmmod #2 succeeded (good)" || echo "  rmmod #2 failed  <-- WRONG"
ls /dev/sbpipe* 2>/dev/null && echo "  device files still exist  <-- WRONG"
lsmod | grep sbpipe && echo "  module still listed  <-- WRONG"

echo
echo "=== T18  dmesg (look for BUG / WARNING / Oops)"
dmesg | tee dmesg_run.log
