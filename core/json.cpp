#include "json.hpp"

#include <cmath>
#include <locale>
#include <sstream>

const Json* Json::find(const std::string& k) const {
    for (auto& p : object)
        if (p.first == k) return p.second.type == Null ? nullptr : &p.second;
    return nullptr;
}

Json& Json::put(const std::string& k, Json v) {
    object.emplace_back(k, std::move(v));
    return *this;
}

namespace {
struct Parser {
    const std::string& s;
    size_t i = 0;
    int depth = 0;

    [[noreturn]] void fail(const char* q) const { throw Error("the JSON makes no sense near character " + std::to_string(i + 1) + ": " + q); }
    void skip_space() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++; }
    bool accept(char c) { skip_space(); if (i < s.size() && s[i] == c) { i++; return true; } return false; }
    void expect(char c, const char* q) { if (!accept(c)) fail(q); }
    bool word(const char* p) { size_t n = std::char_traits<char>::length(p); if (s.compare(i, n, p)) return false; i += n; return true; }

    unsigned hex4() {
        if (i + 4 > s.size()) fail("missing a code after \\u");
        unsigned v = 0;
        for (int k = 0; k < 4; k++) {
            char c = s[i++];
            v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : (fail("invalid \\u code"), 0));
        }
        return v;
    }
    static void utf8(std::string& o, unsigned c) {
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
        else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
    }
    std::string quoted() {
        expect('"', "a text in quotes was expected");
        std::string o;
        for (;;) {
            if (i >= s.size()) fail("a text was never closed");
            char c = s[i++];
            if (c == '"') return o;
            if (c != '\\') { o += c; continue; }
            if (i >= s.size()) fail("a text was never closed");
            switch (c = s[i++]) {
                case 'n': o += '\n'; break;
                case 't': o += '\t'; break;
                case 'r': o += '\r'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case 'u': {
                    unsigned v = hex4();
                    if (v >= 0xD800 && v < 0xDC00 && s.compare(i, 2, "\\u") == 0) { i += 2; v = 0x10000 + ((v - 0xD800) << 10) + ((hex4() - 0xDC00) & 0x3FF); }
                    utf8(o, v);
                    break;
                }
                case '"': case '\\': case '/': o += c; break;
                default: fail("a backslash is not followed by anything known");
            }
        }
    }
    Json value() {
        if (++depth > 64) fail("too many levels");
        skip_space();
        if (i >= s.size()) fail("it ended too soon");
        Json j;
        char c = s[i];
        if (c == '{') {
            i++; j.type = Json::Object;
            if (!accept('}')) do {
                skip_space();
                std::string k = quoted();
                for (auto& p : j.object) if (p.first == k) fail("a field is repeated");
                expect(':', "the colon is missing");
                j.object.emplace_back(std::move(k), value());
            } while (accept(',') || (expect('}', "a comma or a closing } is missing"), false));
        } else if (c == '[') {
            i++; j.type = Json::List;
            if (!accept(']')) do j.list.push_back(value()); while (accept(',') || (expect(']', "a comma or a closing ] is missing"), false));
        } else if (c == '"') { j.type = Json::Text; j.text = quoted(); }
        else if (word("true")) { j.type = Json::Bool; j.boolean = true; }
        else if (word("false")) j.type = Json::Bool;
        else if (word("null")) {}
        else {
            size_t a = i;
            while (i < s.size() && (std::string("+-.eE").find(s[i]) != std::string::npos || (s[i] >= '0' && s[i] <= '9'))) i++;
            std::istringstream f(s.substr(a, i - a));
            f.imbue(std::locale::classic());                           // the decimal point is a point in any system language
            if (a == i || !(f >> j.number) || !f.eof() || !std::isfinite(j.number)) { i = a; fail("this is not a value"); }
            j.type = Json::Number;
        }
        depth--;
        return j;
    }
};

std::string shortest_number(double v) {
    for (int p = 6;; p++) {                                            // the shortest text that reads back as the same number
        std::ostringstream o;
        o.imbue(std::locale::classic());
        o.precision(p);
        o << v;
        std::istringstream f(o.str());
        f.imbue(std::locale::classic());
        double w = 0;
        f >> w;
        if (w == v || p >= 17) return o.str();
    }
}

void quote(std::string& o, const std::string& s) {
    o += '"';
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if ((unsigned char)c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += c;
    }
    o += '"';
}

void write_value(std::string& o, const Json& j, int indent, int level) {
    bool flat = j.type == Json::List;                                // a list of numbers goes on one line
    for (auto& x : j.list) flat = flat && x.type == Json::Number;
    auto newline = [&](int n) { if (indent && !flat) { o += '\n'; o.append(size_t(indent * n), ' '); } };
    switch (j.type) {
        case Json::Null: o += "null"; break;
        case Json::Bool: o += j.boolean ? "true" : "false"; break;
        case Json::Number: o += shortest_number(j.number); break;
        case Json::Text: quote(o, j.text); break;
        case Json::List:
            o += '[';
            for (size_t k = 0; k < j.list.size(); k++) { if (k) o += flat && indent ? ", " : ","; newline(level + 1); write_value(o, j.list[k], indent, level + 1); }
            newline(level); o += ']'; break;
        case Json::Object:
            o += '{';
            for (size_t k = 0; k < j.object.size(); k++) {
                if (k) o += ',';
                newline(level + 1); quote(o, j.object[k].first); o += indent ? ": " : ":"; write_value(o, j.object[k].second, indent, level + 1);
            }
            newline(level); o += '}'; break;
    }
}
}  // namespace

Json Json::read(const std::string& s) {
    Parser l{s};
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) l.i = 3;
    Json j = l.value();
    l.skip_space();
    if (l.i != s.size()) l.fail("there is extra text at the end");
    return j;
}

std::string Json::write(int indent) const {
    std::string o;
    write_value(o, *this, indent, 0);
    return o;
}
