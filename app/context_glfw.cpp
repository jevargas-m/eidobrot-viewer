// The GPU's OpenGL, through GLFW. With a window or, for the terminal, with a hidden one.
#include "machine.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#ifdef _WIN32
// On laptops with two cards, ask for the powerful one
extern "C" { __declspec(dllexport) unsigned long NvOptimusEnablement = 1; __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1; }
#endif

static std::string glfw_error() { const char* t = nullptr; glfwGetError(&t); return t ? t : "no details"; }

Context::Context(bool visible, const char* title, int width, int height) {
    if (!glfwInit()) { reason = "could not use the display (" + glfw_error() + ")"; return; }
    for (int v : {43, 33}) {                                           // with 3.3 there is a window, and the orbits go to the CPU
        glfwDefaultWindowHints();
        glfwWindowHint(GLFW_VISIBLE, visible);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, v / 10);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, v % 10);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
        window = glfwCreateWindow(width, height, title, nullptr, nullptr);
        if (window) { compute = v == 43; break; }
        if (reason.empty()) reason = "no OpenGL 4.3 (" + glfw_error() + ")";
    }
    if (window) glfwMakeContextCurrent(window);
}

Context::~Context() {
    if (window) glfwDestroyWindow(window);
    glfwTerminate();
}

void* Context::proc(const char* n) { return reinterpret_cast<void*>(glfwGetProcAddress(n)); }
