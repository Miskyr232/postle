#!/usr/bin/env bash

run() {
    touch /tmp/main.pl
    echo "$1" > /tmp/main.pl
    ./build/postle /tmp/main.pl
}
