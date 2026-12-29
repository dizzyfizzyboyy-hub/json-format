#include <windows.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdlib>

// json-format: pretty-print JSON from stdin or a file.
// Usage: json-format [file]  (reads stdin if no file)
// Options: --indent N (default 2), --compact
// Returns: 0 on success, 1 on parse error, 2 on IO error.

static int indent = 2;
static bool compact = false;

static void printUsage() {
    std::cerr << "json-format: pretty-print JSON\n"
              << "Usage: json-format [file] [--indent N] [--compact]\n";
}

static std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Minimal tokenizer + recursive descent pretty printer.
// Supports objects, arrays, strings, numbers, true/false/null.
struct Tok { enum Type { LBR, RBR, LCB, RCB, COL, COM, STR, NUM, TRU, FAL, NUL, END } t; std::string v; };

static std::vector<Tok> toks;
static size_t ti = 0;

static void skipWs(const std::string& s, size_t& i) {
    while (i < s.size() && (s[i]==' '||s[i]=='\t'||s[i]=='\n'||s[i]=='\r')) i++;
}

static bool tokenize(const std::string& s) {
    size_t i = 0;
    while (true) {
        skipWs(s, i);
        if (i >= s.size()) { toks.push_back({Tok::END,""}); return true; }
        char c = s[i];
        if (c=='{') { toks.push_back({Tok::LCB,"{"}); i++; }
        else if (c=='}') { toks.push_back({Tok::RCB,"}"}); i++; }
        else if (c=='[') { toks.push_back({Tok::LBR,"["}); i++; }
        else if (c==']') { toks.push_back({Tok::RBR,"]"}); i++; }
        else if (c==':') { toks.push_back({Tok::COL,":"}); i++; }
        else if (c==',') { toks.push_back({Tok::COM,","}); i++; }
        else if (c=='"') {
            std::string v;
            i++;
            while (i < s.size() && s[i] != '"') {
                if (s[i]=='\\') { v += s[i]; i++; if (i<s.size()) v+=s[i]; i++; }
                else { v += s[i]; i++; }
            }
            if (i >= s.size()) return false;
            i++;
            toks.push_back({Tok::STR, v});
        } else if (c=='t' && s.substr(i,4)=="true") { toks.push_back({Tok::TRU,"true"}); i+=4; }
        else if (c=='f' && s.substr(i,5)=="false") { toks.push_back({Tok::FAL,"false"}); i+=5; }
        else if (c=='n' && s.substr(i,4)=="null") { toks.push_back({Tok::NUL,"null"}); i+=4; }
        else if (c=='-'||c=='+'||(c>='0'&&c<='9')) {
            size_t j=i;
            while (j<s.size() && (s[j]=='-'||s[j]=='+'||s[j]=='.'||s[j]=='e'||s[j]=='E'||(s[j]>='0'&&s[j]<='9'))) j++;
            toks.push_back({Tok::NUM, s.substr(i,j-i)});
            i=j;
        } else return false;
    }
}

static void indentN(int n) { for (int i=0;i<n;i++) std::cout << ' '; }
static void nl(int n) { if (!compact) { std::cout << '\n'; indentN(n); } }

static bool parseValue(int depth);

static bool parseArray(int depth) {
    if (ti>=toks.size() || toks[ti].t!=Tok::LBR) return false;
    ti++;
    std::cout << '[';
    if (ti<toks.size() && toks[ti].t==Tok::RBR) { ti++; std::cout << ']'; return true; }
    while (true) {
        nl(depth+1);
        if (!parseValue(depth+1)) return false;
        if (ti<toks.size() && toks[ti].t==Tok::COM) { ti++; std::cout << ','; }
        else if (ti<toks.size() && toks[ti].t==Tok::RBR) { ti++; nl(depth); std::cout << ']'; return true; }
        else return false;
    }
}

static bool parseObject(int depth) {
    if (ti>=toks.size() || toks[ti].t!=Tok::LCB) return false;
    ti++;
    std::cout << '{';
    if (ti<toks.size() && toks[ti].t==Tok::RCB) { ti++; std::cout << '}'; return true; }
    while (true) {
        if (ti>=toks.size() || toks[ti].t!=Tok::STR) return false;
        std::cout << '"' << toks[ti].v << '"';
        ti++;
        if (ti>=toks.size() || toks[ti].t!=Tok::COL) return false;
        ti++;
        std::cout << ':';
        if (!compact) std::cout << ' ';
        if (!parseValue(depth+1)) return false;
        if (ti<toks.size() && toks[ti].t==Tok::COM) { ti++; std::cout << ','; }
        else if (ti<toks.size() && toks[ti].t==Tok::RCB) { ti++; nl(depth); std::cout << '}'; return true; }
        else return false;
        if (ti>=toks.size()) return false;
        if (toks[ti].t==Tok::RCB) { ti++; nl(depth); std::cout << '}'; return true; }
        nl(depth+1);
    }
}

static bool parseValue(int depth) {
    if (ti>=toks.size()) return false;
    switch (toks[ti].t) {
        case Tok::STR: std::cout << '"' << toks[ti].v << '"'; ti++; return true;
        case Tok::NUM: std::cout << toks[ti].v; ti++; return true;
        case Tok::TRU: std::cout << "true"; ti++; return true;
        case Tok::FAL: std::cout << "false"; ti++; return true;
        case Tok::NUL: std::cout << "null"; ti++; return true;
        case Tok::LBR: return parseArray(depth);
        case Tok::LCB: return parseObject(depth);
        default: return false;
    }
}

int main(int argc, char** argv) {
    std::string path;
    for (int i=1;i<argc;i++) {
        std::string a=argv[i];
        if (a=="--indent" && i+1<argc) { indent=std::atoi(argv[++i]); if (indent<0) indent=0; }
        else if (a=="--compact") compact=true;
        else if (a=="-h"||a=="--help") { printUsage(); return 0; }
        else path=a;
    }
    std::string src;
    if (path.empty()) {
        std::ostringstream ss; ss << std::cin.rdbuf(); src=ss.str();
    } else {
        src=readFile(path);
        if (src.empty() && path.size()>0) { std::cerr << "cannot read " << path << "\n"; return 2; }
    }
    if (!tokenize(src)) { std::cerr << "tokenize error\n"; return 1; }
    if (!parseValue(0)) { std::cerr << "parse error\n"; return 1; }
    if (ti<toks.size() && toks[ti].t!=Tok::END) { std::cerr << "trailing data\n"; return 1; }
    if (!compact) std::cout << '\n';
    return 0;
}
