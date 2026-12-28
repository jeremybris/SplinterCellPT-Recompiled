#!/bin/bash
# Records the kinds of draw a program makes into src/<program>/shader_list.inc (see src/campaign/shader_list.cpp), in copies
# of the build under out/sweep, 4 at a time. What earlier runs left in analysis/list/<program> stays in the list.
#   tools/shader_list.sh play <seconds> <seed> <map>...                    plays about in campaign maps, another way for each seed
#   tools/shader_list.sh script <program> <seconds> <input script>...      program: frontend, campaign or versus, from its start
#   tools/shader_list.sh write                                             puts what was recorded into the lists, then build
# After a change to PixelKey, FixedKey or PsoKey in sdk/runtime/gpu the lines no longer fit: empty analysis/list, record again
cd "$(dirname "$0")/.." || exit 1
here=$(cygpath -m "$PWD"); n=0; L=analysis/list; mkdir -p $L/frontend $L/campaign $L/versus
run() {  # program, name, seconds, map, script
    local slot=$((n % 4 + 1)) exe; n=$((n + 1))
    case $1 in frontend) exe=SplinterCellPT ;; campaign) exe=SplinterCellPT_Campaign ;; versus) exe=SplinterCellPT_Versus ;; esac
    XBE_SHADER_LIST="$here/$L/$1/$2.txt" NOBUILD=1 SLOT=$slot EXE=$exe WINDOW=1 LINES_OUT=1 \
        bash tools/test.sh "sl-$2" "$3" "$4" "$5" > "analysis/sl-$2.out" 2>&1 &
    [ $((n % 4)) = 0 ] && wait
}
what=$1; shift
case $what in
play) secs=$1; seed=$2; shift 2
    for map in "$@"; do
        python -P tools/roam.py "$secs" "$seed-$map" > "$L/$map-$seed.pad"
        run campaign "$map-$seed" "$secs" "$map" "$L/$map-$seed.pad"
    done; wait ;;
script) prog=$1; secs=$2; shift 2
    for s in "$@"; do run "$prog" "$prog-$(basename "$s" .txt)" "$secs" "" "$s"; done; wait ;;
write) ;;
*) sed -n 2,8p "$0"; exit 1 ;;
esac
for p in frontend campaign versus; do
    cat $L/$p/*.txt 2>/dev/null | tr -d '\r' | LC_ALL=C sort -u > $L/$p.all
    [ "$what" = write ] && sed 's/.*/"&",/' $L/$p.all > src/$p/shader_list.inc
    echo "$p: $(wc -l < $L/$p.all) kinds of draw recorded, $(wc -l < src/$p/shader_list.inc) in the list"
done
