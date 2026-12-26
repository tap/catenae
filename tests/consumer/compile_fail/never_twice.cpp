// Copyright 2026 Timothy Place
//
// A case with two Never lines, of which the output holds the first's text: its test must fail and
// say that it has two, which is what the project's CMakeLists.txt asks of it.
// @relation(CAT-OUTSIDE-002, scope=line)
// Expect: outside: the words expected
// Never: outside: the words refused
// Never: outside: words of its own

#ifndef CATENAE_CF_CONTROL
static_assert(sizeof(char) == 2, "outside: the words expected");
static_assert(sizeof(char) == 3, "outside: the words refused");
#endif
