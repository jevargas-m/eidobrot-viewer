// viewer-min: everything from the terminal, with no window.
#include "cli.hpp"

int main(int n, char** v) { return run_cli(n, v, nullptr); }
