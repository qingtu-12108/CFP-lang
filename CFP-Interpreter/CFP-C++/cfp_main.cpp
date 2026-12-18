#include "cfp_main.h"

/* ============================================================
   1. 值类型实现
   ============================================================ */

/* 按 Python 的方式输出浮点：最短且能原样读回的写法 */
static string fmt_double(double x) {
    if (std::isnan(x)) return "nan";
    if (std::isinf(x)) return x > 0 ? "inf" : "-inf";
    if (x == 0.0) return std::signbit(x) ? "-0.0" : "0.0";

    string best;
    for (int prec = 1; prec <= 17; prec++) {
        char buf[80];
        snprintf(buf, sizeof(buf), "%.*g", prec, x);
        if (strtod(buf, nullptr) == x) { best = buf; break; }
    }
    if (best.empty()) {
        char buf[80];
        snprintf(buf, sizeof(buf), "%.17g", x);
        best = buf;
    }
    if (best.find('.') == string::npos && best.find('e') == string::npos) best += ".0";
    return best;
}

CfpValue CfpValue::Nil() { CfpValue v; v.data = monostate{}; return v; }
CfpValue CfpValue::Int(long long x) { CfpValue v; v.data = x; return v; }
CfpValue CfpValue::Float(double x) { CfpValue v; v.data = x; return v; }
CfpValue CfpValue::Bool(bool x) { CfpValue v; v.data = x; return v; }
CfpValue CfpValue::Str(const string &x) { CfpValue v; v.data = x; return v; }

CfpValue CfpValue::List(const vector<CfpValue> &items) {
    auto p = make_shared<CfpList>();
    p->items = items;
    CfpValue v;
    v.data = p;
    return v;
}

CfpValue CfpValue::ListPtr(const CfpListPtr &p) {
    CfpValue v;
    v.data = p;
    return v;
}

bool CfpValue::is_nil() const { return holds_alternative<monostate>(data); }
bool CfpValue::is_int() const { return holds_alternative<long long>(data); }
bool CfpValue::is_float() const { return holds_alternative<double>(data); }
bool CfpValue::is_bool() const { return holds_alternative<bool>(data); }
bool CfpValue::is_str() const { return holds_alternative<string>(data); }
bool CfpValue::is_list() const { return holds_alternative<CfpListPtr>(data); }
bool CfpValue::is_number() const { return is_int() || is_float() || is_bool(); }

long long CfpValue::as_int() const { return get<long long>(data); }
double CfpValue::as_float() const {
    if (is_int()) return (double)get<long long>(data);
    if (is_bool()) return get<bool>(data) ? 1.0 : 0.0;
    if (is_float()) return get<double>(data);
    return 0.0;
}
bool CfpValue::as_bool() const { return get<bool>(data); }
const string &CfpValue::as_str() const { return get<string>(data); }
CfpListPtr CfpValue::as_list() const { return get<CfpListPtr>(data); }

bool CfpValue::truthy() const {
    if (is_nil()) return false;
    if (is_bool()) return as_bool();
    if (is_int()) return as_int() != 0;
    if (is_float()) return as_float() != 0.0;
    if (is_str()) return !as_str().empty();
    if (is_list()) return !as_list()->items.empty();
    return false;
}

string CfpValue::type_cn() const {
    if (is_nil()) return "空值";
    if (is_int()) return "整数";
    if (is_float()) return "浮点";
    if (is_bool()) return "布尔";
    if (is_str()) return "字符";
    if (is_list()) return "列表";
    return "未知";
}

string CfpValue::to_text() const {
    if (is_nil()) return "空";
    if (is_bool()) return as_bool() ? "真" : "假";
    if (is_float()) {
        double d = as_float();
        if (d == (double)(long long)d && d < 1e16 && d > -1e16)
            return to_string((long long)d);
    }
    if (is_int()) return to_string(as_int());
    if (is_float()) return fmt_double(as_float());
    if (is_str()) return as_str();
    if (is_list()) {
        string r = "[";
        auto p = as_list();
        for (size_t i = 0; i < p->items.size(); i++) {
            if (i) r += ", ";
            r += cfp_py_repr(p->items[i]);
        }
        r += "]";
        return r;
    }
    return "None";
}

string cfp_py_repr(const CfpValue &v) {
    if (v.is_nil()) return "None";
    if (v.is_bool()) return v.as_bool() ? "真" : "假";
    if (v.is_int()) return to_string(v.as_int());
    if (v.is_float()) return fmt_double(v.as_float());
    if (v.is_list()) {
        string r = "[";
        auto p = v.as_list();
        for (size_t i = 0; i < p->items.size(); i++) {
            if (i) r += ", ";
            r += cfp_py_repr(p->items[i]);
        }
        r += "]";
        return r;
    }
    if (v.is_str()) {
        string s = v.as_str();
        string r = "'";
        for (char c : s) {
            if (c == '\\') r += "\\\\";
            else if (c == '\'') r += "\\'";
            else if (c == '\n') r += "\\n";
            else if (c == '\t') r += "\\t";
            else r += c;
        }
        r += "'";
        return r;
    }
    return "None";
}

/* ============================================================
   1.5 画布字号 / 样式（h1~h6、#rrggbb）
   ============================================================ */

int cfp_heading_size(const string &tag) {
    if (tag == "h1") return 48;
    if (tag == "h2") return 36;
    if (tag == "h3") return 28;
    if (tag == "h4") return 24;
    if (tag == "h5") return 20;
    if (tag == "h6") return 16;
    return 24;   /* 正文 */
}

/* 一行占多高：正文 24 -> 30，标题按字号等比放大 */
int cfp_line_step(int size) {
    int step = (int)(size * 1.25 + 0.5);
    return step < 20 ? 20 : step;
}

static bool cfp_hex6(const string &h) {
    if (h.size() != 6) return false;
    for (char c : h) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

/* 去掉一层引号：ASCII 的 " ' 和全角的 “ ” */
static string cfp_strip_quotes(string t) {
    t = cfp_trim(t);
    bool changed = true;
    while (changed) {
        changed = false;
        if (!t.empty() && (t.front() == '"' || t.front() == '\'')) { t.erase(t.begin()); changed = true; }
        else if (cfp_starts_with(t, "\xE2\x80\x9C")) { t.erase(0, 3); changed = true; }
        if (!t.empty() && (t.back() == '"' || t.back() == '\'')) { t.pop_back(); changed = true; }
        else if (cfp_ends_with(t, "\xE2\x80\x9D")) { t.erase(t.size() - 3); changed = true; }
        t = cfp_trim(t);
    }
    return t;
}

/* h1~h6 / 标题1~标题6 -> h1..h6 */
bool cfp_style_tag(const string &raw, string &tag) {
    string t = cfp_strip_quotes(raw);
    if (t.size() == 2 && (t[0] == 'h' || t[0] == 'H') && t[1] >= '1' && t[1] <= '6') {
        tag = string("h") + t[1];
        return true;
    }
    if (cfp_starts_with(t, "标题") && t.size() == string("标题").size() + 1) {
        char d = t.back();
        if (d >= '1' && d <= '6') { tag = string("h") + d; return true; }
    }
    return false;
}

/* #RGB / #RRGGBB（可以带引号） -> #rrggbb */
bool cfp_style_color(const string &raw, string &color) {
    string t = cfp_strip_quotes(raw);
    if (t.size() < 2 || t[0] != '#') return false;
    string h = t.substr(1);
    if (h.size() == 3) {
        if (!cfp_hex6(h + h)) return false;
        color = "#" + string(1, h[0]) + string(1, h[0]) + string(1, h[1]) + string(1, h[1]) + string(1, h[2]) + string(1, h[2]);
        return true;
    }
    if (!cfp_hex6(h)) return false;
    color = "#" + h;
    return true;
}

/* ============================================================
   2. 报错
   ============================================================ */

void Runtime::setv(const string &name, const CfpValue &v) {
    if (!env.count(name)) env_order.push_back(name);
    env[name] = v;
}

void Runtime::err(int ln, const string &cn, const string &en) {
    err_cn.push_back("【语法错误】第" + to_string(ln) + "行：" + cn);
    err_en.push_back("[Syntax Error] Line " + to_string(ln) + ": " + en);
}

void Runtime::rt_err(int ln, const string &cn, const string &en) {
    err_cn.push_back("【运行错误】第" + to_string(ln) + "行：" + cn);
    err_en.push_back("[Runtime Error] Line " + to_string(ln) + ": " + en);
}

/* ============================================================
   3. 字符串 / UTF-8 工具
   ============================================================ */

string cfp_trim(const string &s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

bool cfp_is_ident(const string &s) {
    if (s.empty()) return false;
    for (unsigned char c : s) {
        if (isalnum((int)c) || c == '_' || c >= 0x80) continue;
        return false;
    }
    return true;
}

bool cfp_is_all_digits(const string &s) {
    if (s.empty()) return false;
    for (char c : s)
        if (!isdigit((unsigned char)c)) return false;
    return true;
}

bool cfp_starts_with(const string &s, const string &prefix) {
    if (s.size() < prefix.size()) return false;
    return s.compare(0, prefix.size(), prefix) == 0;
}

bool cfp_ends_with(const string &s, const string &suffix) {
    if (s.size() < suffix.size()) return false;
    return s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

vector<string> cfp_split_top_level(const string &text, char sep) {
    vector<string> out;
    string buf;
    int dep = 0;
    int qmode = 0;
    for (size_t i = 0; i < text.size(); i++) {
        char ch = text[i];
        if (qmode) {
            buf.push_back(ch);
            if ((qmode == 1 && ch == '"') || (qmode == 3 && ch == '\'')) qmode = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            qmode = (ch == '"') ? 1 : 3;
            buf.push_back(ch);
            continue;
        }
        if (ch == '(' || ch == '[' || ch == '{') dep++;
        else if (ch == ')' || ch == ']' || ch == '}') dep--;
        if (ch == sep && dep == 0) {
            out.push_back(buf);
            buf.clear();
            continue;
        }
        buf.push_back(ch);
    }
    out.push_back(buf);
    return out;
}

int cfp_find_top_eq(const string &s) {
    int dep = 0;
    int qmode = 0;
    for (int i = 0; i < (int)s.size(); i++) {
        char ch = s[i];
        if (qmode) {
            if ((qmode == 1 && ch == '"') || (qmode == 3 && ch == '\'')) qmode = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            qmode = (ch == '"') ? 1 : 3;
            continue;
        }
        if (ch == '(' || ch == '[' || ch == '{') { dep++; continue; }
        if (ch == ')' || ch == ']' || ch == '}') { dep--; continue; }
        if (ch == '=' && dep == 0) {
            char prev = i > 0 ? s[i - 1] : '\0';
            char nxt = (i + 1 < (int)s.size()) ? s[i + 1] : '\0';
            if (prev == '<' || prev == '>' || prev == '=' || prev == '!' || nxt == '=') continue;
            return i;
        }
    }
    return -1;
}

static int u8_dec(const string &s, size_t &i) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { i += 1; return (int)c; }
    int cp;
    size_t len;
    if ((c >> 5) == 0x6) { cp = c & 0x1F; len = 2; }
    else if ((c >> 4) == 0xE) { cp = c & 0x0F; len = 3; }
    else if ((c >> 3) == 0x1E) { cp = c & 0x07; len = 4; }
    else { i += 1; return (int)c; }
    if (i + len > s.size()) { i = s.size(); return (int)c; }
    for (size_t k = 1; k < len; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
    i += len;
    return cp;
}

static void u8_app(string &out, int cp) {
    if (cp < 0x80) { out.push_back((char)cp); return; }
    if (cp < 0x800) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
        return;
    }
    if (cp < 0x10000) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
        return;
    }
    out.push_back((char)(0xF0 | (cp >> 18)));
    out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back((char)(0x80 | (cp & 0x3F)));
}

size_t cfp_utf8_len(const string &s) {
    size_t i = 0, n = 0;
    while (i < s.size()) {
        size_t save = i;
        u8_dec(s, i);
        if (i == save) i = save + 1;
        n++;
    }
    return n;
}

/* ============================================================
   4. 预处理：全角转半角 + 注释 + 逻辑符
   ============================================================ */

/* 第一遍：引号外全角 -> 半角，中文引号 -> 英文引号 */
static string width_pass(const string &raw) {
    string out;
    size_t i = 0;
    int qmode = 0;  // 0=无 1=" 2=中文右引号 3='

    while (i < raw.size()) {
        size_t start = i;
        int cp;
        if ((unsigned char)raw[i] >= 0x80) cp = u8_dec(raw, i);
        else { cp = (unsigned char)raw[i]; i++; }

        if (qmode) {
            if (qmode == 1 && cp == '"') { qmode = 0; out.push_back('"'); }
            else if (qmode == 3 && cp == '\'') { qmode = 0; out.push_back('\''); }
            else if (qmode == 2 && cp == 0x201D) { qmode = 0; out.push_back('"'); }
            else out.append(raw, start, i - start);
            continue;
        }

        if (cp == 0x201C) { out.push_back('"'); qmode = 2; continue; }   // “
        if (cp == 0x201D) { out.push_back('"'); continue; }              // ” 落单
        if (cp == '"') { out.push_back('"'); qmode = 1; continue; }
        if (cp == '\'') { out.push_back('\''); qmode = 3; continue; }
        if (cp == 0x3000) { out.push_back(' '); continue; }              // 全角空格
        if (cp >= 0xFF01 && cp <= 0xFF5E) { out.push_back((char)(cp - 0xFEE0)); continue; }

        out.append(raw, start, i - start);
    }
    return out;
}

/* 第二遍：@@ 注释、! && || 逻辑符 */
static string logic_pass(const string &in, bool &in_block, bool &in_long) {
    (void)in_block;   // @@ 按行处理，不跨行；@@@ 长注释靠 in_long 跨行
    string out;
    size_t i = 0;
    int qmode = 0;

    /* 上一行打开了 @@@ 长注释，这行继续吃到 @@@ */
    if (in_long) {
        size_t close = in.find("@@@");
        if (close == string::npos) return "";
        in_long = false;
        i = close + 3;
    }

    while (i < in.size()) {
        char c = in[i];

        if (qmode) {
            out.push_back(c);
            if ((qmode == 1 && c == '"') || (qmode == 3 && c == '\'')) qmode = 0;
            i++;
            continue;
        }
        if (c == '"') { qmode = 1; out.push_back(c); i++; continue; }
        if (c == '\'') { qmode = 3; out.push_back(c); i++; continue; }

        /* @@@...@@@ 长注释（可跨行）；@@内容@@ 块注释（本行闭合）；只有开头 @@ 是行注释 */
        if (c == '@' && i + 2 < in.size() && in[i + 1] == '@' && in[i + 2] == '@') {
            size_t close = in.find("@@@", i + 3);
            if (close != string::npos) {
                i = close + 3;
                continue;
            }
            in_long = true;
            break;
        }
        if (c == '@' && i + 1 < in.size() && in[i + 1] == '@') {
            size_t close = in.find("@@", i + 2);
            if (close != string::npos) {
                i = close + 2;
                continue;
            }
            break;
        }
        if (c == '@') { out.push_back('@'); i++; continue; }

        if (c == '!') {
            if (i + 1 < in.size() && in[i + 1] == '=') { out += "!="; i += 2; continue; }
            out += " not ";
            i++;
            continue;
        }
        if (c == '&') {
            if (i + 1 < in.size() && in[i + 1] == '&') { out += " and "; i += 2; continue; }
            out.push_back('&');
            i++;
            continue;
        }
        if (c == '|') {
            if (i + 1 < in.size() && in[i + 1] == '|') { out += " or "; i += 2; continue; }
            out.push_back('|');
            i++;
            continue;
        }

        out.push_back(c);
        i++;
    }
    return out;
}

/* 英文关键字别名：if -> 如果、else if -> 否则如果、else -> 否则、while -> 循环
   只改行首那个关键字，字符串里的内容不动 */
static string cfp_alias_line(const string &s) {
    string t = s;

    auto kw_at = [&](const char *kw) -> bool {
        string k(kw);
        if (t.compare(0, k.size(), k) != 0) return false;
        if (t.size() == k.size()) return true;
        char nx = t[k.size()];
        return nx == '(' || nx == ' ' || nx == '\t';
    };

    if (kw_at("else")) {
        string rest = cfp_trim(t.substr(4));
        if (cfp_starts_with(rest, "if(") || cfp_starts_with(rest, "if (")) {
            size_t p = rest.find('(');
            return "否则如果" + rest.substr(p);
        }
        if (cfp_starts_with(rest, "{")) rest = cfp_trim(rest.substr(1));
        if (rest.empty() || rest == "{") return "否则";
        if (!rest.empty() && rest[0] == '(') return "否则" + rest;
        return t;
    }
    if (kw_at("if")) {
        string rest = cfp_trim(t.substr(2));
        if (rest.empty()) return "如果";
        if (rest[0] == '(') return "如果" + rest;
        return t;
    }
    if (kw_at("while")) {
        string rest = cfp_trim(t.substr(5));
        if (rest.empty()) return "循环";
        if (rest[0] == '(') return "循环" + rest;
        return t;
    }
    return t;
}

vector<pair<string, int>> cfp_preprocess(const string &code) {
    vector<pair<string, int>> res;
    bool in_block = false;
    bool in_long = false;

    string text = code;
    // 去 BOM
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        text = text.substr(3);

    stringstream ss(text);
    string raw;
    int ln = 0;
    while (getline(ss, raw)) {
        ln++;
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        string half = width_pass(raw);
        string fin = logic_pass(half, in_block, in_long);
        res.emplace_back(cfp_alias_line(cfp_trim(fin)), ln);
    }
    return res;
}

/* ============================================================
   5. 按大括号建树
   ============================================================ */

struct Seg {
    int kind;   // 0=code 1=open 2=close
    string val;
};

static vector<Seg> split_segments(const string &line) {
    vector<Seg> segs;
    string buf;
    int qmode = 0;

    for (size_t i = 0; i < line.size(); i++) {
        char ch = line[i];
        if (qmode) {
            buf.push_back(ch);
            if ((qmode == 1 && ch == '"') || (qmode == 3 && ch == '\'')) qmode = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            qmode = (ch == '"') ? 1 : 3;
            buf.push_back(ch);
            continue;
        }
        if (ch == '{') {
            string t = cfp_trim(buf);
            if (!t.empty()) segs.push_back({0, t});
            buf.clear();
            segs.push_back({1, ""});
            continue;
        }
        if (ch == '}') {
            string t = cfp_trim(buf);
            if (!t.empty()) segs.push_back({0, t});
            buf.clear();
            segs.push_back({2, ""});
            continue;
        }
        buf.push_back(ch);
    }
    string t = cfp_trim(buf);
    if (!t.empty()) segs.push_back({0, t});
    return segs;
}

vector<TreeNodePtr> cfp_build_tree(const vector<pair<string, int>> &lines, Runtime &rt) {
    vector<TreeNodePtr> root;
    vector<vector<TreeNodePtr> *> stack;
    vector<int> header_lns;
    vector<TreeNodePtr> *cur = &root;

    for (size_t k = 0; k < lines.size(); k++) {
        const string &text = lines[k].first;
        int ln = lines[k].second;

        for (const Seg &seg : split_segments(text)) {
            if (seg.kind == 0) {
                auto nd = make_shared<TreeNode>();
                nd->is_block = false;
                nd->code = seg.val;
                nd->ln = ln;
                cur->push_back(nd);
            } else if (seg.kind == 1) {
                auto blk = make_shared<TreeNode>();
                blk->is_block = true;
                blk->ln = ln;
                if (!cur->empty() && !cur->back()->is_block) {
                    blk->header = cur->back()->code;
                    blk->header_ln = cur->back()->ln;
                    cur->pop_back();
                }
                cur->push_back(blk);
                stack.push_back(cur);
                header_lns.push_back(blk->header_ln);
                cur = &blk->body;
            } else {
                if (stack.empty()) {
                    rt.err(ln, "多余的右大括号 }", "extra right brace }");
                    continue;
                }
                cur = stack.back();
                stack.pop_back();
                header_lns.pop_back();
            }
        }
    }

    if (!stack.empty()) {
        int ln = header_lns.empty() ? 0 : header_lns.back();
        rt.err(ln, "缺少右大括号 }，代码块没有闭合", "missing closing brace }");
    }
    return root;
}

/* ============================================================
   6. 类型转换
   ============================================================ */

/* 把中文的“整数 变量 a ”转成英文 “variable a ” 用于英文报错 */
static string to_en_where(const string &w) {
    string r = w;
    for (const char *t : {"整数", "浮点", "布尔", "字符", "列表"}) {
        string ty = t;
        if (cfp_starts_with(r, ty)) { r = r.substr(ty.size()); break; }
    }
    r = cfp_trim(r);
    if (cfp_starts_with(r, "变量")) r = "variable" + r.substr(6);
    else if (cfp_starts_with(r, "参数")) r = "parameter" + r.substr(6);
    return cfp_trim(r) + " ";
}

static string en_type(const string &cn) {
    if (cn == "整数") return "integer";
    if (cn == "浮点") return "float";
    if (cn == "布尔") return "boolean";
    if (cn == "字符") return "string";
    if (cn == "列表") return "list";
    if (cn == "空值") return "None";
    return cn;
}

pair<CfpValue, bool> cfp_cast(Runtime &rt, int ln, const string &tname, const CfpValue &v, const string &where) {
    if (tname == "整数") {
        if (v.is_bool()) {
            rt.rt_err(ln, where + "必须是整数，不能是布尔值", to_en_where(where) + "must be integer, not boolean");
            return {CfpValue::Nil(), false};
        }
        if (v.is_int()) return {v, true};
        if (v.is_float()) {
            /* 小数给整数：保留整数位 */
            return {CfpValue::Int((long long)v.as_float()), true};
        }
        rt.rt_err(ln, where + "只能装整数，不能装 " + v.type_cn(), to_en_where(where) + "must be integer, got " + en_type(v.type_cn()));
        return {CfpValue::Nil(), false};
    }
    if (tname == "浮点") {
        if (v.is_bool()) {
            rt.rt_err(ln, where + "要求浮点，但给了布尔值", to_en_where(where) + " expects float, got boolean");
            return {CfpValue::Nil(), false};
        }
        if (v.is_int()) return {CfpValue::Float((double)v.as_int()), true};
        if (v.is_float()) return {v, true};
        rt.rt_err(ln, where + "要求浮点，但类型是 " + v.type_cn(), to_en_where(where) + " expects float, got " + en_type(v.type_cn()));
        return {CfpValue::Nil(), false};
    }
    if (tname == "布尔") {
        if (v.is_bool()) return {v, true};
        if (v.is_int()) {
            long long x = v.as_int();
            if (x == 0 || x == 1) return {CfpValue::Bool(x != 0), true};
        }
        rt.rt_err(ln, where + "要求布尔，只能写 0 / 1 / True / False", to_en_where(where) + " expects boolean, use 0/1/True/False");
        return {CfpValue::Nil(), false};
    }
    if (tname == "字符") {
        if (v.is_str()) return {v, true};
        rt.rt_err(ln, "字符变量必须用引号包住文本，例如 字符 msg = \"你好\"", "char variable needs quoted text");
        return {CfpValue::Nil(), false};
    }
    if (tname == "列表") {
        if (v.is_list()) return {v, true};
        rt.rt_err(ln, where + "要求列表，但类型是 " + v.type_cn(), to_en_where(where) + " expects list, got " + en_type(v.type_cn()));
        return {CfpValue::Nil(), false};
    }
    rt.rt_err(ln, "未知类型 " + tname, "unknown type " + tname);
    return {CfpValue::Nil(), false};
}

/* ============================================================
   7. 运算
   ============================================================ */

static CfpValue arith(Runtime &rt, int ln, const string &op, const CfpValue &a, const CfpValue &b, bool *ok) {
    if (ok) *ok = true;

    // 字符拼接 / 列表拼接
    if (op == "+") {
        if (a.is_str() && b.is_str()) return CfpValue::Str(a.as_str() + b.as_str());
        if (a.is_list() && b.is_list()) {
            vector<CfpValue> items = a.as_list()->items;
            for (auto &x : b.as_list()->items) items.push_back(x);
            return CfpValue::List(items);
        }
    }
    // 重复
    if (op == "*") {
        if (a.is_str() && b.is_int()) {
            string r;
            for (long long k = 0; k < b.as_int(); k++) r += a.as_str();
            return CfpValue::Str(r);
        }
        if (a.is_int() && b.is_str()) {
            string r;
            for (long long k = 0; k < a.as_int(); k++) r += b.as_str();
            return CfpValue::Str(r);
        }
        if (a.is_list() && b.is_int()) {
            vector<CfpValue> items;
            for (long long k = 0; k < b.as_int(); k++)
                for (auto &x : a.as_list()->items) items.push_back(x);
            return CfpValue::List(items);
        }
    }

    if (a.is_nil() || b.is_nil()) {
        if (ok) *ok = false;
        return CfpValue::Nil();
    }

    if (!a.is_number() || !b.is_number()) {
        rt.rt_err(ln, "运算类型不匹配：" + a.type_cn() + " 和 " + b.type_cn() + " 不能做 " + op + " 运算",
                  "type mismatch: " + en_type(a.type_cn()) + " and " + en_type(b.type_cn()));
        if (ok) *ok = false;
        return CfpValue::Nil();
    }

    bool all_int = a.is_int() && b.is_int();

    if (op == "/") {
        double y = b.as_float();
        if (y == 0.0) {
            rt.rt_err(ln, "除数不能为 0", "division by zero");
            if (ok) *ok = false;
            return CfpValue::Nil();
        }
        /* 整数 ÷ 整数：除得尽给整数，除不尽给小数 */
        if (all_int) {
            long long x = a.as_int(), yy = b.as_int();
            if (x % yy == 0) return CfpValue::Int(x / yy);
        }
        return CfpValue::Float(a.as_float() / y);
    }
    if (op == "//") {
        double y = b.as_float();
        if (y == 0.0) {
            rt.rt_err(ln, "除数不能为 0", "division by zero");
            if (ok) *ok = false;
            return CfpValue::Nil();
        }
        if (all_int) {
            long long x = a.as_int(), yy = b.as_int();
            long long q = x / yy;
            if ((x % yy != 0) && ((x < 0) != (yy < 0))) q--;
            return CfpValue::Int(q);
        }
        return CfpValue::Float(floor(a.as_float() / y));
    }
    if (op == "%") {
        if (b.as_float() == 0.0) {
            rt.rt_err(ln, "除数不能为 0", "division by zero");
            if (ok) *ok = false;
            return CfpValue::Nil();
        }
        if (all_int) {
            long long x = a.as_int(), yy = b.as_int();
            long long r = x % yy;
            if (r != 0 && ((r < 0) != (yy < 0))) r += yy;
            return CfpValue::Int(r);
        }
        double x = a.as_float(), y = b.as_float();
        double r = fmod(x, y);
        if (r != 0 && ((r < 0) != (y < 0))) r += y;
        return CfpValue::Float(r);
    }

    if (all_int) {
        long long x = a.as_int(), y = b.as_int();
        if (op == "+") return CfpValue::Int(x + y);
        if (op == "-") return CfpValue::Int(x - y);
        if (op == "*") return CfpValue::Int(x * y);
    }
    double x = a.as_float(), y = b.as_float();
    if (op == "+") return CfpValue::Float(x + y);
    if (op == "-") return CfpValue::Float(x - y);
    if (op == "*") return CfpValue::Float(x * y);

    rt.rt_err(ln, "未知运算符 " + op, "unknown operator " + op);
    if (ok) *ok = false;
    return CfpValue::Nil();
}

/* ============================================================
   8. 表达式求值器
   ============================================================ */

static bool ident_byte(unsigned char c) {
    return isalnum((int)c) || c == '_' || c >= 0x80;
}

static const char *BUILTINS[] = {
    "len", "text", "int", "float", "bool", "string", "list", "abs", "min", "max",
    "rnd", "rng", "sum", "ord", "chr", "sort", "rev",
    /* 兼容旧英文名（不建议再用） */
    "str", "real", "BOOL", "char", "round", "range", "sorted", "reversed", nullptr
};

static bool is_builtin_name(const string &n) {
    for (int i = 0; BUILTINS[i]; i++)
        if (n == BUILTINS[i]) return true;
    /* 中文别名 */
    static const char *ALIASES[] = {"长度", "文本", "整数", "浮点", "布尔", "字符",
                                    "绝对值", "最大值", "最小值", "求和", "范围",
                                    "取整", "转列表", "排序", "反转", "转编码", "转字符",
                                    "转文本", "转整数", "转浮点", "转布尔",
                                    "添加", "插入", "删除", "弹出", "倒序", "正序", nullptr};
    for (int i = 0; ALIASES[i]; i++)
        if (n == ALIASES[i]) return true;
    return false;
}

/* ============================================================
   约等于 ~ ：bool < int < float < string，统一升级后严格比较
   ============================================================ */

static string cfp_float_str(double x) {
    char buf[64];
    if (x == (double)(long long)x && fabs(x) < 1e16) {
        snprintf(buf, sizeof(buf), "%lld.0", (long long)x);
        return string(buf);
    }
    snprintf(buf, sizeof(buf), "%.15g", x);
    string t(buf);
    if (t.find('.') == string::npos && t.find('e') == string::npos && t.find('E') == string::npos)
        t += ".0";
    return t;
}

static int cfp_rank(const CfpValue &v) {
    if (v.is_bool()) return 0;
    if (v.is_int()) return 1;
    if (v.is_float()) return 2;
    if (v.is_str()) return 3;
    return -1;      /* 列表 / 空 / 图元：不参与约等于 */
}

static bool cfp_yue(const CfpValue &a, const CfpValue &b) {
    int ra = cfp_rank(a), rb = cfp_rank(b);
    if (ra < 0 || rb < 0) return false;
    if (ra == rb) {
        if (ra == 0) return a.as_bool() == b.as_bool();
        if (ra == 1) return a.as_int() == b.as_int();
        if (ra == 2) return a.as_float() == b.as_float();
        return a.as_str() == b.as_str();
    }
    int t = ra > rb ? ra : rb;
    if (t == 1) {
        long long x = a.is_bool() ? (a.as_bool() ? 1 : 0) : a.as_int();
        long long y = b.is_bool() ? (b.as_bool() ? 1 : 0) : b.as_int();
        return x == y;
    }
    if (t == 2) {
        double x = a.is_bool() ? (a.as_bool() ? 1.0 : 0.0)
                  : a.is_int() ? (double)a.as_int() : a.as_float();
        double y = b.is_bool() ? (b.as_bool() ? 1.0 : 0.0)
                  : b.is_int() ? (double)b.as_int() : b.as_float();
        return x == y;
    }
    auto tos = [](const CfpValue &v) -> string {
        if (v.is_bool()) return v.as_bool() ? "1" : "0";
        if (v.is_int()) return to_string(v.as_int());
        if (v.is_float()) return cfp_float_str(v.as_float());
        return v.as_str();
    };
    return tos(a) == tos(b);
}

class ExprParser {
public:
    Runtime &rt;
    const string &s;
    int ln;
    CfpVarEnv *local;
    size_t p;

    ExprParser(Runtime &r, const string &src, int line, CfpVarEnv *l)
        : rt(r), s(src), ln(line), local(l), p(0) {}

    CfpValue parse() { return parse_or(); }

private:
    bool eof() const { return p >= s.size(); }
    char cc() const { return p < s.size() ? s[p] : '\0'; }
    void skip() { while (p < s.size() && isspace((unsigned char)s[p])) p++; }

    bool eat(const char *w) {
        size_t n = strlen(w);
        if (p + n > s.size()) return false;
        if (s.compare(p, n, w) != 0) return false;
        if (ident_byte((unsigned char)w[n - 1])) {
            if (p + n < s.size() && ident_byte((unsigned char)s[p + n])) return false;
        }
        p += n;
        return true;
    }

    /* ---------- 一元 / 后缀 / 基本 ---------- */

    CfpValue parse_or() {
        CfpValue a = parse_and();
        for (;;) {
            skip();
            if (eat("或者") || eat("or") || eat("或")) {
                skip();
                CfpValue b = parse_and();
                a = CfpValue::Bool(a.truthy() || b.truthy());
            } else break;
        }
        return a;
    }

    CfpValue parse_and() {
        CfpValue a = parse_not();
        for (;;) {
            skip();
            if (eat("并且") || eat("and") || eat("且") || eat("与")) {
                skip();
                CfpValue b = parse_not();
                a = CfpValue::Bool(a.truthy() && b.truthy());
            } else break;
        }
        return a;
    }

    CfpValue parse_not() {
        skip();
        if (eat("not") || eat("非")) {
            skip();
            CfpValue v = parse_not();
            return CfpValue::Bool(!v.truthy());
        }
        return parse_cmp();
    }

    CfpValue parse_cmp() {
        CfpValue a = parse_add();
        for (;;) {
            skip();
            string op;
            if (eat("~")) op = "~";
            else if (eat("==")) op = "==";
            else if (eat("!=")) op = "!=";
            else if (eat("<=")) op = "<=";
            else if (eat(">=")) op = ">=";
            else if (eat("<")) op = "<";
            else if (eat(">")) op = ">";
            else break;
            skip();
            CfpValue b = parse_add();
            a = cmp_apply(op, a, b);
        }
        return a;
    }

    CfpValue cmp_apply(const string &op, const CfpValue &a, const CfpValue &b) {
        if (op == "~") return CfpValue::Bool(cfp_yue(a, b));
        bool ints = a.is_int() && b.is_int();
        if (a.is_number() && b.is_number()) {
            if (ints) {
                long long x = a.as_int(), y = b.as_int();
                if (op == "==") return CfpValue::Bool(x == y);
                if (op == "!=") return CfpValue::Bool(x != y);
                if (op == "<") return CfpValue::Bool(x < y);
                if (op == ">") return CfpValue::Bool(x > y);
                if (op == "<=") return CfpValue::Bool(x <= y);
                return CfpValue::Bool(x >= y);
            }
            double x = a.as_float(), y = b.as_float();
            if (op == "==") return CfpValue::Bool(x == y);
            if (op == "!=") return CfpValue::Bool(x != y);
            if (op == "<") return CfpValue::Bool(x < y);
            if (op == ">") return CfpValue::Bool(x > y);
            if (op == "<=") return CfpValue::Bool(x <= y);
            return CfpValue::Bool(x >= y);
        }
        if (a.is_str() && b.is_str()) {
            int c = a.as_str().compare(b.as_str());
            if (op == "==") return CfpValue::Bool(c == 0);
            if (op == "!=") return CfpValue::Bool(c != 0);
            if (op == "<") return CfpValue::Bool(c < 0);
            if (op == ">") return CfpValue::Bool(c > 0);
            if (op == "<=") return CfpValue::Bool(c <= 0);
            return CfpValue::Bool(c >= 0);
        }
        if (op == "==") return CfpValue::Bool(a.to_text() == b.to_text());
        if (op == "!=") return CfpValue::Bool(a.to_text() != b.to_text());

        rt.rt_err(ln, "字符不能和数字比较大小，字符只能用 == 或 != 比较",
                  "cannot compare char with number");
        return CfpValue::Bool(false);
    }

    CfpValue parse_add() {
        CfpValue a = parse_mul();
        for (;;) {
            skip();
            char c = cc();
            if (c == '+') {
                p++; skip();
                CfpValue b = parse_mul();
                bool ok = true;
                a = arith(rt, ln, "+", a, b, &ok);
                if (!ok) return CfpValue::Nil();
            } else if (c == '-') {
                p++; skip();
                CfpValue b = parse_mul();
                bool ok = true;
                a = arith(rt, ln, "-", a, b, &ok);
                if (!ok) return CfpValue::Nil();
            } else break;
        }
        return a;
    }

    CfpValue parse_mul() {
        CfpValue a = parse_unary();
        for (;;) {
            skip();
            if (eat("//")) {
                skip();
                CfpValue b = parse_unary();
                bool ok = true;
                a = arith(rt, ln, "//", a, b, &ok);
                if (!ok) return CfpValue::Nil();
                continue;
            }
            char c = cc();
            if (c == '*' || c == '/' || c == '%') {
                p++; skip();
                CfpValue b = parse_unary();
                bool ok = true;
                a = arith(rt, ln, string(1, c), a, b, &ok);
                if (!ok) return CfpValue::Nil();
                continue;
            }
            break;
        }
        return a;
    }

    CfpValue parse_unary() {
        skip();
        bool neg = false;
        if (cc() == '-') { p++; neg = true; skip(); }
        else if (cc() == '+') { p++; skip(); }
        CfpValue base = parse_postfix();
        if (neg) {
            if (base.is_int()) base = CfpValue::Int(-base.as_int());
            else if (base.is_number()) base = CfpValue::Float(-base.as_float());
            else {
                rt.rt_err(ln, "负号只能用于数字", "unary minus on non-number");
                return CfpValue::Nil();
            }
        }
        skip();
        /* 乘方：^ 或 **，负号先算（-2^2 = 4） */
        if (eat("^") || eat("**")) {
            skip();
            CfpValue e = parse_unary();
            return power_of(base, e);
        }
        return base;
    }

    CfpValue parse_power() { return parse_postfix(); }

    CfpValue power_of(const CfpValue &a, const CfpValue &b) {
        if (!a.is_number() || !b.is_number()) {
            rt.rt_err(ln, "乘方只支持数字", "power expects numbers");
            return CfpValue::Nil();
        }
        if (a.is_int() && b.is_int() && b.as_int() >= 0 && b.as_int() <= 62) {
            long long base = a.as_int();
            long long e = b.as_int();
            long long r = 1;
            for (long long i = 0; i < e; i++) r *= base;
            return CfpValue::Int(r);
        }
        return CfpValue::Float(pow(a.as_float(), b.as_float()));
    }

    CfpValue parse_postfix() {
        CfpValue v = parse_primary();
        for (;;) {
            skip();
            if (cc() == '[') {
                p++;
                skip();
                /* 切片 s[:3] / s[1:3] */
                if (cc() == ':') {
                    p++;
                    skip();
                    bool has_end = false;
                    CfpValue endv;
                    if (cc() != ']') {
                        endv = parse_or();
                        has_end = true;
                        skip();
                    }
                    if (cc() == ']') p++;
                    else {
                        rt.rt_err(ln, "切片缺少右括号 ]", "missing ]");
                        return CfpValue::Nil();
                    }
                    v = slice_of(v, 0, has_end, has_end ? endv.as_int() : 0);
                    continue;
                }
                CfpValue idx = parse_or();
                skip();
                if (cc() == ':') {
                    p++;
                    skip();
                    bool has_end = false;
                    CfpValue endv;
                    if (cc() != ']') {
                        endv = parse_or();
                        has_end = true;
                        skip();
                    }
                    if (cc() == ']') p++;
                    else {
                        rt.rt_err(ln, "切片缺少右括号 ]", "missing ]");
                        return CfpValue::Nil();
                    }
                    if (!idx.is_int() || (has_end && !endv.is_int())) {
                        rt.rt_err(ln, "切片位置必须是整数", "slice index must be integer");
                        return CfpValue::Nil();
                    }
                    v = slice_of(v, idx.as_int(), has_end, has_end ? endv.as_int() : 0);
                    continue;
                }
                if (cc() == ']') p++;
                else {
                    rt.rt_err(ln, "下标缺少右括号 ]", "missing ]");
                    return CfpValue::Nil();
                }
                v = index_of(v, idx);
                continue;
            }
            /* 字面量/表达式结果上的方法调用："abc".upper()  [1,2].append(3) */
            if (cc() == '.') {
                p++;
                skip();
                size_t ms = p;
                while (p < s.size() && ident_byte((unsigned char)s[p])) p++;
                string mname = s.substr(ms, p - ms);
                skip();
                if (mname.empty() || cc() != '(') {
                    rt.rt_err(ln, "方法调用写法错误", "bad method call");
                    return CfpValue::Nil();
                }
                p++;
                vector<CfpValue> args;
                skip();
                if (cc() == ')') p++;
                else {
                    for (;;) {
                        args.push_back(parse_or());
                        skip();
                        if (cc() == ',') { p++; skip(); continue; }
                        if (cc() == ')') { p++; break; }
                        rt.rt_err(ln, "方法 " + mname + " 的括号不匹配", "bracket mismatch");
                        return CfpValue::Nil();
                    }
                }
                v = call_method(v, mname, args);
                continue;
            }
            break;
        }
        return v;
    }

    CfpValue slice_of(const CfpValue &v, long long a, bool has_end, long long b) {
        if (v.is_list()) {
            auto lp = v.as_list();
            long long n = (long long)lp->items.size();
            if (a < 0) a += n;
            if (!has_end) b = n;
            if (b < 0) b += n;
            if (a < 0) a = 0;
            if (b > n) b = n;
            vector<CfpValue> out;
            for (long long i = a; i < b && i < n; i++) out.push_back(lp->items[(size_t)i]);
            return CfpValue::List(out);
        }
        if (v.is_str()) {
            const string &str = v.as_str();
            long long n = (long long)cfp_utf8_len(str);
            if (a < 0) a += n;
            if (!has_end) b = n;
            if (b < 0) b += n;
            if (a < 0) a = 0;
            if (b > n) b = n;
            if (b <= a) return CfpValue::Str("");
            size_t pa = 0;
            for (long long i = 0; i < a; i++) u8_dec(str, pa);
            size_t pb = pa;
            for (long long i = a; i < b; i++) {
                if (pb >= str.size()) break;
                u8_dec(str, pb);
            }
            return CfpValue::Str(str.substr(pa, pb - pa));
        }
        rt.rt_err(ln, "只有列表和字符可以切片", "slice only on list/string");
        return CfpValue::Nil();
    }

    CfpValue index_of(const CfpValue &v, const CfpValue &idx) {
        if (!idx.is_int()) {
            rt.rt_err(ln, "下标必须是整数", "index must be integer");
            return CfpValue::Nil();
        }
        long long k = idx.as_int();
        if (v.is_list()) {
            auto lp = v.as_list();
            long long n = (long long)lp->items.size();
            if (k < 0) k += n;
            if (k < 0 || k >= n) {
                rt.rt_err(ln, "下标越界：长度 " + to_string(n) + "，访问 " + to_string(idx.as_int()), "index out of range");
                return CfpValue::Nil();
            }
            return lp->items[(size_t)k];
        }
        if (v.is_str()) {
            const string &str = v.as_str();
            long long n = (long long)cfp_utf8_len(str);
            if (k < 0) k += n;
            if (k < 0 || k >= n) {
                rt.rt_err(ln, "下标越界：长度 " + to_string(n) + "，访问 " + to_string(idx.as_int()), "index out of range");
                return CfpValue::Nil();
            }
            size_t pos = 0;
            for (long long i = 0; i < k; i++) u8_dec(str, pos);
            size_t st = pos;
            u8_dec(str, pos);
            return CfpValue::Str(str.substr(st, pos - st));
        }
        rt.rt_err(ln, "只有列表和字符可以取下标", "index only on list/string");
        return CfpValue::Nil();
    }

    CfpValue parse_primary() {
        skip();
        if (eof()) {
            rt.rt_err(ln, "表达式不完整", "incomplete expression");
            return CfpValue::Nil();
        }
        char c = cc();

        if (isdigit((unsigned char)c)) return parse_number();
        if (c == '"' || c == '\'') return parse_string();
        if (c == '(') {
            p++;
            CfpValue v = parse_or();
            skip();
            if (cc() == ')') p++;
            else rt.rt_err(ln, "表达式缺少右括号 )", "missing )");
            return v;
        }
        if (c == '[') {
            p++;
            vector<CfpValue> items;
            skip();
            if (cc() == ']') { p++; return CfpValue::List(items); }
            for (;;) {
                items.push_back(parse_or());
                skip();
                if (cc() == ',') { p++; skip(); continue; }
                if (cc() == ']') { p++; break; }
                rt.rt_err(ln, "列表缺少右括号 ]", "missing ]");
                return CfpValue::List(items);
            }
            return CfpValue::List(items);
        }
        if (ident_byte((unsigned char)c)) return parse_name();

        rt.rt_err(ln, "无法识别的表达式片段：" + s, "invalid expression: " + s);
        return CfpValue::Nil();
    }

    CfpValue parse_number() {
        size_t st = p;
        while (p < s.size() && isdigit((unsigned char)s[p])) p++;
        bool isf = false;
        if (p + 1 < s.size() && s[p] == '.' && isdigit((unsigned char)s[p + 1])) {
            isf = true;
            p++;
            while (p < s.size() && isdigit((unsigned char)s[p])) p++;
        }
        if (p < s.size() && (s[p] == 'e' || s[p] == 'E')) {
            size_t save = p;
            p++;
            if (p < s.size() && (s[p] == '+' || s[p] == '-')) p++;
            if (p < s.size() && isdigit((unsigned char)s[p])) {
                isf = true;
                while (p < s.size() && isdigit((unsigned char)s[p])) p++;
            } else p = save;
        }
        string t = s.substr(st, p - st);
        if (isf) return CfpValue::Float(atof(t.c_str()));
        return CfpValue::Int(atoll(t.c_str()));
    }

    CfpValue parse_string() {
        char q = cc();
        p++;
        string out;
        while (!eof() && cc() != q) {
            char ch = cc();
            if (ch == '\\' && p + 1 < s.size()) {
                char nx = s[p + 1];
                p += 2;
                if (nx == 'n') out.push_back('\n');
                else if (nx == 't') out.push_back('\t');
                else if (nx == 'r') out.push_back('\r');
                else if (nx == '\\') out.push_back('\\');
                else if (nx == '"') out.push_back('"');
                else if (nx == '\'') out.push_back('\'');
                else { out.push_back('\\'); out.push_back(nx); }
            } else {
                out.push_back(ch);
                p++;
            }
        }
        if (!eof()) p++;
        return CfpValue::Str(out);
    }

    CfpValue parse_name() {
        size_t st = p;
        while (p < s.size() && ident_byte((unsigned char)s[p])) p++;
        string name = s.substr(st, p - st);

        if (name == "真") return CfpValue::Bool(true);
        if (name == "假") return CfpValue::Bool(false);
        if (name == "空") return CfpValue::Nil();
        if (name == "yes") return CfpValue::Bool(true);
        if (name == "no") return CfpValue::Bool(false);
        if (name == "nil") return CfpValue::Nil();
        if (name == "True") return CfpValue::Bool(true);
        if (name == "False") return CfpValue::Bool(false);
        if (name == "None") return CfpValue::Nil();

        skip();
        /* 对象.方法(...) */
        if (cc() == '.') {
            CfpValue base;
            bool found = false;
            if (local) {
                auto it = local->find(name);
                if (it != local->end()) { base = it->second; found = true; }
            }
            if (!found) {
                auto it2 = rt.env.find(name);
                if (it2 != rt.env.end()) { base = it2->second; found = true; }
            }
            if (!found) {
                rt.rt_err(ln, "变量「" + name + "」没有定义", "variable '" + name + "' not defined");
                return CfpValue::Nil();
            }
            p++;
            skip();
            size_t ms = p;
            while (p < s.size() && ident_byte((unsigned char)s[p])) p++;
            string mname = s.substr(ms, p - ms);
            skip();
            if (mname.empty() || cc() != '(') {
                rt.rt_err(ln, "方法调用写法错误", "bad method call");
                return CfpValue::Nil();
            }
            p++;
            vector<CfpValue> args;
            skip();
            if (cc() == ')') p++;
            else {
                for (;;) {
                    args.push_back(parse_or());
                    skip();
                    if (cc() == ',') { p++; skip(); continue; }
                    if (cc() == ')') { p++; break; }
                    rt.rt_err(ln, "方法 " + mname + " 的括号不匹配", "bracket mismatch");
                    return CfpValue::Nil();
                }
            }
            return call_method(base, mname, args);
        }

        if (cc() == '(') {
            p++;
            vector<CfpValue> args;
            skip();
            if (cc() == ')') p++;
            else {
                for (;;) {
                    args.push_back(parse_or());
                    skip();
                    if (cc() == ',') { p++; skip(); continue; }
                    if (cc() == ')') { p++; break; }
                    rt.rt_err(ln, "函数 " + name + " 的参数括号不匹配", "argument brackets mismatch in " + name);
                    return CfpValue::Nil();
                }
            }
            return dispatch(name, args);
        }

        if (local) {
            auto it = local->find(name);
            if (it != local->end()) return it->second;
        }
        auto it2 = rt.env.find(name);
        if (it2 != rt.env.end()) return it2->second;

        rt.rt_err(ln, "变量「" + name + "」没有定义，或函数不存在",
                  "undefined variable or function '" + name + "'");
        return CfpValue::Nil();
    }

    CfpValue dispatch(const string &name, vector<CfpValue> &args) {
        auto it = rt.funcs.find(name);
        if (it != rt.funcs.end()) return cfp_call_function(rt, name, args, ln, local);
        if (is_builtin_name(name)) return call_builtin(name, args);
        rt.rt_err(ln, "变量「" + name + "」没有定义，或函数不存在",
                  "undefined variable or function '" + name + "'");
        return CfpValue::Nil();
    }

    CfpValue call_builtin(const string &name, vector<CfpValue> &args);
    CfpValue call_method(CfpValue base, const string &m, vector<CfpValue> &args);
};

/* ---------- 内建函数 ---------- */

static string cfp_alias_builtin(const string &n) {
    if (n == "长度") return "len";
    if (n == "文本" || n == "转文本") return "str";
    if (n == "整数" || n == "转整数") return "int";
    if (n == "浮点" || n == "转浮点" || n == "real") return "float";
    if (n == "布尔" || n == "转布尔" || n == "BOOL") return "bool";
    if (n == "字符" || n == "string" || n == "char") return "char";
    if (n == "转编码") return "ord";
    if (n == "转字符") return "chr";
    if (n == "text") return "str";
    if (n == "rnd") return "round";
    if (n == "rng") return "range";
    if (n == "sort") return "sorted";
    if (n == "rev") return "reversed";
    if (n == "绝对值") return "abs";
    if (n == "最大值") return "max";
    if (n == "最小值") return "min";
    if (n == "求和") return "sum";
    if (n == "范围") return "range";
    if (n == "取整") return "round";
    if (n == "添加") return "append_list";
    if (n == "插入") return "insert_list";
    if (n == "删除") return "remove_list";
    if (n == "弹出") return "pop_list";
    if (n == "倒序") return "reverse_list";
    if (n == "正序") return "sort_list";
    if (n == "排序") return "sorted";
    if (n == "反转") return "reversed";
    if (n == "转列表") return "list";
    return n;
}

/* ---------- 值相等（列表方法 remove/count/index 用） ---------- */
static bool cfp_val_eq(const CfpValue &a, const CfpValue &b) {
    if (a.is_number() && b.is_number()) return a.as_float() == b.as_float();
    if (a.is_str() && b.is_str()) return a.as_str() == b.as_str();
    if (a.is_bool() && b.is_bool()) return a.as_bool() == b.as_bool();
    if (a.is_nil() && b.is_nil()) return true;
    return false;
}

/* ---------- 列表方法 ---------- */
CfpValue ExprParser::call_method(CfpValue base, const string &m, vector<CfpValue> &args) {
    /* ---------- 字符（字符串）方法 ---------- */
    if (base.is_str()) {
        string str = base.as_str();
        if (m == "strip" || m == "去空格" || m == "trim") {
            size_t a = 0, b = str.size();
            while (a < b && isspace((unsigned char)str[a])) a++;
            while (b > a && isspace((unsigned char)str[b - 1])) b--;
            return CfpValue::Str(str.substr(a, b - a));
        }
        if (m == "upper" || m == "大写") {
            string o = str;
            for (auto &c : o) if ((unsigned char)c < 0x80) c = (char)toupper((unsigned char)c);
            return CfpValue::Str(o);
        }
        if (m == "lower" || m == "小写") {
            string o = str;
            for (auto &c : o) if ((unsigned char)c < 0x80) c = (char)tolower((unsigned char)c);
            return CfpValue::Str(o);
        }
        if (m == "replace" || m == "替换") {
            if (args.size() != 2 || !args[0].is_str() || !args[1].is_str()) {
                rt.rt_err(ln, "替换 需要 2 个字符参数", "replace expects 2 strings");
                return CfpValue::Nil();
            }
            const string &from = args[0].as_str();
            const string &to = args[1].as_str();
            if (from.empty()) return CfpValue::Str(str);
            string o;
            size_t i = 0;
            while (i < str.size()) {
                if (str.compare(i, from.size(), from) == 0) { o += to; i += from.size(); }
                else { o += str[i]; i++; }
            }
            return CfpValue::Str(o);
        }
        if (m == "split" || m == "切分" || m == "分割") {
            if (args.size() != 1 || !args[0].is_str()) {
                rt.rt_err(ln, "切分 需要 1 个字符参数", "split expects 1 string");
                return CfpValue::Nil();
            }
            const string &sep = args[0].as_str();
            vector<CfpValue> out;
            if (sep.empty()) {
                size_t p2 = 0;
                while (p2 < str.size()) {
                    size_t st = p2;
                    u8_dec(str, p2);
                    out.push_back(CfpValue::Str(str.substr(st, p2 - st)));
                }
            } else {
                size_t st = 0, i = 0;
                while (i <= str.size()) {
                    if (i == str.size() || str.compare(i, sep.size(), sep) == 0) {
                        out.push_back(CfpValue::Str(str.substr(st, i - st)));
                        i += sep.size();
                        st = i;
                    } else i++;
                }
            }
            return CfpValue::List(out);
        }
        if (m == "join" || m == "连接") {
            if (args.size() != 1 || !args[0].is_list()) {
                rt.rt_err(ln, "连接 需要 1 个列表参数", "join expects a list");
                return CfpValue::Nil();
            }
            string o;
            auto &items = args[0].as_list()->items;
            for (size_t i = 0; i < items.size(); i++) {
                if (i) o += str;
                o += items[i].to_text();
            }
            return CfpValue::Str(o);
        }
        if (m == "find" || m == "查找") {
            if (args.size() != 1 || !args[0].is_str()) {
                rt.rt_err(ln, "查找 需要 1 个字符参数", "find expects 1 string");
                return CfpValue::Nil();
            }
            size_t pos = str.find(args[0].as_str());
            if (pos == string::npos) return CfpValue::Int(-1);
            return CfpValue::Int((long long)cfp_utf8_len(str.substr(0, pos)));
        }
        if (m == "startswith" || m == "开头是") {
            if (args.size() != 1 || !args[0].is_str()) {
                rt.rt_err(ln, "开头是 需要 1 个字符参数", "startswith expects 1 string");
                return CfpValue::Nil();
            }
            return CfpValue::Bool(str.compare(0, args[0].as_str().size(), args[0].as_str()) == 0);
        }
        if (m == "endswith" || m == "结尾是") {
            if (args.size() != 1 || !args[0].is_str()) {
                rt.rt_err(ln, "结尾是 需要 1 个字符参数", "endswith expects 1 string");
                return CfpValue::Nil();
            }
            const string &suf = args[0].as_str();
            if (suf.size() > str.size()) return CfpValue::Bool(false);
            return CfpValue::Bool(str.compare(str.size() - suf.size(), suf.size(), suf) == 0);
        }
        if (m == "count" || m == "计数") {
            if (args.size() != 1 || !args[0].is_str()) {
                rt.rt_err(ln, "计数 需要 1 个字符参数", "count expects 1 string");
                return CfpValue::Nil();
            }
            const string &sub = args[0].as_str();
            long long c = 0;
            if (!sub.empty()) {
                size_t i = 0;
                while ((i = str.find(sub, i)) != string::npos) { c++; i += sub.size(); }
            }
            return CfpValue::Int(c);
        }
        rt.rt_err(ln, "字符没有这个方法：" + m, "unknown string method '" + m + "'");
        return CfpValue::Nil();
    }

    if (!base.is_list()) {
        rt.rt_err(ln, "「" + m + "」只能用在列表上（字符串方法请用 Python 版）",
                  "method '" + m + "' only works on a list");
        return CfpValue::Nil();
    }
    CfpListPtr L = base.as_list();

    auto need = [&](size_t n) {
        if (args.size() != n) {
            rt.rt_err(ln, m + " 需要 " + to_string(n) + " 个参数，实际给了 " + to_string(args.size()) + " 个",
                      "method " + m + " expects " + to_string(n) + " arguments");
            return false;
        }
        return true;
    };

    if (m == "append" || m == "添加" || m == "加") {
        if (!need(1)) return CfpValue::Nil();
        L->items.push_back(args[0]);
        return base;
    }

    if (m == "insert" || m == "插入") {
        if (!need(2)) return CfpValue::Nil();
        if (!args[0].is_int()) {
            rt.rt_err(ln, "插入位置必须是整数", "insert position must be an integer");
            return CfpValue::Nil();
        }
        long long i = args[0].as_int();
        if (i < 0) i = 0;
        if (i > (long long)L->items.size()) i = (long long)L->items.size();
        L->items.insert(L->items.begin() + i, args[1]);
        return base;
    }

    if (m == "pop" || m == "弹出") {
        if (args.size() > 1) {
            rt.rt_err(ln, "弹出 最多 1 个参数", "pop takes at most 1 argument");
            return CfpValue::Nil();
        }
        if (L->items.empty()) {
            rt.rt_err(ln, "列表是空的，弹不出东西", "pop from empty list");
            return CfpValue::Nil();
        }
        long long i = args.empty() ? (long long)L->items.size() - 1 : args[0].as_int();
        if (i < 0) i += (long long)L->items.size();
        if (i < 0 || i >= (long long)L->items.size()) {
            rt.rt_err(ln, "弹出位置越界", "pop index out of range");
            return CfpValue::Nil();
        }
        CfpValue v = L->items[i];
        L->items.erase(L->items.begin() + i);
        return v;
    }

    if (m == "remove" || m == "删除") {
        if (!need(1)) return CfpValue::Nil();
        for (size_t i = 0; i < L->items.size(); i++) {
            if (cfp_val_eq(L->items[i], args[0])) {
                L->items.erase(L->items.begin() + i);
                return base;
            }
        }
        rt.rt_err(ln, "列表里没有这个元素，删不掉", "value not in list");
        return CfpValue::Nil();
    }

    if (m == "count" || m == "计数") {
        if (!need(1)) return CfpValue::Nil();
        long long c = 0;
        for (auto &x : L->items)
            if (cfp_val_eq(x, args[0])) c++;
        return CfpValue::Int(c);
    }

    if (m == "index" || m == "索引" || m == "查找位置" || m == "查找") {
        if (!need(1)) return CfpValue::Nil();
        for (size_t i = 0; i < L->items.size(); i++)
            if (cfp_val_eq(L->items[i], args[0])) return CfpValue::Int((long long)i);
        rt.rt_err(ln, "列表里没有这个元素", "value not in list");
        return CfpValue::Nil();
    }

    if (m == "clear" || m == "清空") {
        if (!need(0)) return CfpValue::Nil();
        L->items.clear();
        return base;
    }

    if (m == "copy" || m == "复制") {
        if (!need(0)) return CfpValue::Nil();
        return CfpValue::List(L->items);
    }

    if (m == "reverse" || m == "反转" || m == "倒序") {
        if (!need(0)) return CfpValue::Nil();
        std::reverse(L->items.begin(), L->items.end());
        return base;
    }

    if (m == "extend" || m == "扩展") {
        if (!need(1)) return CfpValue::Nil();
        if (!args[0].is_list()) {
            rt.rt_err(ln, "扩展 的参数必须是列表", "extend expects a list");
            return CfpValue::Nil();
        }
        for (auto &x : args[0].as_list()->items) L->items.push_back(x);
        return base;
    }

    if (m == "sort" || m == "排序" || m == "正序") {
        if (!need(0)) return CfpValue::Nil();
        bool all_num = true, all_str = true;
        for (auto &x : L->items) {
            if (!x.is_number()) all_num = false;
            if (!x.is_str()) all_str = false;
        }
        if (all_num) {
            sort(L->items.begin(), L->items.end(),
                 [](const CfpValue &a, const CfpValue &b) { return a.as_float() < b.as_float(); });
        } else if (all_str) {
            sort(L->items.begin(), L->items.end(),
                 [](const CfpValue &a, const CfpValue &b) { return a.as_str() < b.as_str(); });
        } else {
            rt.rt_err(ln, "列表里既有数字又有字符，没法排序", "cannot sort mixed list");
            return CfpValue::Nil();
        }
        return base;
    }

    rt.rt_err(ln, "列表没有这个方法：" + m, "unknown list method '" + m + "'");
    return CfpValue::Nil();
}

CfpValue ExprParser::call_builtin(const string &raw_name, vector<CfpValue> &args) {
    const string name = cfp_alias_builtin(raw_name);
    auto need = [&](size_t n) -> bool {
        if (args.size() != n) {
            rt.rt_err(ln, name + " 需要 " + to_string(n) + " 个参数，实际给了 " + to_string(args.size()) + " 个",
                      name + " expects " + to_string(n) + " args");
            return false;
        }
        return true;
    };

    if (name == "append_list" || name == "insert_list" || name == "remove_list" ||
        name == "pop_list" || name == "reverse_list" || name == "sort_list") {
        if (!args.empty() && !args[0].is_list()) {
            rt.rt_err(ln, "第一个参数必须是列表", "first argument must be a list");
            return CfpValue::Nil();
        }
        if (name == "append_list") {
            if (args.size() != 2) {
                rt.rt_err(ln, "添加 需要 2 个参数（列表, 值）", "append expects 2 arguments");
                return CfpValue::Nil();
            }
            args[0].as_list()->items.push_back(args[1]);
            return args[0];
        }
        if (name == "insert_list") {
            if (args.size() != 3 || !args[1].is_int()) {
                rt.rt_err(ln, "插入 需要 3 个参数（列表, 位置, 值）", "insert expects 3 arguments");
                return CfpValue::Nil();
            }
            long long i = args[1].as_int();
            if (i < 0) i = 0;
            if (i > (long long)args[0].as_list()->items.size()) i = (long long)args[0].as_list()->items.size();
            args[0].as_list()->items.insert(args[0].as_list()->items.begin() + i, args[2]);
            return args[0];
        }
        if (name == "remove_list") {
            if (args.size() != 2) {
                rt.rt_err(ln, "删除 需要 2 个参数（列表, 值）", "remove expects 2 arguments");
                return CfpValue::Nil();
            }
            CfpListPtr L = args[0].as_list();
            for (size_t i = 0; i < L->items.size(); i++) {
                if (cfp_val_eq(L->items[i], args[1])) {
                    L->items.erase(L->items.begin() + i);
                    return args[0];
                }
            }
            rt.rt_err(ln, "列表里没有这个元素，删不掉", "value not in list");
            return CfpValue::Nil();
        }
        if (name == "pop_list") {
            if (args.size() > 2) {
                rt.rt_err(ln, "弹出 最多 2 个参数", "pop takes at most 2 arguments");
                return CfpValue::Nil();
            }
            CfpListPtr L = args[0].as_list();
            if (L->items.empty()) {
                rt.rt_err(ln, "列表是空的，弹不出东西", "pop from empty list");
                return CfpValue::Nil();
            }
            long long i = (args.size() == 2) ? args[1].as_int() : (long long)L->items.size() - 1;
            if (i < 0) i += (long long)L->items.size();
            if (i < 0 || i >= (long long)L->items.size()) {
                rt.rt_err(ln, "弹出位置越界", "pop index out of range");
                return CfpValue::Nil();
            }
            CfpValue v = L->items[i];
            L->items.erase(L->items.begin() + i);
            return v;
        }
        if (name == "reverse_list") {
            std::reverse(args[0].as_list()->items.begin(), args[0].as_list()->items.end());
            return args[0];
        }
        if (name == "sort_list") {
            CfpListPtr L = args[0].as_list();
            bool all_num = true, all_str = true;
            for (auto &x : L->items) {
                if (!x.is_number()) all_num = false;
                if (!x.is_str()) all_str = false;
            }
            if (all_num) sort(L->items.begin(), L->items.end(),
                             [](const CfpValue &a, const CfpValue &b) { return a.as_float() < b.as_float(); });
            else if (all_str) sort(L->items.begin(), L->items.end(),
                                   [](const CfpValue &a, const CfpValue &b) { return a.as_str() < b.as_str(); });
            else {
                rt.rt_err(ln, "列表里既有数字又有字符，没法排序", "cannot sort mixed list");
                return CfpValue::Nil();
            }
            return args[0];
        }
    }

    if (name == "sorted" || name == "reversed") {
        if (!need(1)) return CfpValue::Nil();
        if (!args[0].is_list()) {
            rt.rt_err(ln, name + " 的参数必须是列表", name + " expects a list");
            return CfpValue::Nil();
        }
        CfpListPtr L = args[0].as_list();
        vector<CfpValue> items = L->items;
        if (name == "sorted") {
            bool all_num = true, all_str = true;
            if (!args[0].is_nil()) {
                for (auto &x : items) {
                    if (!x.is_number()) all_num = false;
                    if (!x.is_str()) all_str = false;
                }
            }
            if (all_num) {
                sort(items.begin(), items.end(),
                     [](const CfpValue &a, const CfpValue &b) { return a.as_float() < b.as_float(); });
            } else if (all_str) {
                sort(items.begin(), items.end(),
                     [](const CfpValue &a, const CfpValue &b) { return a.as_str() < b.as_str(); });
            } else {
                rt.rt_err(ln, "列表里既有数字又有字符，没法排序", "cannot sort mixed list");
                return CfpValue::Nil();
            }
        } else {
            std::reverse(items.begin(), items.end());
        }
        return CfpValue::List(items);
    }

    if (name == "len") {
        if (!need(1)) return CfpValue::Nil();
        if (args[0].is_str()) return CfpValue::Int((long long)cfp_utf8_len(args[0].as_str()));
        if (args[0].is_list()) return CfpValue::Int((long long)args[0].as_list()->items.size());
        rt.rt_err(ln, "len 只接受字符或列表", "len expects string or list");
        return CfpValue::Nil();
    }
    if (name == "str") {
        if (!need(1)) return CfpValue::Nil();
        return CfpValue::Str(args[0].to_text());
    }
    if (name == "int") {
        if (!need(1)) return CfpValue::Nil();
        const CfpValue &v = args[0];
        if (v.is_int()) return v;
        if (v.is_bool()) return CfpValue::Int(v.as_bool() ? 1 : 0);
        if (v.is_float()) return CfpValue::Int((long long)v.as_float());
        if (v.is_str()) {
            string t = cfp_trim(v.as_str());
            char *endp = nullptr;
            long long x = strtoll(t.c_str(), &endp, 10);
            if (endp && *endp == '\0' && !t.empty()) return CfpValue::Int(x);
            rt.rt_err(ln, "无法把「" + v.as_str() + "」转成整数", "cannot convert to int");
            return CfpValue::Nil();
        }
        rt.rt_err(ln, "int 不支持这个类型", "int unsupported type");
        return CfpValue::Nil();
    }
    if (name == "float") {
        if (!need(1)) return CfpValue::Nil();
        const CfpValue &v = args[0];
        if (v.is_float()) return v;
        if (v.is_int()) return CfpValue::Float((double)v.as_int());
        if (v.is_bool()) return CfpValue::Float(v.as_bool() ? 1.0 : 0.0);
        if (v.is_str()) {
            string t = cfp_trim(v.as_str());
            char *endp = nullptr;
            double x = strtod(t.c_str(), &endp);
            if (endp && *endp == '\0' && !t.empty()) return CfpValue::Float(x);
            rt.rt_err(ln, "无法把「" + v.as_str() + "」转成浮点", "cannot convert to float");
            return CfpValue::Nil();
        }
        rt.rt_err(ln, "float 不支持这个类型", "float unsupported type");
        return CfpValue::Nil();
    }
    if (name == "abs") {
        if (!need(1)) return CfpValue::Nil();
        const CfpValue &v = args[0];
        if (v.is_int()) return CfpValue::Int(v.as_int() < 0 ? -v.as_int() : v.as_int());
        if (v.is_float()) return CfpValue::Float(fabs(v.as_float()));
        rt.rt_err(ln, "abs 只接受数字", "abs expects number");
        return CfpValue::Nil();
    }
    if (name == "min" || name == "max") {
        vector<CfpValue> pool;
        if (args.size() == 1 && args[0].is_list()) pool = args[0].as_list()->items;
        else pool = args;
        if (pool.empty()) {
            rt.rt_err(ln, name + " 没有可比较的元素", name + " of empty sequence");
            return CfpValue::Nil();
        }
        for (auto &x : pool) {
            if (!x.is_number()) {
                rt.rt_err(ln, name + " 只能比较数字", name + " expects numbers");
                return CfpValue::Nil();
            }
        }
        CfpValue best = pool[0];
        for (size_t i = 1; i < pool.size(); i++) {
            double a = pool[i].as_float();
            double b = best.as_float();
            bool better = (name == "min") ? (a < b) : (a > b);
            if (better) best = pool[i];
        }
        return best;
    }
    if (name == "bool") {
        if (args.size() != 1) {
            rt.rt_err(ln, "bool 需要 1 个参数", "bool expects 1 arg");
            return CfpValue::Nil();
        }
        return CfpValue::Bool(args[0].truthy());
    }
    if (name == "round") {
        if (args.size() != 1 && args.size() != 2) {
            rt.rt_err(ln, "round 需要 1 或 2 个参数", "round expects 1 or 2 args");
            return CfpValue::Nil();
        }
        double x = args[0].as_float();
        long long nd = args.size() == 2 ? (args[1].is_int() ? args[1].as_int() : (long long)args[1].as_float()) : 0;
        double scale = pow(10.0, (double)nd);
        double v = x * scale;
        double r = (v >= 0) ? floor(v + 0.5) : ceil(v - 0.5);
        r = r / scale;
        if (nd <= 0) return CfpValue::Int((long long)r);
        return CfpValue::Float(r);
    }
    if (name == "range") {
        if (args.size() < 1 || args.size() > 3) {
            rt.rt_err(ln, "range 需要 1~3 个参数", "range expects 1-3 args");
            return CfpValue::Nil();
        }
        long long a = 0, b = 0, step = 1;
        for (auto &x : args) {
            if (!x.is_int()) {
                rt.rt_err(ln, "range 的参数必须是整数", "range args must be integers");
                return CfpValue::Nil();
            }
        }
        if (args.size() == 1) { b = args[0].as_int(); }
        else if (args.size() == 2) { a = args[0].as_int(); b = args[1].as_int(); }
        else { a = args[0].as_int(); b = args[1].as_int(); step = args[2].as_int(); }
        if (step == 0) {
            rt.rt_err(ln, "range 步长不能为 0", "range step cannot be 0");
            return CfpValue::Nil();
        }
        vector<CfpValue> items;
        long long guard = 0;
        if (step > 0) for (long long i = a; i < b; i += step) { items.push_back(CfpValue::Int(i)); if (++guard > 10000000) break; }
        else for (long long i = a; i > b; i += step) { items.push_back(CfpValue::Int(i)); if (++guard > 10000000) break; }
        return CfpValue::List(items);
    }
    if (name == "list") {
        if (args.empty()) return CfpValue::List({});
        if (args.size() != 1) {
            rt.rt_err(ln, "list 需要 0 或 1 个参数", "list expects 0 or 1 args");
            return CfpValue::Nil();
        }
        if (args[0].is_list()) return CfpValue::List(args[0].as_list()->items);
        if (args[0].is_str()) {
            const string &str = args[0].as_str();
            vector<CfpValue> items;
            size_t pos = 0;
            while (pos < str.size()) {
                size_t st = pos;
                u8_dec(str, pos);
                items.push_back(CfpValue::Str(str.substr(st, pos - st)));
            }
            return CfpValue::List(items);
        }
        rt.rt_err(ln, "list 只接受字符或列表", "list expects string or list");
        return CfpValue::Nil();
    }
    if (name == "sum") {
        if (!need(1)) return CfpValue::Nil();
        if (!args[0].is_list()) {
            rt.rt_err(ln, "sum 需要列表", "sum expects list");
            return CfpValue::Nil();
        }
        double fsum = 0;
        long long isum = 0;
        bool all_int = true;
        for (auto &x : args[0].as_list()->items) {
            if (x.is_int()) isum += x.as_int();
            else if (x.is_number()) { all_int = false; fsum += x.as_float(); }
            else {
                rt.rt_err(ln, "sum 只能累加数字", "sum expects numbers");
                return CfpValue::Nil();
            }
        }
        if (all_int) return CfpValue::Int(isum);
        return CfpValue::Float(fsum + (double)isum);
    }
    if (name == "ord") {
        if (!need(1)) return CfpValue::Nil();
        if (!args[0].is_str() || args[0].as_str().empty()) {
            rt.rt_err(ln, "ord 需要一个非空字符", "ord expects a non-empty string");
            return CfpValue::Nil();
        }
        size_t pos = 0;
        int cp = u8_dec(args[0].as_str(), pos);
        return CfpValue::Int(cp);
    }
    if (name == "char") {   /* 字符(65) -> "A"，英文名 string */
        if (!need(1)) return CfpValue::Nil();
        const CfpValue &v = args[0];
        if (v.is_int()) {
            string out;
            u8_app(out, (int)v.as_int());
            return CfpValue::Str(out);
        }
        if (v.is_str()) {
            const string &str = v.as_str();
            size_t pos = 0;
            int cp = str.empty() ? 0 : u8_dec(str, pos);
            if (str.empty()) return CfpValue::Str("");
            string out;
            u8_app(out, cp);
            return CfpValue::Str(out);
        }
        return CfpValue::Str(v.to_text());
    }
    if (name == "chr") {
        if (!need(1)) return CfpValue::Nil();
        if (!args[0].is_int()) {
            rt.rt_err(ln, "chr 需要整数", "chr expects integer");
            return CfpValue::Nil();
        }
        string out;
        u8_app(out, (int)args[0].as_int());
        return CfpValue::Str(out);
    }

    rt.rt_err(ln, "未知内建函数 " + name, "unknown builtin " + name);
    return CfpValue::Nil();
}

/* ---------- 对外求值入口 ---------- */

static string cfp_replace_kw(const string &s, const string &oldw, const string &newv) {
    string out;
    bool inq = false;
    char qc = 0;
    for (size_t i = 0; i < s.size();) {
        char c = s[i];
        if (inq) {
            out += c;
            if (c == qc && !(i > 0 && s[i - 1] == '\\')) inq = false;
            i++;
            continue;
        }
        if (c == '"' || c == '\'') { inq = true; qc = c; out += c; i++; continue; }
        if (!oldw.empty() && s.compare(i, oldw.size(), oldw) == 0) {
            out += newv;
            i += oldw.size();
            continue;
        }
        out += c;
        i++;
    }
    return out;
}

static string cfp_eq_to_double(const string &s) {
    string out;
    bool inq = false;
    char qc = 0;
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (inq) {
            out += c;
            if (c == qc && (i == 0 || s[i - 1] != '\\')) inq = false;
            continue;
        }
        if (c == '"' || c == '\'') { inq = true; qc = c; out += c; continue; }
        if (c == '=') {
            if (i + 1 < s.size() && s[i + 1] == '=') { out += "=="; i++; continue; }
            if (i > 0) {
                char pv = s[i - 1];
                if (pv == '=' || pv == '<' || pv == '>' || pv == '!') { out += '='; continue; }
            }
            out += "==";
            continue;
        }
        out += c;
    }
    return out;
}

CfpValue cfp_eval(Runtime &rt, const string &expr0, int ln, CfpVarEnv *local, bool *ok) {
    string expr = cfp_replace_kw(expr0, "不等于", "!=");
    expr = cfp_replace_kw(expr, "约等于", "~");
    expr = cfp_replace_kw(expr, "等于", "==");
    size_t before = rt.err_cn.size();
    if (expr.empty()) {
        if (ok) *ok = true;
        return CfpValue::Nil();
    }
    expr = cfp_eq_to_double(expr);
    ExprParser ep(rt, expr, ln, local);
    CfpValue v = ep.parse();

    size_t rest = ep.p;
    while (rest < expr.size() && isspace((unsigned char)expr[rest])) rest++;
    if (rest < expr.size())
        rt.rt_err(ln, "表达式写法错误：" + expr, "invalid expression: " + expr);

    if (ok) *ok = (rt.err_cn.size() == before);
    return v;
}

/* ============================================================
   9. 函数调用
   ============================================================ */

CfpValue cfp_call_function(Runtime &rt, const string &name, vector<CfpValue> args, int ln, CfpVarEnv *caller) {
    (void)caller;   // 保留参数位，方便以后做闭包
    auto it = rt.funcs.find(name);
    if (it == rt.funcs.end()) {
        rt.rt_err(ln, "变量「" + name + "」没有定义，或函数不存在",
                  "undefined variable or function '" + name + "'");
        return CfpValue::Nil();
    }

    FuncInfo &info = it->second;
    if (args.size() != info.params.size()) {
        rt.rt_err(ln, "函数 " + name + " 需要 " + to_string(info.params.size()) + " 个参数，实际给了 " + to_string(args.size()) + " 个",
                  "function " + name + " expects " + to_string(info.params.size()) + " args, got " + to_string(args.size()));
        return CfpValue::Nil();
    }

    rt.depth++;
    if (rt.depth > CFP_MAX_DEPTH) {
        rt.depth--;
        rt.rt_err(ln, "函数 " + name + " 递归太深（超过 " + to_string(CFP_MAX_DEPTH) + " 层）",
                  "recursion too deep in " + name);
        return CfpValue::Nil();
    }

    CfpVarEnv local;
    bool ok = true;
    for (size_t k = 0; k < info.params.size(); k++) {
        if (info.params[k].first.empty()) {
            local[info.params[k].second] = args[k];
            continue;
        }
        auto c = cfp_cast(rt, ln, info.params[k].first, args[k], "参数 " + info.params[k].second + " ");
        if (!c.second) { ok = false; break; }
        local[info.params[k].second] = c.first;
    }

    CfpValue result = CfpValue::Nil();
    if (ok) {
        try {
            cfp_exec_block(rt, info.body, &local);
        } catch (ReturnSignal &r) {
            result = r.val;
        } catch (BreakSignal &) {
            rt.rt_err(ln, "函数 " + name + " 里 break 没有对应的循环", "break outside loop in " + name);
        } catch (GoSignal &) {
            rt.rt_err(ln, "go/跳转 只能写在程序主体里，不能写在函数里",
                      "go can only be used in the top level");
        }
    }
    rt.depth--;
    return result;
}

/* ============================================================
   10. 语句执行
   ============================================================ */

void cfp_exec_block(Runtime &rt, const vector<StmtPtr> &ast, CfpVarEnv *local) {
    for (auto &st : ast) cfp_exec_stmt(rt, st, local);
}

/* 程序主体：带行号跳转的线性执行器 */
void cfp_exec_toplevel(Runtime &rt, const vector<StmtPtr> &ast, int total_lines) {
    size_t i = 0;
    long long steps = 0;
    const long long MAX_JUMPS = 200000;
    while (i < ast.size()) {
        if (++steps > MAX_JUMPS) {
            rt.rt_err(ast[i]->ln, "跳转次数太多，可能是死循环，检查一下 go/跳转 的目标",
                      "too many jumps, possible infinite loop");
            return;
        }
        try {
            cfp_exec_stmt(rt, ast[i], nullptr);
            i++;
        } catch (GoSignal &g) {
            if (g.target <= 0 || g.target > total_lines) {
                rt.rt_err(g.ln, "目标行号 " + to_string(g.target) + " 不存在（文件一共 " +
                                to_string(total_lines) + " 行）",
                          "line " + to_string(g.target) + " does not exist");
                return;
            }
            size_t j = 0;
            while (j < ast.size() && ast[j]->ln < g.target) j++;
            if (j >= ast.size()) return;      /* 跳到文件末尾之后：结束 */
            if (j == i) i++;                  /* 跳到本行：照常往下走 */
            else i = j;
        }
    }
}

void cfp_exec_stmt(Runtime &rt, const StmtPtr &st, CfpVarEnv *local) {
    int ln = st->ln;

    switch (st->kind) {

    case SK::Decl: {
        bool ok = true;
        CfpValue v = cfp_eval(rt, st->expr, ln, local, &ok);
        if (!ok) return;
        auto c = cfp_cast(rt, ln, st->type_name, v, st->type_name + " 变量 " + st->name + " ");
        if (!c.second) return;
        if (local) (*local)[st->name] = c.first;
        else rt.setv(st->name, c.first);
        if (st->is_heap) rt.heap_objs.insert(st->name);
        return;
    }

    case SK::Go: {
        bool ok2 = true;
        CfpValue v = cfp_eval(rt, st->expr, ln, local, &ok2);
        if (!ok2) return;
        if (!v.is_int()) {
            rt.rt_err(ln, "go/跳转 的行号必须是整数，写的是 " + v.to_text(),
                      "go needs an integer line number");
            return;
        }
        GoSignal g;
        g.target = v.as_int();
        g.ln = ln;
        throw g;
    }

    case SK::Free: {
        bool done = false;
        if (local) {
            auto it = local->find(st->name);
            if (it != local->end()) { local->erase(it); done = true; }
        }
        if (!done) {
            auto it2 = rt.env.find(st->name);
            if (it2 != rt.env.end()) { rt.env.erase(it2); done = true; }
        }
        if (!done) {
            rt.rt_err(ln, "删除 的变量「" + st->name + "」不存在",
                      "cannot delete '" + st->name + "'");
            return;
        }
        rt.heap_objs.erase(st->name);
        return;
    }

    case SK::SetIndex: {
        CfpValue base;
        bool found = false;
        if (local) {
            auto it = local->find(st->name);
            if (it != local->end()) { base = it->second; found = true; }
        }
        if (!found) {
            auto it2 = rt.env.find(st->name);
            if (it2 != rt.env.end()) { base = it2->second; found = true; }
        }
        if (!found) {
            rt.rt_err(ln, "变量「" + st->name + "」没有定义，请先用类型声明",
                      "variable '" + st->name + "' not defined");
            return;
        }

        /* 一级一级往下走：a[0][1][2] = 值 */
        vector<long long> keys;
        CfpValue cur = base;
        for (size_t k = 0; k + 1 < st->items.size(); k++) {
            bool ok = true;
            CfpValue iv = cfp_eval(rt, st->items[k], ln, local, &ok);
            if (!ok) return;
            if (!iv.is_int()) {
                rt.rt_err(ln, "下标必须是整数", "index must be an integer");
                return;
            }
            if (!cur.is_list()) {
                rt.rt_err(ln, "第 " + to_string(k + 1) + " 层不是列表，不能继续往下取",
                          "not a list at level " + to_string(k + 1));
                return;
            }
            CfpListPtr L = cur.as_list();
            long long idx = iv.as_int();
            if (idx < 0) idx += (long long)L->items.size();
            if (idx < 0 || idx >= (long long)L->items.size()) {
                rt.rt_err(ln, "下标 " + to_string(iv.as_int()) + " 越界，这一层长度是 " +
                               to_string(L->items.size()), "index out of range");
                return;
            }
            keys.push_back(idx);
            cur = L->items[(size_t)idx];
        }

        if (!cur.is_list()) {
            rt.rt_err(ln, "最后一层不是列表，不能用下标赋值", "target is not a list");
            return;
        }
        CfpListPtr L = cur.as_list();
        bool ok = true;
        CfpValue iv = cfp_eval(rt, st->items.back(), ln, local, &ok);
        if (!ok) return;
        if (!iv.is_int()) {
            rt.rt_err(ln, "下标必须是整数", "index must be an integer");
            return;
        }
        long long idx = iv.as_int();
        if (idx < 0) idx += (long long)L->items.size();
        if (idx < 0 || idx >= (long long)L->items.size()) {
            rt.rt_err(ln, "下标 " + to_string(iv.as_int()) + " 越界，列表长度是 " +
                           to_string(L->items.size()), "index out of range");
            return;
        }
        bool ok2 = true;
        CfpValue v = cfp_eval(rt, st->expr, ln, local, &ok2);
        if (!ok2) return;
        if (!st->op.empty()) {
            bool ok3 = true;
            v = arith(rt, ln, st->op, L->items[idx], v, &ok3);
            if (!ok3) return;
        }
        L->items[idx] = v;
        return;
    }

    case SK::Assign: {
        CfpVarEnv &scope = local ? *local : rt.env;
        if (!scope.count(st->name) && !rt.env.count(st->name)) {
            rt.rt_err(ln, "变量「" + st->name + "」没有定义，请先用类型声明",
                      "variable '" + st->name + "' not defined");
            return;
        }
        bool ok = true;
        CfpValue v = cfp_eval(rt, st->expr, ln, local, &ok);
        if (!ok) return;

        if (!st->op.empty()) {
            CfpValue base = (scope.count(st->name) ? scope[st->name] : rt.env[st->name]);
            bool ok2 = true;
            v = arith(rt, ln, st->op, base, v, &ok2);
            if (!ok2) return;
        }

        if (local && local->count(st->name)) (*local)[st->name] = v;
        else rt.setv(st->name, v);
        return;
    }

    case SK::CanvasImport: {
        rt.canvas_imported = true;
        return;
    }

    case SK::CanvasSet: {
        bool ok = true;
        CfpValue v = cfp_eval(rt, st->expr, ln, local, &ok);
        if (!ok) return;
        if (!v.is_number() || v.is_bool()) {
            rt.rt_err(ln, "CFP " + st->name + " 后面要写数字，例如 CFP width = 900",
                      "CFP " + st->name + " needs a number");
            return;
        }
        long long n = v.is_int() ? v.as_int() : (long long)(v.as_float());
        if (st->name == "width") {
            if (n < 200 || n > 8000) {
                rt.rt_err(ln, "CFP width 要在 200~8000 之间", "CFP width must be 200~8000");
                return;
            }
            rt.canvas_w = (int)n;
        } else if (st->name == "height") {
            if (n != 0 && (n < 120 || n > 20000)) {
                rt.rt_err(ln, "CFP height 要在 120~20000 之间（0 表示自动）",
                          "CFP height must be 120~20000 (0 = auto)");
                return;
            }
            rt.canvas_h = (int)n;
        } else {
            if (n < 10 || n > 400) {
                rt.rt_err(ln, "CFP line_height 要在 10~400 之间",
                          "CFP line_height must be 10~400");
                return;
            }
            rt.canvas_lh = (int)n;
        }
        return;
    }

    case SK::Print: {
        string line;
        for (size_t k = 0; k < st->items.size(); k++) {
            bool ok = true;
            CfpValue v = cfp_eval(rt, st->items[k], ln, local, &ok);
            if (!ok) return;
            if (k) line += " ";
            line += v.to_text();
        }
        int size = cfp_heading_size(st->tag);
        DrawCmd d;
        d.text = line;
        d.x = 0;
        d.y = rt.print_y;
        d.size = size;
        d.color = st->color.empty() ? string("#000000") : st->color;
        rt.draw_cmds.push_back(d);
        rt.print_y += cfp_line_step(size);
        return;
    }

    case SK::If: {
        for (auto &br : st->branches) {
            if (br.is_else) {
                cfp_exec_block(rt, br.body, local);
                return;
            }
            bool ok = true;
            CfpValue v = cfp_eval(rt, br.cond, ln, local, &ok);
            if (!ok) return;
            if (v.truthy()) {
                cfp_exec_block(rt, br.body, local);
                return;
            }
        }
        return;
    }

    case SK::LoopCFor: {
        CfpVarEnv &scope = local ? *local : rt.env;
        bool ok = true;
        CfpValue v0 = cfp_eval(rt, st->init_expr, ln, local, &ok);
        if (!ok) return;
        if (!st->type_name.empty()) {
            auto c = cfp_cast(rt, ln, st->type_name, v0, "循环变量 " + st->name + " ");
            if (!c.second) return;
            v0 = c.first;
        }
        scope[st->name] = v0;

        long long guard = 0;
        for (;;) {
            bool okc = true;
            CfpValue cv = cfp_eval(rt, st->cond, ln, local, &okc);
            if (!okc) return;
            if (!cv.truthy()) break;
            try { cfp_exec_block(rt, st->body, local); }
            catch (BreakSignal &) { break; }
            catch (ContinueSignal &) { /* 跳过本次，继续往下更新 */ }
            string uexpr;
            if (st->upd_op == "=") {
                uexpr = st->upd_expr;
            } else {
                uexpr = st->name + " " + st->upd_op + " (" + st->upd_expr + ")";
            }
            bool oku = true;
            CfpValue nv = cfp_eval(rt, uexpr, ln, local, &oku);
            if (!oku) return;
            if (!st->type_name.empty()) {
                auto c = cfp_cast(rt, ln, st->type_name, nv, "循环变量 " + st->name + " ");
                if (!c.second) return;
                nv = c.first;
            }
            scope[st->name] = nv;
            guard++;
            if (guard > CFP_MAX_LOOP) {
                rt.rt_err(ln, "循环次数太多，可能忘了更新循环变量", "loop runs too many times");
                return;
            }
        }
        return;
    }

    case SK::LoopCount: {
        bool ok = true;
        CfpValue av = cfp_eval(rt, st->expr, ln, local, &ok);
        if (!ok) return;
        bool ok2 = true;
        CfpValue bv = cfp_eval(rt, st->cond, ln, local, &ok2);
        if (!ok2) return;
        if (!av.is_int() || !bv.is_int()) {
            rt.rt_err(ln, "从…到… 的两头必须是整数", "loop bounds must be integers");
            return;
        }
        long long a = av.as_int(), b = bv.as_int();
        long long step = (a <= b) ? 1 : -1;
        CfpVarEnv &scope = local ? *local : rt.env;
        for (long long k = a;; k += step) {
            if (step > 0 ? k > b : k < b) break;
            scope[st->name] = CfpValue::Int(k);
            try { cfp_exec_block(rt, st->body, local); }
            catch (BreakSignal &) { break; }
            catch (ContinueSignal &) { continue; }
        }
        return;
    }

    case SK::LoopIter: {
        bool ok = true;
        CfpValue seq = cfp_eval(rt, st->expr, ln, local, &ok);
        if (!ok) return;
        if (!seq.is_list() && !seq.is_str()) {
            rt.rt_err(ln, "遍历的对象必须是列表或字符", "cannot iterate this value");
            return;
        }
        vector<CfpValue> items;
        if (seq.is_list()) {
            items = seq.as_list()->items;
        } else {
            const string &str = seq.as_str();
            size_t pos = 0;
            while (pos < str.size()) {
                size_t st2 = pos;
                u8_dec(str, pos);
                items.push_back(CfpValue::Str(str.substr(st2, pos - st2)));
            }
        }
        CfpVarEnv &scope = local ? *local : rt.env;
        if (local == nullptr &&
            std::find(rt.env_order.begin(), rt.env_order.end(), st->name) == rt.env_order.end())
            rt.env_order.push_back(st->name);
        for (auto &item : items) {
            scope[st->name] = item;
            try { cfp_exec_block(rt, st->body, local); }
            catch (BreakSignal &) { break; }
            catch (ContinueSignal &) { continue; }
        }
        return;
    }

    case SK::Continue:
        throw ContinueSignal{};

    case SK::Loop: {
        string cond = cfp_trim(st->cond);
        /* 遍历写法：循环 (i in 列表) */
        {
            size_t ip = string::npos;
            for (size_t k = 1; k + 4 <= cond.size(); k++)
                if (cond.compare(k, 4, " in ") == 0) { ip = k; break; }
            if (ip == string::npos) {
                size_t q = cond.find(" 在 ");
                if (q != string::npos) ip = q;
            }
            if (ip != string::npos) {
                string vname = cfp_trim(cond.substr(0, ip));
                string itexpr = cfp_trim(cond.substr(ip + 4));
                if (cfp_is_ident(vname)) {
                    bool ok = true;
                    CfpValue seq = cfp_eval(rt, itexpr, ln, local, &ok);
                    if (!ok) return;
                    if (!seq.is_list() && !seq.is_str()) {
                        rt.rt_err(ln, "循环 in 后面必须是列表、字符或 range()",
                                  "loop target must be a list or string");
                        return;
                    }
                    vector<CfpValue> items;
                    if (seq.is_list()) {
                        items = seq.as_list()->items;   /* 拷贝一份，防止边遍历边改 */
                    } else {
                        const string &str = seq.as_str();
                        size_t pos = 0;
                        while (pos < str.size()) {
                            size_t st = pos;
                            u8_dec(str, pos);
                            items.push_back(CfpValue::Str(str.substr(st, pos - st)));
                        }
                    }
                    CfpVarEnv &scope = local ? *local : rt.env;
                    if (local == nullptr &&
                        std::find(rt.env_order.begin(), rt.env_order.end(), vname) == rt.env_order.end())
                        rt.env_order.push_back(vname);
                    for (auto &item : items) {
                        scope[vname] = item;
                        try { cfp_exec_block(rt, st->body, local); }
                        catch (BreakSignal &) { break; }
                        catch (ContinueSignal &) { continue; }
                    }
                    return;
                }
            }
        }
        long long times = -1;
        bool has_times = false;

        if (cfp_is_all_digits(cond)) {
            times = atoll(cond.c_str());
            has_times = true;
        } else if (cfp_is_ident(cond)) {
            bool ok = true;
            CfpValue v = cfp_eval(rt, cond, ln, local, &ok);
            if (ok && v.is_int()) {
                times = v.as_int();
                has_times = true;
            }
        }

        if (has_times) {
            /* 次数循环自动生成计数变量 i（1 到 times）；已有 i 就沿用 */
            CfpVarEnv &scope2 = local ? *local : rt.env;
            if (local == nullptr &&
                std::find(rt.env_order.begin(), rt.env_order.end(), "i") == rt.env_order.end())
                rt.env_order.push_back("i");
            for (long long k = 1; k <= times; k++) {
                scope2["i"] = CfpValue::Int(k);
                try { cfp_exec_block(rt, st->body, local); }
                catch (BreakSignal &) { break; }
                catch (ContinueSignal &) { continue; }
            }
            return;
        }

        rt.loop_count = 0;
        for (;;) {
            bool ok = true;
            CfpValue v = cfp_eval(rt, cond, ln, local, &ok);
            if (!ok) return;
            if (!v.truthy()) break;
            rt.loop_count++;
            if (rt.loop_count > CFP_MAX_LOOP) {
                rt.rt_err(ln, "循环执行次数过多，可能是死循环", "possible infinite loop");
                return;
            }
            try { cfp_exec_block(rt, st->body, local); }
            catch (BreakSignal &) { break; }
            catch (ContinueSignal &) { continue; }
        }
        return;
    }

    case SK::Break:
        throw BreakSignal{};

    case SK::Pass:
        return;

    case SK::Return: {
        if (st->expr.empty()) throw ReturnSignal{CfpValue::Nil()};
        bool ok = true;
        CfpValue v = cfp_eval(rt, st->expr, ln, local, &ok);
        if (!ok) throw ReturnSignal{CfpValue::Nil()};
        throw ReturnSignal{v};
    }

    case SK::FuncDef: {
        FuncInfo fi;
        fi.params = st->params;
        fi.body = st->body;
        rt.funcs[st->name] = fi;
        return;
    }

    case SK::Call: {
        bool ok = true;
        cfp_eval(rt, st->expr, ln, local, &ok);
        return;
    }

    case SK::Group:
        cfp_exec_block(rt, st->body, local);
        return;
    }
}

/* ============================================================
   11. 画布输出接口（JSON）
   ============================================================ */

string cfp_json_escape(const string &s) {
    string o;
    o.reserve(s.size() + 8);
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            case '"':  o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char b[8];
                    snprintf(b, sizeof(b), "\\u%04x", (unsigned)c);
                    o += b;
                } else {
                    o += (char)c;   /* 中文按 UTF-8 原样输出，JSON 支持 */
                }
        }
    }
    return o;
}

string cfp_result_json(const RunResult &r, int width, int line_height) {
    if (r.canvas_width > 0) width = r.canvas_width;
    if (r.line_height > 0) line_height = r.line_height;
    int text_bottom = 0;
    for (auto &d : r.draw_cmds) {
        if (d.y + d.size > text_bottom) text_bottom = d.y + d.size;
    }
    int height = text_bottom + 40;
    if (height < 320) height = 320;
    if (r.canvas_height > 0) height = r.canvas_height;

    string j = "{\n";
    j += "  \"ok\": ";
    j += r.ok() ? "true" : "false";
    j += ",\n";

    j += "  \"canvas\": {\"width\": " + to_string(width) +
         ", \"height\": " + to_string(height) +
         ", \"line_height\": " + to_string(line_height) + "},\n";

    j += "  \"cmds\": [";
    for (size_t i = 0; i < r.draw_cmds.size(); i++) {
        const DrawCmd &d = r.draw_cmds[i];
        if (i) j += ",";
        j += "\n    {\"text\": \"" + cfp_json_escape(d.text) + "\"";
        j += ", \"x\": " + to_string(d.x);
        j += ", \"y\": " + to_string(d.y);
        j += ", \"size\": " + to_string(d.size);
        j += ", \"color\": \"" + cfp_json_escape(d.color) + "\"}";
    }
    if (!r.draw_cmds.empty()) j += "\n  ";
    j += "],\n";

    j += "  \"output\": \"" + cfp_json_escape(r.output_text) + "\",\n";

    j += "  \"errors_cn\": [";
    for (size_t i = 0; i < r.err_cn.size(); i++) {
        if (i) j += ", ";
        j += "\"" + cfp_json_escape(r.err_cn[i]) + "\"";
    }
    j += "],\n";

    j += "  \"errors_en\": [";
    for (size_t i = 0; i < r.err_en.size(); i++) {
        if (i) j += ", ";
        j += "\"" + cfp_json_escape(r.err_en[i]) + "\"";
    }
    j += "]\n}\n";
    return j;
}

/* ============================================================
   12. 命令行入口 / 画布服务
   ============================================================ */

static bool read_all(const char *path, string &out) {
    ifstream fin(path, ios::binary);
    if (!fin) return false;
    stringstream ss;
    ss << fin.rdbuf();
    out = ss.str();
    return true;
}

static void cfp_usage() {
    cout << "CFP 解释器 (C++ 版) v1.2.0\n";
    cout << "用法：\n";
    cout << "  cfp <源码.cfp>            运行源码文件，输出到终端\n";
    cout << "  cfp -c \"CFP代码\"          直接运行一段代码\n";
    cout << "  cfp -j <源码.cfp>         输出画布 JSON（给前端画布用）\n";
    cout << "  cfp -j -c \"CFP代码\"       同上，代码从命令行给\n";
    cout << "  cfp --serve [端口]        启动画布服务，浏览器里直接跑代码\n";
    cout << "      可选：--page 页面路径   默认 CFP画布.html\n";
}

/* 页面文件缺失时用的内置极简画布页 */
static string cfp_builtin_page() {
    return string(
        "<!doctype html><meta charset=\"utf-8\"><title>CFP 画布</title>\n"
        "<body style=\"margin:0;font:14px/1.6 system-ui;background:#f5f5f7\">\n"
        "<div style=\"padding:10px\"><b>CFP 画布（内置简版）</b>　"
        "<button onclick=\"run()\">运行</button></div>\n"
        "<textarea id=\"code\" style=\"width:96%;height:180px;margin:0 2%\">打印(\"你好 CFP\")</textarea>\n"
        "<canvas id=\"cv\" width=\"1000\" height=\"400\" style=\"display:block;margin:8px 2%;background:#fff;border:1px solid #ddd\"></canvas>\n"
        "<script>\n"
        "async function run(){\n"
        "  const r=await fetch('/run',{method:'POST',body:document.getElementById('code').value});\n"
        "  draw(await r.json());\n"
        "}\n"
        "function draw(j){\n"
        "  const cv=document.getElementById('cv'),g=cv.getContext('2d');\n"
        "  cv.width=j.canvas.width;cv.height=j.canvas.height;\n"
        "  g.fillStyle='#fff';g.fillRect(0,0,cv.width,cv.height);\n"
        "  g.textBaseline='top';g.fillStyle='#000';\n"
        "  for(const c of j.cmds){g.font=c.size+'px sans-serif';g.fillStyle=c.color;g.fillText(c.text,c.x,c.y);}\n"
        "}\n"
        "run();\n"
        "</script>\n");
}

#ifndef _WIN32
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

static void http_send(int fd, const string &status, const string &type, const string &body) {
    string h = "HTTP/1.1 " + status + "\r\n";
    h += "Content-Type: " + type + "\r\n";
    h += "Content-Length: " + to_string(body.size()) + "\r\n";
    h += "Access-Control-Allow-Origin: *\r\n";
    h += "Access-Control-Allow-Headers: Content-Type\r\n";
    h += "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    h += "Cache-Control: no-store\r\n";
    h += "Connection: close\r\n\r\n";
    h += body;
    size_t off = 0;
    while (off < h.size()) {
        ssize_t n = send(fd, h.data() + off, h.size() - off, 0);
        if (n <= 0) break;
        off += (size_t)n;
    }
}

static void http_lower(string &s) {
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') s[i] = (char)(c - 'A' + 'a');
    }
}

static bool cfp_serve(int port, const string &page_path) {
    int sfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sfd < 0) { cerr << "错误：创建 socket 失败\n"; return false; }

    int on = 1;
    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));

    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   /* 只监听本机，外部访问不到 */
    addr.sin_port = htons((unsigned short)port);

    if (bind(sfd, (sockaddr *)&addr, sizeof(addr)) < 0) {
        cerr << "错误：端口 " << port << " 绑定失败（可能被占用，换个端口试试）\n";
        close(sfd);
        return false;
    }
    listen(sfd, 16);

    string probe;
    bool has_page = read_all(page_path.c_str(), probe);

    cout << "CFP 画布服务已启动\n";
    cout << "  画布页面： http://127.0.0.1:" << port << "/\n";
    cout << "  运行接口： POST http://127.0.0.1:" << port << "/run\n";
    cout << "  页面文件： " << page_path << (has_page ? "" : "（没找到，改用内置简版页面）") << "\n";
    cout << "按 Ctrl+C 停止\n" << flush;

    char tmp[8192];
    while (true) {
        int c = accept(sfd, nullptr, nullptr);
        if (c < 0) continue;

        string buf;
        size_t hdr_end = string::npos;
        while (true) {
            ssize_t n = recv(c, tmp, sizeof(tmp), 0);
            if (n <= 0) break;
            buf.append(tmp, (size_t)n);
            hdr_end = buf.find("\r\n\r\n");
            if (hdr_end != string::npos) break;
            if (buf.size() > 4u * 1024 * 1024) break;
        }
        if (hdr_end == string::npos) { close(c); continue; }

        string head = buf.substr(0, hdr_end);
        string body = buf.substr(hdr_end + 4);

        size_t sp1 = head.find(' ');
        size_t sp2 = (sp1 == string::npos) ? string::npos : head.find(' ', sp1 + 1);
        string method = (sp1 == string::npos) ? string("") : head.substr(0, sp1);
        string path = (sp2 == string::npos) ? string("/") : head.substr(sp1 + 1, sp2 - sp1 - 1);

        string low = head;
        http_lower(low);
        size_t cp = low.find("content-length:");
        if (cp != string::npos) {
            size_t need = (size_t)strtoull(head.c_str() + cp + 15, nullptr, 10);
            while (body.size() < need) {
                ssize_t n = recv(c, tmp, sizeof(tmp), 0);
                if (n <= 0) break;
                body.append(tmp, (size_t)n);
            }
        }

        if (method == "OPTIONS") {
            http_send(c, "204 No Content", "text/plain; charset=utf-8", "");
        } else if (method == "GET" && (path == "/" || path == "/index.html" || path == "/canvas")) {
            string html;
            if (!read_all(page_path.c_str(), html)) html = cfp_builtin_page();
            http_send(c, "200 OK", "text/html; charset=utf-8", html);
        } else if (method == "GET" && path == "/api/info") {
            http_send(c, "200 OK", "application/json; charset=utf-8",
                      "{\"name\":\"CFP\",\"version\":\"1.2.0\",\"impl\":\"cpp\",\"api\":[\"POST /run\"]}");
        } else if (method == "POST" && (path == "/run" || path == "/api/run")) {
            RunResult r = cfp_run(body);
            http_send(c, "200 OK", "application/json; charset=utf-8", cfp_result_json(r, 1000, 30));
        } else if (method == "GET" && path.rfind("/run", 0) == 0) {
            http_send(c, "400 Bad Request", "application/json; charset=utf-8",
                      "{\"ok\":false,\"error\":\"请用 POST /run，请求体直接放 CFP 源码\"}");
        } else {
            http_send(c, "404 Not Found", "application/json; charset=utf-8",
                      "{\"ok\":false,\"error\":\"没有这个地址\"}");
        }
        close(c);
    }
    return true;
}
#else
static bool cfp_serve(int port, const string &page_path) {
    (void)port;
    (void)page_path;
    cerr << "Windows 下暂不支持 --serve。请改用：cfp -j demo.cfp > demo.json\n"
         << "然后用浏览器打开 CFP画布.html，点「打开 JSON」加载。\n";
    return false;
}
#endif

int main(int argc, char **argv) {
    bool as_json = false;
    bool serve = false;
    int port = 8080;
    string page = "CFP画布.html";
    string code;
    string file;

    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a == "-j" || a == "--json") {
            as_json = true;
        } else if (a == "--serve") {
            serve = true;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') {
                port = atoi(argv[++i]);
            }
        } else if (a == "--port" && i + 1 < argc) {
            port = atoi(argv[++i]);
        } else if (a == "--page" && i + 1 < argc) {
            page = argv[++i];
        } else if (a == "-c" && i + 1 < argc) {
            code = argv[++i];
        } else if (a == "-h" || a == "--help") {
            cfp_usage();
            return 0;
        } else if (!a.empty() && a[0] == '-') {
            cerr << "错误：不认识的参数 " << a << "\n";
            cfp_usage();
            return 1;
        } else {
            file = a;
        }
    }

    if (serve) {
        /* 默认页面名对不上时自动找常见文件名，免得一开服务就是内置简版 */
        string probe;
        if (!read_all(page.c_str(), probe)) {
            for (const char *alt : {"CFP前端.html", "CFP画布.html", "index.html"}) {
                if (read_all(alt, probe)) {
                    page = alt;
                    break;
                }
            }
        }
        return cfp_serve(port, page) ? 0 : 1;
    }

    if (code.empty()) {
        if (file.empty()) {
            cfp_usage();
            return 0;
        }
        if (!read_all(file.c_str(), code)) {
            cerr << "错误：打不开文件：" << file << "\n";
            return 1;
        }
    }

    RunResult r = cfp_run(code);

    if (as_json) {
        cout << cfp_result_json(r, 1000, 30);
        return r.ok() ? 0 : 1;
    }

    for (auto &d : r.draw_cmds) cout << d.text << "\n";
    cout << r.output_text << "\n";
    return 0;
}