#!/usr/bin/env bash

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

run() {
    local dir got code
    dir="$(mktemp -d)" || return
    printf '%s\n' "$2" > "$dir/main.fr"

    if ! (cd "$dir" && postle main.fr); then
        echo "FAIL: compilation failed"
        rm -rf "$dir"
        return 1
    fi

    got="$(cd "$dir" && ./out)"
    code=$?
    rm -rf "$dir"

    if [ "$got" = "$3" ] && [ "$code" = "${4:-0}" ]; then
        echo -e "${GREEN}$1 ✓${NC}"
    else
        echo -e "${RED}$1 ✗${NC}"
        echo "  expected: '$3' (exit ${4:-0})"
        echo "  got:      '$got' (exit $code)"
        return 1
    fi
}

err() {
    local dir log code
    dir="$(mktemp -d)" || return
    printf '%s\n' "$2" > "$dir/main.fr"

    log="$(cd "$dir" && postle main.fr 2>&1)"
    code=$?
    rm -rf "$dir"

    if [ "$code" = 0 ]; then
        echo -e "${RED}$1 ✗ error not detected${NC}"
        return 1
    elif [ "$code" -ge 128 ]; then
        echo -e "${RED}$1 ✗ compiler crashed (exit $code)${NC}"
        return 1
    fi

    echo -e "${GREEN}$1 ✓${NC}"
    echo "  $log"
}

run 'add'       '{2 3 + println} main [->] let' '5' 0
run 'sub'       '{12 5 - println} main [->] let' '7' 0
run 'mul'       '{2 3 * println} main [->] let' '6' 0
run 'div'       '{12 3 / println} main [->] let' '4' 0
run 'mod'       '{7 3 % println} main [->] let' '1' 0
run 'neg'       '{0 7 - println} main [->] let' '-7' 0

run 'lt'        '{4 5 < println} main [->] let' '1' 0
run 'gt'        '{2 7 > println} main [->] let' '0' 0
run 'le'        '{5 5 <= println} main [->] let' '1' 0
run 'ge'        '{6 7 >= println} main [->] let' '0' 0

run 'print'     '{1 print 2 println} main [->] let' '12' 0
run 'print str' '{"Hello World" println} main [->] let' 'Hello World' 0
run 'print \\n' '{2 println 3 println} main [->] let' $'2\n3' 0

err 'underflow' '{+} main [->] let'
