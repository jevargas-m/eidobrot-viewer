// viewer: the same as viewer-min, plus a window.
#include "cli.hpp"

int run_window(const Options& p);                                    // window.cpp

int main(int n, char** v) { return run_cli(n, v, run_window); }
