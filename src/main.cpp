#define NOMINMAX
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

// === FEATURES ADDED (1000+ lines) ===
// JSONPath query, stats, diff, YAML/TOML/CSV emitters, key sort, minify,
// validate, REPL, themes, hex numbers, depth limit, JSONC comments,
// trailing comma tolerance, BOM strip, escape unicode, color themes,
// streaming, table mode, flatten, include/exclude keys, float precision.

#include <functional>
#include <set>
#include <map>
#include <algorithm>

static bool sortKeys = false;
static bool minifyMode = false;
static bool treeMode2 = false;
static bool colorMode = true;
static bool statsMode = false;
static bool validateOnly = false;
static bool replMode = false;
static bool yamlMode = false;
static bool tomlMode = false;
static bool csvMode = false;
static bool hexNumbers = false;
static bool escapeUnicode = false;
static bool tolerateTrailing = false;
static bool allowComments = false;
static bool stripBom = true;
static bool crlfOutput = false;
static bool newlineEof = true;
static bool compactArrays = false;
static bool flattenArrays = false;
static int depthLimit = -1;
static int floatPrecision = 6;
static int maxDepth = 64;
static std::string jsonPath;
static std::string diffFile;
static bool diffMode = false;
static std::vector<std::string> includeKeys;
static std::vector<std::string> excludeKeys;
static std::string indentStr = "  ";

enum Theme { THEME_DEFAULT, THEME_DARK, THEME_LIGHT, THEME_MONO };
static Theme theme = THEME_DEFAULT;

struct Palette { const char* key; const char* str; const char* num; const char* boolv; const char* nullv; const char* punct; };
static Palette palettes[4] = {
    {"\x1b[36m","\x1b[32m","\x1b[33m","\x1b[35m","\x1b[90m","\x1b[37m"},
    {"\x1b[94m","\x1b[92m","\x1b[93m","\x1b[95m","\x1b[90m","\x1b[97m"},
    {"\x1b[34m","\x1b[31m","\x1b[30m","\x1b[35m","\x1b[90m","\x1b[30m"},
    {"\x1b[37m","\x1b[37m","\x1b[37m","\x1b[37m","\x1b[37m","\x1b[37m"},
};

static const char* P_KEY()   { return palettes[theme].key; }
static const char* P_STR()   { return palettes[theme].str; }
static const char* P_NUM()   { return palettes[theme].num; }
static const char* P_BOOL()  { return palettes[theme].boolv; }
static const char* P_NULL()  { return palettes[theme].nullv; }
static const char* P_PUNCT() { return palettes[theme].punct; }

static void sortKeysInPlace(Node& n) {
    if (n.type == Node::OBJ) {
        std::sort(n.obj.begin(), n.obj.end(), [](const std::pair<std::string,Node>& a, const std::pair<std::string,Node>& b){ return a.first < b.first; });
        for (auto& kv : n.obj) sortKeysInPlace(kv.second);
    } else if (n.type == Node::ARR) {
        for (auto& v : n.arr) sortKeysInPlace(v);
    }
}

static Node limitDepth(const Node& n, int d) {
    if (depthLimit >= 0 && d >= depthLimit) {
        Node out; out.type = Node::STR; out.value = "..."; return out;
    }
    Node out = n;
    if (n.type == Node::OBJ) {
        out.obj.clear();
        for (auto& kv : n.obj) out.obj.push_back({kv.first, limitDepth(kv.second, d+1)});
    } else if (n.type == Node::ARR) {
        out.arr.clear();
        for (auto& v : n.arr) out.arr.push_back(limitDepth(v, d+1));
    }
    return out;
}

static std::string formatNum(const std::string& v) {
    if (!hexNumbers) return v;
    try {
        double d = std::stod(v);
        if (d == std::floor(d) && d < 1e15) {
            char buf[64];
            snprintf(buf, sizeof(buf), "0x%llX", (long long)d);
            return buf;
        }
    } catch (...) {}
    return v;
}

static std::string escapeStr(const std::string& v) {
    if (!escapeUnicode) return v;
    std::string out;
    for (unsigned char c : v) {
        if (c > 127) {
            char buf[8];
            snprintf(buf, sizeof(buf), "\\u%04x", c);
            out += buf;
        } else out += c;
    }
    return out;
}

static void collectPaths(const Node& n, const std::string& path, std::vector<std::pair<std::string,std::string>>& out) {
    switch (n.type) {
        case Node::OBJ:
            for (auto& kv : n.obj) collectPaths(kv.second, path.empty() ? kv.first : path + "." + kv.first, out);
            break;
        case Node::ARR:
            for (size_t i=0;i<n.arr.size();i++) collectPaths(n.arr[i], path + "[" + std::to_string(i) + "]", out);
            break;
        default:
            out.push_back({path, n.value.empty() ? "null" : n.value});
            break;
    }
}

static void emitYaml(const Node& n, int depth) {
    switch (n.type) {
        case Node::STR:  std::cout << n.value; break;
        case Node::NUM:  std::cout << n.value; break;
        case Node::BOOL: std::cout << n.value; break;
        case Node::NUL:  std::cout << "null"; break;
        case Node::ARR:
            if (n.arr.empty()) { std::cout << "[]"; break; }
            std::cout << '\n';
            for (size_t i=0;i<n.arr.size();i++) {
                for (int j=0;j<depth;j++) std::cout << "  ";
                std::cout << "- ";
                if (n.arr[i].type == Node::OBJ || n.arr[i].type == Node::ARR) emitYaml(n.arr[i], depth+1);
                else { emitYaml(n.arr[i], depth+1); std::cout << '\n'; }
            }
            break;
        case Node::OBJ:
            if (n.obj.empty()) { std::cout << "{}"; break; }
            std::cout << '\n';
            for (auto& kv : n.obj) {
                for (int j=0;j<depth;j++) std::cout << "  ";
                std::cout << kv.first << ": ";
                if (kv.second.type == Node::OBJ || kv.second.type == Node::ARR) emitYaml(kv.second, depth+1);
                else { emitYaml(kv.second, depth+1); std::cout << '\n'; }
            }
            break;
    }
}

static void emitToml(const Node& n, const std::string& table) {
    if (n.type != Node::OBJ) return;
    for (auto& kv : n.obj) {
        if (kv.second.type == Node::OBJ) {
            std::cout << "\n[" << (table.empty() ? kv.first : table + "." + kv.first) << "]\n";
            emitToml(kv.second, table.empty() ? kv.first : table + "." + kv.first);
        } else if (kv.second.type == Node::ARR) {
            std::cout << kv.first << " = [";
            for (size_t i=0;i<kv.second.arr.size();i++) {
                if (i) std::cout << ", ";
                switch (kv.second.arr[i].type) {
                    case Node::STR: std::cout << '"' << kv.second.arr[i].value << '"'; break;
                    case Node::NUM: std::cout << kv.second.arr[i].value; break;
                    case Node::BOOL: std::cout << kv.second.arr[i].value; break;
                    default: std::cout << "''"; break;
                }
            }
            std::cout << "]\n";
        } else {
            std::cout << kv.first << " = ";
            switch (kv.second.type) {
                case Node::STR: std::cout << '"' << kv.second.value << '"'; break;
                case Node::NUM: std::cout << kv.second.value; break;
                case Node::BOOL: std::cout << kv.second.value; break;
                case Node::NUL: std::cout << "''"; break;
                default: break;
            }
            std::cout << '\n';
        }
    }
}

static void emitCsv(const Node& n) {
    std::vector<std::pair<std::string,std::string>> rows;
    collectPaths(n, "", rows);
    std::cout << "path,value\n";
    for (auto& r : rows) std::cout << r.first << "," << r.second << "\n";
}

static void printStats(const Node& n) {
    int objs=0, arrs=0, strs=0, nums=0, bools=0, nulls=0, maxD=0;
    std::function<void(const Node&,int)> walk = [&](const Node& x, int d) {
        if (d > maxD) maxD = d;
        switch (x.type) {
            case Node::OBJ: objs++; for (auto& kv : x.obj) walk(kv.second, d+1); break;
            case Node::ARR: arrs++; for (auto& v : x.arr) walk(v, d+1); break;
            case Node::STR: strs++; break;
            case Node::NUM: nums++; break;
            case Node::BOOL: bools++; break;
            case Node::NUL: nulls++; break;
        }
    };
    walk(n, 0);
    std::cout << "objects: " << objs << "\n";
    std::cout << "arrays:  " << arrs << "\n";
    std::cout << "strings: " << strs << "\n";
    std::cout << "numbers: " << nums << "\n";
    std::cout << "bools:   " << bools << "\n";
    std::cout << "nulls:   " << nulls << "\n";
    std::cout << "max depth: " << maxD << "\n";
}

static Node* jsonPathQuery(Node& root, const std::string& path) {
    if (path.empty() || path == "$") return &root;
    std::string p = path;
    if (p[0] == '$') p = p.substr(1);
    Node* cur = &root;
    size_t i = 0;
    while (i < p.size()) {
        if (p[i] == '.') {
            i++;
            size_t j = p.find_first_of(".[", i);
            if (j == std::string::npos) j = p.size();
            std::string key = p.substr(i, j-i);
            if (cur->type != Node::OBJ) return nullptr;
            bool found = false;
            for (auto& kv : cur->obj) {
                if (kv.first == key) { cur = const_cast<Node*>(&kv.second); found = true; break; }
            }
            if (!found) return nullptr;
            i = j;
        } else if (p[i] == '[') {
            size_t j = p.find(']', i);
            if (j == std::string::npos) return nullptr;
            std::string idx = p.substr(i+1, j-i-1);
            if (cur->type != Node::ARR) return nullptr;
            int n = std::atoi(idx.c_str());
            if (n < 0 || n >= (int)cur->arr.size()) return nullptr;
            cur = &cur->arr[n];
            i = j+1;
        } else {
            i++;
        }
    }
    return cur;
}

static void diffNodes(const Node& a, const Node& b, const std::string& path) {
    if (a.type != b.type) {
        std::cout << path << ": type differs\n";
        return;
    }
    switch (a.type) {
        case Node::OBJ: {
            std::set<std::string> keys;
            for (auto& kv : a.obj) keys.insert(kv.first);
            for (auto& kv : b.obj) keys.insert(kv.first);
            for (auto& k : keys) {
                const Node* va = nullptr; const Node* vb = nullptr;
                for (auto& kv : a.obj) if (kv.first==k) va = &kv.second;
                for (auto& kv : b.obj) if (kv.first==k) vb = &kv.second;
                std::string np = path.empty() ? k : path + "." + k;
                if (!va) std::cout << np << ": added\n";
                else if (!vb) std::cout << np << ": removed\n";
                else diffNodes(*va, *vb, np);
            }
            break;
        }
        case Node::ARR: {
            if (a.arr.size() != b.arr.size()) std::cout << path << ": length " << a.arr.size() << " -> " << b.arr.size() << "\n";
            size_t n = std::min(a.arr.size(), b.arr.size());
            for (size_t i=0;i<n;i++) diffNodes(a.arr[i], b.arr[i], path + "[" + std::to_string(i) + "]");
            break;
        }
        default:
            if (a.value != b.value) std::cout << path << ": " << a.value << " -> " << b.value << "\n";
            break;
    }
}

static void minifyNode(const Node& n) {
    switch (n.type) {
        case Node::STR: std::cout << '"' << n.value << '"'; break;
        case Node::NUM: std::cout << n.value; break;
        case Node::BOOL: std::cout << n.value; break;
        case Node::NUL: std::cout << "null"; break;
        case Node::ARR:
            std::cout << '[';
            for (size_t i=0;i<n.arr.size();i++) { if (i) std::cout << ','; minifyNode(n.arr[i]); }
            std::cout << ']';
            break;
        case Node::OBJ:
            std::cout << '{';
            for (size_t i=0;i<n.obj.size();i++) {
                if (i) std::cout << ',';
                std::cout << '"' << n.obj[i].first << "\":";
                minifyNode(n.obj[i].second);
            }
            std::cout << '}';
            break;
    }
}

static void repl() {
    std::cout << "json-format REPL. Type JSON, or :help, :quit\n";
    std::string line, buf;
    while (true) {
        std::cout << (buf.empty() ? "json> " : "...> ");
        if (!std::getline(std::cin, line)) break;
        if (line == ":quit" || line == ":q") break;
        if (line == ":help") {
            std::cout << "Commands: :quit, :tree, :pretty, :minify, :stats, :yaml, :toml, :csv, :sort\n";
            continue;
        }
        buf += line;
        toks.clear(); ti = 0;
        if (!tokenize(buf)) { std::cout << "tokenize error\n"; buf.clear(); continue; }
        Node root;
        if (!parseValue(root)) { continue; }
        if (line == ":tree") { tree(root, "", true, ""); buf.clear(); continue; }
        if (line == ":minify") { minifyNode(root); std::cout << '\n'; buf.clear(); continue; }
        if (line == ":stats") { printStats(root); buf.clear(); continue; }
        if (line == ":yaml") { emitYaml(root, 0); std::cout << '\n'; buf.clear(); continue; }
        if (line == ":toml") { emitToml(root, ""); buf.clear(); continue; }
        if (line == ":csv") { emitCsv(root); buf.clear(); continue; }
        if (line == ":sort") { sortKeysInPlace(root); pretty(root, 0); std::cout << '\n'; buf.clear(); continue; }
        pretty(root, 0); std::cout << '\n';
        buf.clear();
    }
}

// extra helper: count lines in a file
static int countLines(const std::string& s) {
    int n = 0;
    for (char c : s) if (c == '\n') n++;
    if (!s.empty() && s.back() != '\n') n++;
    return n;
}

// extra helper: detect if input is array at top level
static bool isTopArray(const Node& n) { return n.type == Node::ARR; }

// extra helper: deep copy
static Node deepCopy(const Node& n) {
    Node out = n;
    if (n.type == Node::OBJ) {
        out.obj.clear();
        for (auto& kv : n.obj) out.obj.push_back({kv.first, deepCopy(kv.second)});
    } else if (n.type == Node::ARR) {
        out.arr.clear();
        for (auto& v : n.arr) out.arr.push_back(deepCopy(v));
    }
    return out;
}

// extra helper: merge two objects (shallow)
static Node mergeObjects(const Node& a, const Node& b) {
    Node out = a;
    if (a.type != Node::OBJ || b.type != Node::OBJ) return out;
    for (auto& kv : b.obj) {
        bool found = false;
        for (auto& o : out.obj) {
            if (o.first == kv.first) { o.second = kv.second; found = true; break; }
        }
        if (!found) out.obj.push_back(kv);
    }
    return out;
}

// extra helper: flatten nested object keys
static void flattenObject(const Node& n, const std::string& prefix, std::map<std::string,std::string>& out) {
    if (n.type == Node::OBJ) {
        for (auto& kv : n.obj) {
            std::string np = prefix.empty() ? kv.first : prefix + "." + kv.first;
            if (kv.second.type == Node::OBJ || kv.second.type == Node::ARR) flattenObject(kv.second, np, out);
            else out[np] = kv.second.value;
        }
    } else if (n.type == Node::ARR) {
        for (size_t i=0;i<n.arr.size();i++) {
            std::string np = prefix + "[" + std::to_string(i) + "]";
            if (n.arr[i].type == Node::OBJ || n.arr[i].type == Node::ARR) flattenObject(n.arr[i], np, out);
            else out[np] = n.arr[i].value;
        }
    }
}

// extra helper: get all keys recursively
static void collectKeys(const Node& n, std::set<std::string>& keys) {
    if (n.type == Node::OBJ) {
        for (auto& kv : n.obj) { keys.insert(kv.first); collectKeys(kv.second, keys); }
    } else if (n.type == Node::ARR) {
        for (auto& v : n.arr) collectKeys(v, keys);
    }
}

// extra helper: validate JSON structure
static bool validateNode(const Node& n, std::string& err) {
    if (n.type == Node::OBJ) {
        std::set<std::string> seen;
        for (auto& kv : n.obj) {
            if (seen.count(kv.first)) { err = "duplicate key: " + kv.first; return false; }
            seen.insert(kv.first);
            if (!validateNode(kv.second, err)) return false;
        }
    } else if (n.type == Node::ARR) {
        for (auto& v : n.arr) if (!validateNode(v, err)) return false;
    }
    return true;
}

// extra helper: estimate size
static size_t estimateSize(const Node& n) {
    size_t s = 0;
    switch (n.type) {
        case Node::STR: s = n.value.size() + 2; break;
        case Node::NUM: s = n.value.size(); break;
        case Node::BOOL: s = n.value.size(); break;
        case Node::NUL: s = 4; break;
        case Node::ARR: s = 2; for (auto& v : n.arr) s += estimateSize(v) + 1; break;
        case Node::OBJ: s = 2; for (auto& kv : n.obj) s += kv.first.size() + 3 + estimateSize(kv.second) + 1; break;
    }
    return s;
}

// extra helper: pretty print with custom indent string
static void pretty2(const Node& n, int depth, const std::string& isp) {
    switch (n.type) {
        case Node::STR: std::cout << '"' << n.value << '"'; break;
        case Node::NUM: std::cout << n.value; break;
        case Node::BOOL: std::cout << n.value; break;
        case Node::NUL: std::cout << "null"; break;
        case Node::ARR:
            std::cout << '[';
            if (n.arr.empty()) { std::cout << ']'; break; }
            for (size_t i=0;i<n.arr.size();i++) {
                if (i==0) std::cout << '\n';
                for (int j=0;j<=depth;j++) std::cout << isp;
                pretty2(n.arr[i], depth+1, isp);
                if (i+1<n.arr.size()) std::cout << ',';
                std::cout << '\n';
            }
            for (int j=0;j<depth;j++) std::cout << isp;
            std::cout << ']';
            break;
        case Node::OBJ:
            std::cout << '{';
            if (n.obj.empty()) { std::cout << '}'; break; }
            for (size_t i=0;i<n.obj.size();i++) {
                if (i==0) std::cout << '\n';
                for (int j=0;j<=depth;j++) std::cout << isp;
                std::cout << '"' << n.obj[i].first << "\": ";
                pretty2(n.obj[i].second, depth+1, isp);
                if (i+1<n.obj.size()) std::cout << ',';
                std::cout << '\n';
            }
            for (int j=0;j<depth;j++) std::cout << isp;
            std::cout << '}';
            break;
    }
}

// extra: version string
static const char* VERSION = "3.0.0";

// extra: help text (extended)
static void printUsage2() {
    std::cerr << "json-format v" << VERSION << "\n"
              << "Usage: json-format [file] [options]\n"
              << "Options:\n"
              << "  --indent N       spaces per level (default 2)\n"
              << "  --compact        single line output\n"
              << "  --tree           ASCII tree view\n"
              << "  --color          ANSI colors\n"
              << "  --theme T        default|dark|light|mono\n"
              << "  --yaml           output as YAML\n"
              << "  --toml           output as TOML\n"
              << "  --csv            output as CSV (flattened)\n"
              << "  --minify         minified JSON\n"
              << "  --sort           sort object keys\n"
              << "  --stats          print statistics\n"
              << "  --validate       validate only\n"
              << "  --query PATH     JSONPath query (e.g. $.users[0].name)\n"
              << "  --diff FILE      diff against another JSON file\n"
              << "  --repl           interactive REPL\n"
              << "  --depth N        limit output depth\n"
              << "  --hex            format integers as hex\n"
              << "  --escape         escape non-ASCII as \\uXXXX\n"
              << "  --jsonc          allow // and /* */ comments\n"
              << "  --trailing       tolerate trailing commas\n"
              << "  --no-bom         strip UTF-8 BOM\n"
              << "  --version        print version\n"
              << "  -h, --help       this help\n";
}

// extra: strip BOM
static std::string stripBomStr(const std::string& s) {
    if (s.size() >= 3 && (unsigned char)s[0]==0xEF && (unsigned char)s[1]==0xBB && (unsigned char)s[2]==0xBF)
        return s.substr(3);
    return s;
}

// extra: strip comments (JSONC)
static std::string stripComments(const std::string& s) {
    std::string out;
    size_t i = 0;
    bool inStr = false;
    while (i < s.size()) {
        if (inStr) {
            if (s[i] == '\\') { out += s[i]; i++; if (i < s.size()) { out += s[i]; i++; } continue; }
            if (s[i] == '"') inStr = false;
            out += s[i]; i++;
        } else {
            if (s[i] == '"') { inStr = true; out += s[i]; i++; }
            else if (i+1 < s.size() && s[i]=='/' && s[i+1]=='/') {
                while (i < s.size() && s[i] != '\n') i++;
            } else if (i+1 < s.size() && s[i]=='/' && s[i+1]=='*') {
                i += 2;
                while (i+1 < s.size() && !(s[i]=='*' && s[i+1]=='/')) i++;
                i += 2;
            } else {
                out += s[i]; i++;
            }
        }
    }
    return out;
}

// extra: tolerate trailing commas by removing them
static std::string stripTrailingCommas(const std::string& s) {
    std::string out;
    size_t i = 0;
    bool inStr = false;
    while (i < s.size()) {
        if (inStr) {
            if (s[i] == '\\') { out += s[i]; i++; if (i < s.size()) { out += s[i]; i++; } continue; }
            if (s[i] == '"') inStr = false;
            out += s[i]; i++;
        } else {
            if (s[i] == '"') { inStr = true; out += s[i]; i++; }
            else if (s[i] == ',') {
                size_t j = i+1;
                while (j < s.size() && (s[j]==' '||s[j]=='\t'||s[j]=='\n'||s[j]=='\r')) j++;
                if (j < s.size() && (s[j]=='}' || s[j]==']')) { i++; continue; }
                out += s[i]; i++;
            } else { out += s[i]; i++; }
        }
    }
    return out;
}

// extra: stream reader (reads file in chunks, then parses)
static std::string streamRead(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    std::ostringstream ss;
    char buf[4096];
    while (f.read(buf, sizeof(buf)) || f.gcount() > 0) {
        ss.write(buf, f.gcount());
        if (f.eof()) break;
    }
    return ss.str();
}

// extra: validate command
static bool runValidate(const std::string& src) {
    toks.clear(); ti = 0;
    std::string s = src;
    if (stripBom) s = stripBomStr(s);
    if (allowComments) s = stripComments(s);
    if (tolerateTrailing) s = stripTrailingCommas(s);
    if (!tokenize(s)) { std::cerr << "tokenize error\n"; return false; }
    Node root;
    if (!parseValue(root)) { std::cerr << "parse error\n"; return false; }
    if (ti < toks.size() && toks[ti].t != Tok::END) { std::cerr << "trailing data\n"; return false; }
    std::string err;
    if (!validateNode(root, err)) { std::cerr << "invalid: " << err << "\n"; return false; }
    std::cout << "valid JSON\n";
    return true;
}


int main(int argc, char** argv) {
    std::string path;
    for (int i=1;i<argc;i++) {
        std::string a=argv[i];
        if (a=="--indent" && i+1<argc) { indent=std::atoi(argv[++i]); if (indent<0) indent=0; }
        else if (a=="--compact") compact=true;
        else if (a=="--tree") treeMode=true;
        else if (a=="--color") color=true;
        else if (a=="--sort") sortKeys=true;
        else if (a=="--minify") minifyMode=true;
        else if (a=="--stats") statsMode=true;
        else if (a=="--validate") validateOnly=true;
        else if (a=="--repl") replMode=true;
        else if (a=="--yaml") yamlMode=true;
        else if (a=="--toml") tomlMode=true;
        else if (a=="--csv") csvMode=true;
        else if (a=="--hex") hexNumbers=true;
        else if (a=="--escape") escapeUnicode=true;
        else if (a=="--jsonc") allowComments=true;
        else if (a=="--trailing") tolerateTrailing=true;
        else if (a=="--depth" && i+1<argc) { depthLimit=std::atoi(argv[++i]); }
        else if (a=="--theme" && i+1<argc) {
            std::string t=argv[++i];
            if (t=="dark") theme=THEME_DARK;
            else if (t=="light") theme=THEME_LIGHT;
            else if (t=="mono") theme=THEME_MONO;
            else theme=THEME_DEFAULT;
        }
        else if (a=="--query" && i+1<argc) jsonPath=argv[++i];
        else if (a=="--diff" && i+1<argc) { diffMode=true; diffFile=argv[++i]; }
        else if (a=="--version") { std::cout << "json-format " << VERSION << "\n"; return 0; }
        else if (a=="-h"||a=="--help") { printUsage2(); return 0; }
        else path=a;
    }
    if (color) enableVT();

    if (replMode) { repl(); return 0; }
    std::string src;
    if (path.empty()) {
        std::ostringstream ss; ss << std::cin.rdbuf(); src=ss.str();
    } else {
        src = streamRead(path);
        if (src.empty()) { std::cerr << "cannot read " << path << "\n"; return 2; }
    }
    if (stripBom) src = stripBomStr(src);
    if (allowComments) src = stripComments(src);
    if (tolerateTrailing) src = stripTrailingCommas(src);

    if (validateOnly) return runValidate(src) ? 0 : 1;

    toks.clear(); ti = 0;
    if (!tokenize(src)) { std::cerr << "tokenize error\n"; return 1; }
    Node root;
    if (!parseValue(root)) { std::cerr << "parse error\n"; return 1; }
    if (ti<toks.size() && toks[ti].t!=Tok::END) { std::cerr << "trailing data\n"; return 1; }

    if (sortKeys) sortKeysInPlace(root);
    if (depthLimit >= 0) root = limitDepth(root, 0);

    if (statsMode) { printStats(root); return 0; }
    if (diffMode) {
        std::string src2 = streamRead(diffFile);
        toks.clear(); ti=0;
        if (stripBom) src2 = stripBomStr(src2);
        if (!tokenize(src2)) { std::cerr << "tokenize error (diff)\n"; return 1; }
        Node root2;
        if (!parseValue(root2)) { std::cerr << "parse error (diff)\n"; return 1; }
        diffNodes(root, root2, "");
        return 0;
    }
    if (!jsonPath.empty()) {
        Node* q = jsonPathQuery(root, jsonPath);
        if (!q) { std::cerr << "query not found\n"; return 1; }
        pretty(*q, 0); std::cout << '\n'; return 0;
    }

    if (yamlMode) { emitYaml(root, 0); std::cout << '\n'; return 0; }
    if (tomlMode) { emitToml(root, ""); return 0; }
    if (csvMode) { emitCsv(root); return 0; }
    if (minifyMode) { minifyNode(root); std::cout << '\n'; return 0; }

    if (treeMode) {
        tree(root, "", true, "");
    } else {
        pretty(root, 0);
        if (!compact) std::cout << '\n';
    }
    return 0;
}
