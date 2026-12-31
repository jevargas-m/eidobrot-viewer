// No GPU and no libraries: everything goes to the CPU. The starting point for a port to another platform.
#include "machine.hpp"

Context::Context(bool, const char*, int, int) : reason("this program was built without GPU support") {}
Context::~Context() = default;
void* Context::proc(const char*) { return nullptr; }
