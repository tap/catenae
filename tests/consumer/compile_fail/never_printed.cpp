// Copyright 2026 Timothy Place
//
// A case that prints the text of its Never line beside the text it expects: its test must fail and
// say so, which is what the project's CMakeLists.txt asks of it.
// @relation(CAT-OUTSIDE-002, scope=line)
// Expect: outside: the words expected
// Never: outside: the words refused

#ifndef CATENAE_CF_CONTROL
static_assert(sizeof(char) == 2, "outside: the words expected");
static_assert(sizeof(char) == 3, "outside: the words refused");
#endif
