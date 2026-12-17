#!/bin/sh
# Runs each of shapes.cpp's 42 cases against two checkouts and says how they compare.
# usage: shapes.sh CHANGED LIBRARY BUILD
#   CHANGED  a checkout with generator_name.patch applied
#   LIBRARY  the library as it is
#   BUILD    the sketch's build directory (the library, its handler, the generated config.h)
here=$(dirname "$0")
lib="$3/catenae/libcatenae.a $(find "$3" -name trap.cpp.o | head -1)"
one() { # checkout, case
    bin=$(mktemp)
    out=$(g++ -std=c++17 -fno-exceptions -fno-rtti -I "$1/include" -I "$3/catenae/generated/include" \
              -I "$1/tests/fixtures" -DCASE="$2" "$here/shapes.cpp" $lib -o "$bin" 2>&1)
    if [ $? -eq 0 ]; then "$bin" | tr '\n' ';'; else
        msg=$(printf '%s\n' "$out" | grep -o 'catenae: [^"]*' | head -1); printf 'REFUSED: %s' "${msg:-the compiler}"; fi
    rm -f "$bin"
}
same=0; compiles=0; reworded=0; refused=0; moved=0
for n in $(seq 1 42); do
    a=$(one "$1" "$n" "$3"); b=$(one "$2" "$n" "$3")
    case "$a" in REFUSED*) ar=1 ;; *) ar=0 ;; esac
    case "$b" in REFUSED*) br=1 ;; *) br=0 ;; esac
    if [ "$a" = "$b" ]; then same=$((same + 1))
    elif [ $ar = 0 ] && [ $br = 1 ]; then compiles=$((compiles + 1))
    elif [ $ar = 1 ] && [ $br = 1 ]; then reworded=$((reworded + 1))
    elif [ $ar = 1 ]; then refused=$((refused + 1)); printf 'case %s is newly refused: %s\n' "$n" "$a"
    else moved=$((moved + 1)); printf 'case %s gives another answer: %s, where the library gives %s\n' "$n" "$a" "$b"; fi
done
printf '%s the same, %s newly compile, %s refused in other words, %s newly refused, %s give another answer\n' \
       $same $compiles $reworded $refused $moved
