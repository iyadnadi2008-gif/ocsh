#!/bin/bash
# Authors: Iyad El Nasri, Ayoub Oulaya, Aymane Fares
# demo.sh - types the defense demo into ocsh slowly, so you can watch it
cmds=("list" "go .." "path" "go code" "say hello > f.txt" "show f.txt"
      "show f.txt -> wc -l" "sleep 10 &" "ps" "osinfo"
      "for i in 1 2 3 ; do say \$i ; done" "past" "quit")
{
    sleep 1
    for c in "${cmds[@]}"; do
        for ((k = 0; k < ${#c}; k++)); do      # type one letter at a time
            printf '%s' "${c:k:1}"
            sleep 0.05
        done
        sleep 0.3
        printf '\r'                            # press Enter
        sleep 1.5
    done
} | script -qfc ./ocsh /dev/null
echo
echo "=== demo finished - now it's your turn: type commands below ==="
