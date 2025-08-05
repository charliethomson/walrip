#!/usr/bin/env bash

threadCount=16
source="garden_of_words.mkv"

if [ -z $PERMISSIVE ]; then
    set -euo pipefail
fi

if [ ! -z $VERBOSE ]; then
    set -o xtrace
fi

SOURCES="$(pwd)/sources"
OUTPUTS="$(pwd)/outputs"

mkdir -p $OUTPUTS

sourcePath="$SOURCES/$source"
sourceName="${source%.*}"


ffprobe $sourcePath \
    -v quiet \
    -print_format json \
    -show_format \
    -select_streams v > sample.json

durationSeconds=$(cat sample.json | jq ".format.duration | tonumber | round")

stepCount=100
stepSize=$(($durationSeconds / $stepCount))

open_sem(){
  mkfifo /tmp/pipe-$$
  exec 3<>/tmp/pipe-$$
  rm /tmp/pipe-$$
  for i in $(seq $1 -1 0); do
    printf %s 000 >&3
  done
}

run_with_lock(){
    local x
    read x && ((0==x)) || exit $x
    (
    "$@"
    printf '%.3d' $? >&3
    )&
}

open_sem $threadCount

for i in $(seq 0 $stepCount); do
    offset=$(echo "$i*$stepSize" | bc)
    outputPath=$(printf "$OUTPUTS/${sourceName}_%03d.png" $i)

    ffmpeg \
        -loglevel error \
        -accurate_seek \
        -ss "$offset" \
        -i $sourcePath \
        -frames:v 1 \
        -y \
        $outputPath &

    currentlyRunningJobs=$(jobs -p | wc -l)
    if [ $currentlyRunningJobs -ge $threadCount ]; then
        wait -n
    fi
done

wait
