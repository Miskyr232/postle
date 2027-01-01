#!/usr/bin/env bash
FC="$(cd "$(dirname "$0")/.." && pwd)/build/forge-c"
[ -x "$FC" ] || { echo "compiler not found: $FC"; exit 1; }

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cd "$tmp" || exit 1
pass=0 fail=0

ok()  { pass=$((pass+1)); }
bad() { fail=$((fail+1)); echo "FAIL: $1 ($2)"; }

run() {
    rm -f out out.c
    printf '%s\n' "$2" > t.fr
    "$FC" t.fr >log 2>&1 || { bad "$1" "compilation failed"; cat log; return; }
    [ -x ./out ] || { bad "$1" "no ./out produced"; cat log; return; }
    got="$(./out)"; code=$?
    [ "$got" = "$3" ] || { bad "$1" "output '$got', expected '$3'"; return; }
    [ "$code" = "$4" ] || { bad "$1" "exit code $code, expected $4"; return; }
    ok
}

err() {
    printf '%s\n' "$2" > t.fr
    "$FC" t.fr >log 2>&1; code=$?
    if   [ "$code" = 0 ];     then bad "$1" "error not detected"
    elif [ "$code" -ge 128 ]; then bad "$1" "compiler crashed, exit code $code"
    else ok; fi
}

run "add"          '{ 2 3 + println } main [] let' "5" 0
run "sub order"    '{ 10 3 - println } main [] let' "7" 0
run "mul"          '{ 6 7 * println } main [] let' "42" 0
run "int div"      '{ 7 2 / println } main [] let' "3" 0
run "mod"          '{ 7 3 % println } main [] let' "1" 0
run "negative"     '{ 0 5 - println } main [] let' "-5" 0
run "precedence"   '{ 2 3 + 4 * println } main [] let' "20" 0
run "nested expr"  '{ 2 3 4 * + println } main [] let' "14" 0

run "lt"           '{ 3 4 < println } main [] let' "1" 0
run "gt"           '{ 3 4 > println } main [] let' "0" 0
run "le"           '{ 4 4 <= println } main [] let' "1" 0
run "ge"           '{ 3 4 >= println } main [] let' "0" 0
run "eq"           '{ 5 5 == println } main [] let' "1" 0
run "ne"           '{ 5 5 != println } main [] let' "0" 0
run "and"          '{ 1 0 && println } main [] let' "0" 0
run "or"           '{ 1 0 || println } main [] let' "1" 0

run "print"        '{ 1 print 2 println } main [] let' "12" 0
run "string"       '{ "hello" println } main [] let' "hello" 0
run "two lines"    '{ 1 println 2 println } main [] let' $'1\n2' 0
run "empty main"   '{ } main [] let' "" 0

run "let"          '{ 5 x i32 let x println } main [] let' "5" 0
run "two vars"     '{ 2 a i32 let 3 b i32 let a b * println } main [] let' "6" 0
run "!"          '{ 1 x i32 let 9 x ! x println } main [] let' "9" 0
run "increment"    '{ 1 x i32 let x 1 + x ! x println } main [] let' "2" 0
run "C keyword"    '{ 4 int i32 let int println } main [] let' "4" 0
run "float to int" '{ 3.9 i32 to println } main [] let' "3" 0
run "cast math"    '{ 7 f64 to 2 f64 to / i32 to println } main [] let' "3" 0

run "if true"      '{ { 1 println } 1 if } main [] let' "1" 0
run "if false"     '{ { 1 println } 0 if } main [] let' "" 0
run "else"         '{ { 1 println } 0 if { 2 println } else } main [] let' "2" 0
run "if on stack"  '{ 1 { 2 + } 1 if println } main [] let' "3" 0
run "if skipped"   '{ 1 { 2 + } 0 if println } main [] let' "1" 0
run "do"           '{ { 8 println } do } main [] let' "8" 0
run "while"        '{ 0 i i32 let { i println i 1 + i ! } { i 3 < } while } main [] let' $'0\n1\n2' 0
run "while never"  '{ { 1 println } { 0 } while } main [] let' "" 0
run "sum loop"     '{ 0 5 i i32 let { i + i 1 - i ! } { i 0 > } while println } main [] let' "15" 0
run "nested while" '{ 0 i i32 let 0 n i32 let { 0 j i32 let { n 1 + n ! j 1 + j ! } { j 3 < } while i 1 + i ! } { i 4 < } while n println } main [] let' "12" 0
run "sleep"        '{ 1 sleep 1 println } main [] let' "1" 0

run "exit code"    '{ 19 } main [->i32] let' "" 19
run "early ret"    '{ { 3 ret } 1 if 4 ret } main [->i32] let' "" 3
run "call"         '{ + } add [i32 i32->i32] let { 2 3 add println } main [] let' "5" 0
run "arg order"    '{ - } sub [i32 i32->i32] let { 10 3 sub println } main [] let' "7" 0
run "void call"    '{ println } show [i32->] let { 6 show } main [] let' "6" 0
run "factorial"    '{ n i32 let { 1 ret } n 2 < if n n 1 - fact * } fact [i32->i32] let { 5 fact println } main [] let' "120" 0
run "fibonacci"    '{ n i32 let { n ret } n 2 < if n 1 - fib n 2 - fib + } fib [i32->i32] let { 10 fib println } main [] let' "55" 0

err "underflow"        '{ + } main [] let'
err "print empty"      '{ println } main [] let'
err "undefined var"    '{ x println } main [] let'
err "redefinition"     '{ 1 x i32 let 2 x i32 let } main [] let'
err "let type"         '{ 1.5 x i32 let } main [] let'
err "! undefined"      '{ 1 x ! } main [] let'
err "! type"           '{ 1 x i32 let 1.5 x ! } main [] let'
err "! not a name"     '{ 1 2 ! } main [] let'
err "scope if"         '{ { 5 x i32 let } 1 if x println } main [] let'
err "scope while"      '{ { 5 x i32 let } { 0 } while x println } main [] let'
err "extra value"      '{ 1 } main [] let'
err "missing return"   '{ } main [->i32] let'
err "return type"      '{ 1.5 } main [->i32] let'
err "unreachable"      '{ ret 1 println } main [] let'
err "lonely else"      '{ { } else } main [] let'
err "if without block" '{ 1 1 if } main [] let'
err "branch size"      '{ { 1 } 1 if } main [] let'
err "arg type"         '{ println } show [i32->] let { 1.5 show } main [] let'
err "too few args"     '{ + } add [i32 i32->i32] let { 2 add println } main [] let'
err "unclosed block"   '{ 1 println main [] let'
err "no main"          '{ } foo [] let'

echo "passed: $pass, failed: $fail"
[ "$fail" = 0 ]
