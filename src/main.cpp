#include <windows.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdlib>

// json-format: pretty-print JSON (or render as ASCII tree).
// Usage: json-format [file] [--indent N] [--compact] [--tree] [--color]
// Exit: 0 ok, 1 parse error, 2 IO error.

static int indent = 2;
static bool compact = false;
static bool treeMode = false;
static bool color = false;

static void enableVT() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

static const char* C_KEY   = "\x1b[36m";
static const char* C_STR   = "\x1b[32m";
static const char* C_NUM   = "\x1b[33m";
static const char* C_BOOL  = "\x1b[35m";
static const char* C_NULL  = "\x1b[90m";
static const char* C_RESET = "\x1b[0m";

struct Node {
    enum Type { OBJ, ARR, STR, NUM, BOOL, NUL } type = NUL;
    std::string value;
    std::vector<std::pair<std::string, Node>> obj;
    std::vector<Node> arr;
};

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

static bool parseValue(Node& n);

static bool parseArray(Node& n) {
    if (ti>=toks.size() || toks[ti].t!=Tok::LBR) return false;
    ti++;
    n.type = Node::ARR;
    if (ti<toks.size() && toks[ti].t==Tok::RBR) { ti++; return true; }
    while (true) {
        Node v;
        if (!parseValue(v)) return false;
        n.arr.push_back(v);
        if (ti<toks.size() && toks[ti].t==Tok::COM) { ti++; }
        else if (ti<toks.size() && toks[ti].t==Tok::RBR) { ti++; return true; }
        else return false;
    }
}

static bool parseObject(Node& n) {
    if (ti>=toks.size() || toks[ti].t!=Tok::LCB) return false;
    ti++;
    n.type = Node::OBJ;
    if (ti<toks.size() && toks[ti].t==Tok::RCB) { ti++; return true; }
    while (true) {
        if (ti>=toks.size() || toks[ti].t!=Tok::STR) return false;
        std::string key = toks[ti].v; ti++;
        if (ti>=toks.size() || toks[ti].t!=Tok::COL) return false;
        ti++;
        Node v;
        if (!parseValue(v)) return false;
        n.obj.push_back({key, v});
        if (ti<toks.size() && toks[ti].t==Tok::COM) { ti++; }
        else if (ti<toks.size() && toks[ti].t==Tok::RCB) { ti++; return true; }
        else return false;
    }
}

static bool parseValue(Node& n) {
    if (ti>=toks.size()) return false;
    switch (toks[ti].t) {
        case Tok::STR:  n.type=Node::STR; n.value=toks[ti].v; ti++; return true;
        case Tok::NUM:  n.type=Node::NUM; n.value=toks[ti].v; ti++; return true;
        case Tok::TRU:  n.type=Node::BOOL; n.value="true"; ti++; return true;
        case Tok::FAL:  n.type=Node::BOOL; n.value="false"; ti++; return true;
        case Tok::NUL:  n.type=Node::NUL; n.value="null"; ti++; return true;
        case Tok::LBR:  return parseArray(n);
        case Tok::LCB:  return parseObject(n);
        default: return false;
    }
}

static void indentN(int n) { for (int i=0;i<n;i++) std::cout << ' '; }
static void nl(int n) { if (!compact) { std::cout << '\n'; indentN(n); } }

static void prettyStr(const Node& n) {
    if (color) std::cout << C_STR;
    std::cout << '"' << n.value << '"';
    if (color) std::cout << C_RESET;
}
static void prettyNum(const Node& n) {
    if (color) std::cout << C_NUM;
    std::cout << n.value;
    if (color) std::cout << C_RESET;
}
static void prettyBool(const Node& n) {
    if (color) std::cout << C_BOOL;
    std::cout << n.value;
    if (color) std::cout << C_RESET;
}
static void prettyNull(const Node& n) {
    if (color) std::cout << C_NULL;
    std::cout << "null";
    if (color) std::cout << C_RESET;
}

static void pretty(const Node& n, int depth) {
    switch (n.type) {
        case Node::STR:  prettyStr(n); break;
        case Node::NUM:  prettyNum(n); break;
        case Node::BOOL: prettyBool(n); break;
        case Node::NUL:  prettyNull(n); break;
        case Node::ARR:
            std::cout << '[';
            if (n.arr.empty()) { std::cout << ']'; break; }
            for (size_t i=0;i<n.arr.size();i++) {
                nl(depth+1);
                pretty(n.arr[i], depth+1);
                if (i+1<n.arr.size()) std::cout << ',';
            }
            nl(depth);
            std::cout << ']';
            break;
        case Node::OBJ:
            std::cout << '{';
            if (n.obj.empty()) { std::cout << '}'; break; }
            for (size_t i=0;i<n.obj.size();i++) {
                nl(depth+1);
                if (color) std::cout << C_KEY;
                std::cout << '"' << n.obj[i].first << '"';
                if (color) std::cout << C_RESET;
                std::cout << ':';
                if (!compact) std::cout << ' ';
                pretty(n.obj[i].second, depth+1);
                if (i+1<n.obj.size()) std::cout << ',';
            }
            nl(depth);
            std::cout << '}';
            break;
    }
}

static void tree(const Node& n, const std::string& prefix, bool last, const std::string& label) {
    std::cout << prefix;
    if (!label.empty()) {
        std::cout << (last ? "\\-- " : "+-- ");
    }
    if (!label.empty()) {
        if (color) std::cout << C_KEY;
        std::cout << label;
        if (color) std::cout << C_RESET;
        std::cout << ": ";
    }
    switch (n.type) {
        case Node::STR:
            if (color) std::cout << C_STR;
            std::cout << '"' << n.value << '"';
            if (color) std::cout << C_RESET;
            std::cout << '\n';
            break;
        case Node::NUM:
            if (color) std::cout << C_NUM;
            std::cout << n.value;
            if (color) std::cout << C_RESET;
            std::cout << '\n';
            break;
        case Node::BOOL:
            if (color) std::cout << C_BOOL;
            std::cout << n.value;
            if (color) std::cout << C_RESET;
            std::cout << '\n';
            break;
        case Node::NUL:
            if (color) std::cout << C_NULL;
            std::cout << "null";
            if (color) std::cout << C_RESET;
            std::cout << '\n';
            break;
        case Node::ARR: {
            std::cout << "[array, " << n.arr.size() << " items]\n";
            std::string childPrefix = prefix + (label.empty() ? "" : (last ? "    " : "|   "));
            for (size_t i=0;i<n.arr.size();i++) {
                tree(n.arr[i], childPrefix, i+1==n.arr.size(), "[" + std::to_string(i) + "]");
            }
            break;
        }
        case Node::OBJ: {
            std::cout << "{object, " << n.obj.size() << " keys}\n";
            std::string childPrefix = prefix + (label.empty() ? "" : (last ? "    " : "|   "));
            for (size_t i=0;i<n.obj.size();i++) {
                tree(n.obj[i].second, childPrefix, i+1==n.obj.size(), n.obj[i].first);
            }
            break;
        }
    }
}

static std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static void printUsage() {
    std::cerr << "json-format: pretty-print JSON (or ASCII tree)\n"
              << "Usage: json-format [file] [--indent N] [--compact] [--tree] [--color]\n"
              << "  file      read from file (default: stdin)\n"
              << "  --indent  spaces per level (default 2)\n"
              << "  --compact single line\n"
              << "  --tree    render as ASCII tree\n"
              << "  --color   ANSI colors\n";
}

int main(int argc, char** argv) {
    std::string path;
    for (int i=1;i<argc;i++) {
        std::string a=argv[i];
        if (a=="--indent" && i+1<argc) { indent=std::atoi(argv[++i]); if (indent<0) indent=0; }
        else if (a=="--compact") compact=true;
        else if (a=="--tree") treeMode=true;
        else if (a=="--color") color=true;
        else if (a=="-h"||a=="--help") { printUsage(); return 0; }
        else path=a;
    }
    if (color) enableVT();

    std::string src;
    if (path.empty()) {
        std::ostringstream ss; ss << std::cin.rdbuf(); src=ss.str();
    } else {
        src=readFile(path);
        if (src.empty()) { std::cerr << "cannot read " << path << "\n"; return 2; }
    }
    if (!tokenize(src)) { std::cerr << "tokenize error\n"; return 1; }

    Node root;
    if (!parseValue(root)) { std::cerr << "parse error\n"; return 1; }
    if (ti<toks.size() && toks[ti].t!=Tok::END) { std::cerr << "trailing data\n"; return 1; }

    if (treeMode) {
        tree(root, "", true, "");
    } else {
        pretty(root, 0);
        if (!compact) std::cout << '\n';
    }
    return 0;
}
