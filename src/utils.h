#pragma once

#include <cstdio>
#include <cstdlib>

[[noreturn]] inline void die(const char* msg) {
    fprintf(stderr, "[c_viewer] FATAL: %s\n", msg);
    exit(1);
}
