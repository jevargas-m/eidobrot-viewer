// Minimal JSON: what it takes to read and write a recipe. No dependencies.
#pragma once
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

struct Json {
    enum Type { Null, Bool, Number, Text, List, Object } type = Null;
    bool boolean = false;
    double number = 0;
    std::string text;
    std::vector<Json> list;
    std::vector<std::pair<std::string, Json>> object;                  // keeps the order it was written in

    Json() = default;
    Json(double v) : type(Number), number(v) {}
    Json(int v) : type(Number), number(v) {}
    Json(std::string v) : type(Text), text(std::move(v)) {}
    Json(const char* v) : type(Text), text(v) {}
    static Json from_list(const std::vector<double>& v) { Json j; j.type = List; for (double x : v) j.list.emplace_back(x); return j; }
    static Json make_object() { Json j; j.type = Object; return j; }

    const Json* find(const std::string& k) const;                     // nullptr if missing or null
    Json& put(const std::string& k, Json v);
    std::string write(int indent = 0) const;                       // indent 0: on one line
    static Json read(const std::string& s);                            // throws Error
};
