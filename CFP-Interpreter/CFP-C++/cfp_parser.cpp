#include "cfp_main.h"

/* ============================================================
   CFP 语法解析 + 运行入口
   ============================================================ */

static const string KW_IF     = "如果";
static const string KW_ELSEIF = "否则如果";
static const string KW_ELSE   = "否则";
static const string KW_LOOP   = "循环";
static const string KW_FOR    = "for";
static const string KW_PRINT  = "打印";
static const string KW_RET    = "返回";

/* 类型名：中文 + 英文短名 int / float / string / bool / list */
struct TypeAlias { const char *word; const char *canon; };
static const TypeAlias TYPE_ALIASES[] = {
    {"整数", "整数"}, {"int", "整数"},
    {"浮点", "浮点"}, {"float", "浮点"}, {"real", "浮点"},
    {"布尔", "布尔"}, {"bool", "布尔"}, {"BOOL", "布尔"},
    {"字符", "字符"}, {"string", "字符"}, {"str", "字符"}, {"char", "字符"},
    {"列表", "列表"}, {"list", "列表"},
    {nullptr, nullptr}
};

/* 识别开头的类型名，返回规范中文名，否则返回 "" */
static string cfp_type_word(const string &s, size_t &used) {
    used = 0;
    for (int k = 0; TYPE_ALIASES[k].word; k++) {
        string w = TYPE_ALIASES[k].word;
        if (s.compare(0, w.size(), w) != 0) continue;
        if ((unsigned char)w[0] < 0x80 && s.size() > w.size()) {
            unsigned char nx = (unsigned char)s[w.size()];
            if (isalnum(nx) || nx == '_' || nx >= 0x80) continue;   /* intx 不算 int */
        }
        used = w.size();
        return TYPE_ALIASES[k].canon;
    }
    return "";
}

/* ============================================================
   1. 函数头 / 形参
   ============================================================ */

/* 函数头前面写了 函数/定义/返回类型？这种写法已禁用 */
static bool bad_func_header(const string &text, string &head) {
    if (text.empty() || text.back() != ')') return false;
    size_t lp = text.find('(');
    if (lp == string::npos || lp == 0) return false;
    head = cfp_trim(text.substr(0, lp));
    if (cfp_starts_with(head, "函数") || cfp_starts_with(head, "定义")) return true;
    size_t used = 0;
    if (cfp_type_word(head, used).empty()) return false;
    return cfp_is_ident(cfp_trim(head.substr(used)));
}

static bool match_func_header(const string &text, string &name, string &param_str) {
    if (text.empty() || text.back() != ')') return false;
    size_t lp = text.find('(');
    if (lp == string::npos || lp == 0) return false;
    name = cfp_trim(text.substr(0, lp));
    if (!cfp_is_ident(name)) return false;
    param_str = text.substr(lp + 1, text.size() - lp - 2);
    if (param_str.find('(') != string::npos || param_str.find(')') != string::npos) return false;
    return true;
}

/* 匹配 “关键字 ( 内容 )”，允许关键字和左括号之间有空格 */
/* 拆分 列表下标赋值：a[0][1] -> name=a, idx={"0","1"} */
static bool split_index_target(const string &left, string &name, vector<string> &idxs) {
    string t = cfp_trim(left);
    if (t.empty() || t.back() != ']') return false;
    size_t lb = t.find('[');
    if (lb == string::npos || lb == 0) return false;
    name = cfp_trim(t.substr(0, lb));
    if (!cfp_is_ident(name)) return false;
    size_t i = lb;
    while (i < t.size() && t[i] == '[') {
        int depth = 0;
        size_t j = i;
        while (j < t.size()) {
            if (t[j] == '[') depth++;
            else if (t[j] == ']') {
                depth--;
                if (depth == 0) break;
            }
            j++;
        }
        if (j >= t.size()) return false;
        string inner = cfp_trim(t.substr(i + 1, j - i - 1));
        if (inner.empty()) return false;
        idxs.push_back(inner);
        i = j + 1;
    }
    return i == t.size() && !idxs.empty();
}

/* 判断是不是一条调用语句 f(x) 或 对象.方法(x) */
static bool match_call_target(const string &text, string &target) {
    if (text.empty() || text.back() != ')') return false;
    size_t lp = text.find('(');
    if (lp == string::npos || lp == 0) return false;
    string t = cfp_trim(text.substr(0, lp));
    if (cfp_is_ident(t)) { target = t; return true; }
    vector<string> parts = cfp_split_top_level(t, '.');
    if (parts.size() < 2) return false;
    for (auto &q : parts) {
        if (!cfp_is_ident(cfp_trim(q))) return false;
    }
    target = t;
    return true;
}

static bool match_kw_paren(const string &s, const string &kw, string &inner) {
    if (!cfp_starts_with(s, kw)) return false;
    size_t i = kw.size();
    while (i < s.size() && isspace((unsigned char)s[i])) i++;
    if (i >= s.size() || s[i] != '(') return false;
    size_t rp = s.rfind(')');
    if (rp == string::npos || rp < i) return false;
    inner = s.substr(i + 1, rp - i - 1);
    return true;
}

static bool parse_params(const string &param_str, int ln, Runtime &rt,
                         vector<pair<string, string>> &out) {
    out.clear();
    string t = cfp_trim(param_str);
    if (t.empty()) return true;

    for (const string &raw : cfp_split_top_level(t, ',')) {
        string p = cfp_trim(raw);
        if (p.empty()) continue;
        string ptype, pname;
        size_t used = 0;
        string ty = cfp_type_word(p, used);
        if (!ty.empty()) {
            string rem = cfp_trim(p.substr(used));
            if (!rem.empty() && cfp_is_ident(rem)) ptype = ty;
        }
        pname = ptype.empty() ? p : cfp_trim(p.substr(ptype.size()));
        if (!cfp_is_ident(pname)) {
            rt.err(ln, "形参「" + p + "」写得不对，要写变量名，或者 类型 变量名",
                   "bad parameter '" + p + "'");
            return false;
        }
        out.emplace_back(ptype, pname);
    }
    return true;
}

/* ============================================================
   2. 单条语句
   ============================================================ */

/* 条件里的单个 = 当成相等比较：如果(a=3) 等价于 如果(a==3) */
static string cfp_cond_eq(const string &c) {
    int i = cfp_find_top_eq(c);
    if (i < 0) return c;
    return c.substr(0, i + 1) + "=" + c.substr(i + 1);
}

static StmtPtr parse_statement(const string &s, int ln, Runtime &rt) {
    auto mk = [&](SK k) {
        auto p = make_shared<Stmt>();
        p->kind = k;
        p->ln = ln;
        return p;
    };

    if (s == "break" || s == "跳出" || s == "退出循环" || s == "stop") return mk(SK::Break);
    if (s == "continue" || s == "跳过本次" || s == "继续" || s == "next") return mk(SK::Continue);
    if (s == "pass" || s == "跳过" || s == "什么都不做" || s == "skip") return mk(SK::Pass);

    if (cfp_starts_with(s, KW_RET)) {
        string v = cfp_trim(s.substr(KW_RET.size()));
        if (v.empty()) {
            rt.err(ln, "返回 后面必须写要返回的值；函数没有返回值就把 返回 整个省掉",
                   "return needs a value; omit it entirely if nothing is returned");
            return nullptr;
        }
        auto p = mk(SK::Return);
        p->expr = v;
        return p;
    }
    if (s == "ret" || cfp_starts_with(s, "ret ") || cfp_starts_with(s, "ret(")) {
        string v = cfp_trim(s.substr(3));
        if (v.empty()) {
            rt.err(ln, "返回 后面必须写要返回的值；函数没有返回值就把 返回 整个省掉",
                   "return needs a value; omit it entirely if nothing is returned");
            return nullptr;
        }
        auto p = mk(SK::Return);
        p->expr = v;
        return p;
    }
    if (cfp_starts_with(s, "return")) {
        string v = cfp_trim(s.substr(6));
        if (v.empty()) {
            rt.err(ln, "返回 后面必须写要返回的值；函数没有返回值就把 返回 整个省掉",
                   "return needs a value; omit it entirely if nothing is returned");
            return nullptr;
        }
        auto p = mk(SK::Return);
        p->expr = v;
        return p;
    }

    /* 导入 画布 / import 画布 */
    for (const string &kw : {string("导入"), string("import"), string("加载")}) {
        if (s == kw || cfp_starts_with(s, kw + " ") || cfp_starts_with(s, kw + "(") ||
            cfp_starts_with(s, kw + "（")) {
            string rest = cfp_trim(s.substr(kw.size()));
            bool trimming = true;
            while (trimming && !rest.empty()) {
                trimming = false;
                if (rest.front() == '(') { rest = cfp_trim(rest.substr(1)); trimming = true; }
                else if (cfp_starts_with(rest, "（")) { rest = cfp_trim(rest.substr(3)); trimming = true; }
                else if (cfp_starts_with(rest, "\"") || cfp_starts_with(rest, "'") ||
                         cfp_starts_with(rest, "\xE2\x80\x9C")) {
                    rest = cfp_trim(rest.substr(rest[0] == '\xE2' ? 3 : 1)); trimming = true;
                }
                if (rest.empty()) break;
                if (rest.back() == ')') { rest = cfp_trim(rest.substr(0, rest.size() - 1)); trimming = true; }
                else if (cfp_ends_with(rest, "）")) { rest = cfp_trim(rest.substr(0, rest.size() - 3)); trimming = true; }
                else if (rest.back() == '"' || rest.back() == '\'' ||
                         cfp_ends_with(rest, "\xE2\x80\x9D")) {
                    size_t cut = cfp_ends_with(rest, "\xE2\x80\x9D") ? 3 : 1;
                    rest = cfp_trim(rest.substr(0, rest.size() - cut)); trimming = true;
                }
            }
            if (rest == "画布" || rest == "canvas" || rest == "Canvas") {
                auto p = mk(SK::CanvasImport);
                return p;
            }
            if (rest.empty()) {
                rt.err(ln, "导入 后面要写模块名，例如 导入 画布", "'import' needs a module name");
                return nullptr;
            }
            rt.err(ln, "没有名为「" + rest + "」的模块，目前只支持：导入 画布",
                   "no module '" + rest + "', only '导入 画布' is supported");
            return nullptr;
        }
    }

    /* CFP width = 900 / CFP height = 600 / CFP line_height = 30 */
    if (cfp_starts_with(s, "CFP") && s.size() > 3 &&
        (s[3] == ' ' || s[3] == '\t' || s[3] == '.')) {
        string body = cfp_trim(s.substr(3));
        if (!body.empty() && body[0] == '.') body = cfp_trim(body.substr(1));
        size_t eqpos = body.find('=');
        string key = "";
        string val = "";
        if (eqpos == string::npos) {
            rt.err(ln, "画布设置要写成 CFP width = 900 / CFP height = 600 / CFP line_height = 30",
                   "canvas setting must be 'CFP width = 900' style");
            return nullptr;
        }
        key = cfp_trim(body.substr(0, eqpos));
        val = cfp_trim(body.substr(eqpos + 1));
        if (key == "宽度") key = "width";
        else if (key == "高度") key = "height";
        else if (key == "行距") key = "line_height";
        else if (key == "line-height") key = "line_height";
        if (key != "width" && key != "height" && key != "line_height") {
            rt.err(ln, "画布设置只认 CFP width / height / line_height（也可以写 宽度/高度/行距）",
                   "canvas setting supports width / height / line_height only");
            return nullptr;
        }
        if (val.empty()) {
            rt.err(ln, "CFP " + key + " 等号右边不能为空", "CFP " + key + " needs a value");
            return nullptr;
        }
        auto p = mk(SK::CanvasSet);
        p->name = key;
        p->expr = val;
        return p;
    }

    /* 打印 / print */
    for (const string &kw : {KW_PRINT, string("say"), string("print")}) {
        string inner;
        if (match_kw_paren(s, kw, inner)) {
            vector<string> raw_items;
            for (const string &x : cfp_split_top_level(inner, ',')) raw_items.push_back(cfp_trim(x));
            if (raw_items.size() == 1 && raw_items[0].empty()) {
                rt.err(ln, "打印内容不能为空", "print content cannot be empty");
                return nullptr;
            }
            auto p = mk(SK::Print);
            string tg, col;
            for (const string &x : raw_items) {
                if (cfp_style_tag(x, tg)) {
                    if (!p->tag.empty()) {
                        rt.err(ln, "打印 里标题级只能写一个（h1~h6 挑一个）",
                               "only one heading tag per 打印");
                        return nullptr;
                    }
                    p->tag = tg;
                    continue;
                }
                {
                    string t2 = cfp_trim(x);
                    bool looks_tag = false;
                    if (t2.size() == 2 && (t2[0] == 'h' || t2[0] == 'H') && t2[1] >= '0' && t2[1] <= '9') looks_tag = true;
                    if (cfp_starts_with(t2, "标题") && t2.size() == string("标题").size() + 1 &&
                        t2.back() >= '0' && t2.back() <= '9') looks_tag = true;
                    if (looks_tag) {
                        rt.err(ln, "标题级只支持 h1~h6（h" + string(1, t2.back()) + " 不存在）",
                               "heading tag must be h1~h6");
                        return nullptr;
                    }
                }
                if (cfp_style_color(x, col)) {
                    if (!p->color.empty()) {
                        rt.err(ln, "打印 里颜色只能写一个", "only one color per 打印");
                        return nullptr;
                    }
                    p->color = col;
                    continue;
                }
                p->items.push_back(x);
            }
            if (p->items.empty()) {
                rt.err(ln, "打印内容不能为空", "print content cannot be empty");
                return nullptr;
            }
            return p;
        }
        if (cfp_starts_with(s, kw + "(")) {
            rt.err(ln, kw + " 缺少右括号 )", kw + " missing right bracket )");
            return nullptr;
        }
    }

    /* 删除(x) / delete(x) 手动释放堆变量 */
    for (const string &kw : {string("删除"), string("delete")}) {
        if (cfp_starts_with(s, kw + "(") && s.back() == ')') {
            string inner = cfp_trim(s.substr(kw.size() + 1, s.size() - kw.size() - 2));
            if (cfp_is_ident(inner)) {
                auto p = mk(SK::Free);
                p->name = inner;
                return p;
            }
        }
    }

    /* 堆 类型 名 = 值 / new 类型 名 = 值 */
    for (const string &kw : {string("堆"), string("new")}) {
        if (cfp_starts_with(s, kw) && s.size() > kw.size()) {
            unsigned char nx = (unsigned char)s[kw.size()];
            if (isalnum(nx) || nx == '_' || nx >= 0x80) continue;
            auto inner = parse_statement(cfp_trim(s.substr(kw.size())), ln, rt);
            if (!inner) return nullptr;
            if (inner->kind != SK::Decl) {
                rt.err(ln, kw + " 后面要跟变量声明，例如 堆 int a = 2",
                       "'" + kw + "' must be followed by a declaration");
                return nullptr;
            }
            inner->is_heap = true;
            return inner;
        }
    }

    /* 变量声明（中文类型名，或 int / float / string / bool / list） */
    {
        size_t tused = 0;
        string t = cfp_type_word(s, tused);
        if (!t.empty() && s.find('=') != string::npos &&
            !cfp_starts_with(cfp_trim(s.substr(tused)), "(")) {
            string rest = cfp_trim(s.substr(tused));
            vector<string> parts = cfp_split_top_level(rest, '=');
            if (parts.size() < 2) {
                rt.err(ln, "变量声明必须写成「" + t + " 名字 = 值」",
                       "declaration must be '" + t + " name = value'");
                return nullptr;
            }
            string name = cfp_trim(parts[0]);
            string expr;
            for (size_t i = 1; i < parts.size(); i++) {
                if (i > 1) expr += "=";
                expr += parts[i];
            }
            expr = cfp_trim(expr);
            if (name.empty()) {
                rt.err(ln, "变量名不能为空", "variable name cannot be empty");
                return nullptr;
            }
            if (!cfp_is_ident(name)) {
                rt.err(ln, "变量名「" + name + "」不合法", "invalid variable name '" + name + "'");
                return nullptr;
            }
            if (expr.empty()) {
                rt.err(ln, "等号右边不能为空", "right side cannot be empty");
                return nullptr;
            }
            auto p = mk(SK::Decl);
            p->type_name = t;
            p->name = name;
            p->expr = expr;
            return p;
        }
    }

    /* 类型关键字开头但不是合法声明 */
    {
        size_t tused = 0;
        string t = cfp_type_word(s, tused);
        string fn2, ps2;
        if (!t.empty() && !match_func_header(s, fn2, ps2)) {
            rt.err(ln, "变量声明必须写成「" + t + " 名字 = 值」", "declaration must be '" + t + " name = value'");
            return nullptr;
        }
    }

    /* 赋值（含 += -= *= /=） */
    int eq = cfp_find_top_eq(s);
    if (eq > 0) {
        string left = cfp_trim(s.substr(0, eq));
        string right = cfp_trim(s.substr(eq + 1));
        string op;
        if (!left.empty()) {
            char last = left.back();
            if (last == '+' || last == '-' || last == '*' || last == '/') {
                op = string(1, last);
                left = cfp_trim(left.substr(0, left.size() - 1));
            }
        }
        if (left.empty() || right.empty()) {
            rt.err(ln, "赋值语句左边或右边为空", "assignment with empty side");
            return nullptr;
        }
        if (!cfp_is_ident(left)) {
            /* 列表下标赋值：a[0] = 1 / a[0] += 1 */
            string iname;
            vector<string> idxs;
            if (split_index_target(left, iname, idxs)) {
                auto p2 = mk(SK::SetIndex);
                p2->name = iname;
                p2->items = idxs;
                p2->expr = right;
                p2->op = op;
                return p2;
            }
            rt.err(ln, "赋值左边「" + left + "」不是合法变量名或列表下标",
                   "invalid assignment target '" + left + "'");
            return nullptr;
        }
        auto p = mk(SK::Assign);
        p->name = left;
        p->expr = right;
        p->op = op;
        return p;
    }

    /* go(行号) / 跳转(行号) */
    for (const string &kw : {string("go"), string("跳转")}) {
        if (cfp_starts_with(s, kw + "(") && s.back() == ')') {
            string inner = cfp_trim(s.substr(kw.size() + 1, s.size() - kw.size() - 2));
            if (inner.empty()) {
                rt.err(ln, kw + " 里面要写行号，例如 " + kw + "(10)",
                       "'" + kw + "' needs a line number");
                return nullptr;
            }
            auto p = mk(SK::Go);
            p->expr = inner;
            return p;
        }
    }

    /* 函数调用语句（支持 对象.方法(...)） */
    {
        string target;
        if (match_call_target(s, target)) {
            auto p2 = mk(SK::Call);
            p2->expr = s;
            return p2;
        }
    }
    string fname, pstr;
    if (match_func_header(s, fname, pstr)) {
        auto p = mk(SK::Call);
        p->expr = s;
        return p;
    }

    rt.err(ln, "无法识别的语句「" + s + "」", "unrecognized statement '" + s + "'");
    return nullptr;
}

/* ============================================================
   3. 语句序列 -> AST
   ============================================================ */

/* 循环 i 从 1 到 10 */

static void parse_body_inner(const vector<TreeNodePtr> &nodes, Runtime &rt, vector<StmtPtr> &ast);

static void parse_body_inner(const vector<TreeNodePtr> &nodes, Runtime &rt, vector<StmtPtr> &ast) {
    size_t i = 0, n = nodes.size();

    while (i < n) {
        TreeNodePtr nd = nodes[i];

        /* ---------- 普通代码行 ---------- */
        if (!nd->is_block) {
            const string &s = nd->code;
            int ln = nd->ln;

            string tmp;
            if (match_kw_paren(s, KW_IF, tmp) || match_kw_paren(s, KW_LOOP, tmp) ||
                match_kw_paren(s, KW_FOR, tmp)) {
                rt.err(ln, "「" + s + "」后面缺少代码块 { }", "'" + s + "' missing block { }");
                i++;
                continue;
            }
            if (cfp_starts_with(s, KW_ELSE)) {
                rt.err(ln, "否则/否则如果 前面没有对应的如果", "else without matching if");
                i++;
                continue;
            }

            StmtPtr st = parse_statement(s, ln, rt);
            if (st) ast.push_back(st);
            i++;
            continue;
        }

        /* ---------- 代码块 ---------- */
        string hs = nd->header;
        int ln = nd->header.empty() ? nd->ln : nd->header_ln;

        /* 0) 关键字后面忘了括号 */
        if (!hs.empty() && (hs == "如果" || hs == "循环" || hs == "for" ||
                            (cfp_starts_with(hs, "如果") && hs.find('(') == string::npos))) {
            rt.err(ln, "「" + hs + "」后面要写括号，例如 如果(条件) { }",
                   "'" + hs + "' needs parentheses");
            i++;
            continue;
        }

        /* 0) 不带括号的循环写法：只提示，不支持 */
        {
            string t = cfp_trim(hs);
            bool is_loop_kw = cfp_starts_with(t, "循环") || cfp_starts_with(t, "for");
            if (is_loop_kw && t.find('(') == string::npos) {
                size_t sp = t.find_first_of(" \t");
                if (sp != string::npos) {
                    string rest = cfp_trim(t.substr(sp));
                    if (cfp_starts_with(rest, "从") || cfp_starts_with(rest, "在") ||
                        cfp_starts_with(rest, "in") || !rest.empty()) {
                        rt.err(ln,
                               "循环要写成括号形式：循环(10)、循环(条件)、"
                               "循环(整数 i = 1, i <= 10, i += 1)、循环(i in 列表)",
                               "loop header must use parentheses");
                        i++;
                        continue;
                    }
                }
            }
        }

        /* 1) 如果 / 否则如果 / 否则 */
        string cond;
        if (!nd->header.empty() && match_kw_paren(hs, KW_IF, cond)) {
            auto p = make_shared<Stmt>();
            p->kind = SK::If;
            p->ln = ln;

            IfBranch br;
            br.cond = cfp_cond_eq(cond);
            parse_body_inner(nd->body, rt, br.body);
            p->branches.push_back(br);
            i++;

            while (i < n && nodes[i]->is_block) {
                TreeNodePtr nx = nodes[i];
                string c2;
                if (!nx->header.empty() && match_kw_paren(nx->header, KW_ELSEIF, c2)) {
                    IfBranch b2;
                    b2.cond = cfp_cond_eq(c2);
                    parse_body_inner(nx->body, rt, b2.body);
                    p->branches.push_back(b2);
                    i++;
                    continue;
                }
                if (cfp_starts_with(nx->header, KW_ELSE)) {
                    IfBranch b3;
                    b3.is_else = true;
                    parse_body_inner(nx->body, rt, b3.body);
                    p->branches.push_back(b3);
                    i++;
                    continue;
                }
                break;
            }
            ast.push_back(p);
            continue;
        }

        /* 2) 循环 / for */
        if (!nd->header.empty() &&
            (match_kw_paren(hs, KW_LOOP, cond) || match_kw_paren(hs, KW_FOR, cond))) {
            string c = cfp_trim(cond);
            if (c.empty()) {
                rt.err(ln, "循环条件不能为空", "loop condition cannot be empty");
                i++;
                continue;
            }
            /* 遍历：循环(i in 列表) / 循环(i 在 列表) */
            {
                size_t ip = c.find(" in ");
                if (ip == string::npos) {
                    size_t q = c.find(" 在 ");
                    if (q != string::npos) ip = q;
                }
                if (ip != string::npos) {
                    string var = cfp_trim(c.substr(0, ip));
                    string it = cfp_trim(c.substr(ip + 4));
                    if (cfp_is_ident(var) && !it.empty()) {
                        auto p = make_shared<Stmt>();
                        p->kind = SK::LoopIter;
                        p->ln = ln;
                        p->name = var;
                        p->expr = it;
                        parse_body_inner(nd->body, rt, p->body);
                        ast.push_back(p);
                        i++;
                        continue;
                    }
                }
            }

            /* 三段 for：循环(整数 i = 1, i <= 10, i += 1) */
            {
                vector<string> parts = cfp_split_top_level(c, ',');
                if (parts.size() == 3) {
                    string a = cfp_trim(parts[0]);
                    string b = cfp_trim(parts[1]);
                    string d = cfp_trim(parts[2]);
                    size_t eq = a.find('=');
                    if (eq == string::npos || b.empty() || d.empty()) {
                        rt.err(ln, "循环(初值, 条件, 更新) 三段都要写，例如 循环(整数 i = 1, i <= 10, i += 1)",
                               "for-loop needs three parts");
                        i++;
                        continue;
                    }
                    string lhs = cfp_trim(a.substr(0, eq));
                    string rhs = cfp_trim(a.substr(eq + 1));
                    string ty;
                    size_t lused = 0;
                    string t0 = cfp_type_word(lhs, lused);
                    if (!t0.empty() && cfp_is_ident(cfp_trim(lhs.substr(lused)))) {
                        ty = t0;
                        lhs = cfp_trim(lhs.substr(lused));
                    }
                    if (!cfp_is_ident(lhs) || rhs.empty()) {
                        rt.err(ln, "循环的第一段要写成 变量 = 初值，例如 整数 i = 1",
                               "bad for-loop initializer");
                        i++;
                        continue;
                    }
                    auto p = make_shared<Stmt>();
                    p->kind = SK::LoopCFor;
                    p->ln = ln;
                    p->name = lhs;
                    p->type_name = ty;
                    p->init_expr = rhs;
                    p->cond = b;
                    string uop;
                    for (const string &o : {string("+="), string("-="), string("*="), string("/=")}) {
                        size_t q = d.find(o);
                        if (q != string::npos && q > 0) { uop = string(1, o[0]); break; }
                    }
                    if (uop.empty()) {
                        size_t q = d.find('=');
                        if (q == string::npos) {
                            rt.err(ln, "循环的第三段要写成 变量 += 1 或 变量 = 变量 + 1",
                                   "bad for-loop update");
                            i++;
                            continue;
                        }
                        uop = "=";
                        p->upd_expr = cfp_trim(d.substr(q + 1));
                    } else {
                        size_t q = d.find(uop + "=");
                        p->upd_expr = cfp_trim(d.substr(q + 2));
                    }
                    p->upd_op = uop;
                    parse_body_inner(nd->body, rt, p->body);
                    ast.push_back(p);
                    i++;
                    continue;
                }
            }

            auto p = make_shared<Stmt>();
            p->kind = SK::Loop;
            p->ln = ln;
            p->cond = c;
            parse_body_inner(nd->body, rt, p->body);
            ast.push_back(p);
            i++;
            continue;
        }

        /* 3) 函数定义（不许写前缀） */
        {
            string head;
            if (!hs.empty() && bad_func_header(hs, head)) {
                rt.err(ln,
                       "函数定义别写「" + head + "」这种前缀，直接写 名字(参数) { }，例如 加(a, b) { 返回 a + b }",
                       "no prefix before function name");
                i++;
                continue;
            }
        }
        string fname, pstr;
        if (!hs.empty() && match_func_header(hs, fname, pstr)) {
            vector<pair<string, string>> params;
            if (parse_params(pstr, ln, rt, params)) {
                auto p = make_shared<Stmt>();
                p->kind = SK::FuncDef;
                p->ln = ln;
                p->name = fname;
                p->params = params;
                parse_body_inner(nd->body, rt, p->body);
                ast.push_back(p);
            }
            i++;
            continue;
        }

        /* 4) 孤立的 否则 块 */
        if (cfp_starts_with(hs, KW_ELSE)) {
            rt.err(ln, "否则/否则如果 前面没有对应的如果", "else without matching if");
            i++;
            continue;
        }

        /* 5) 匿名块 -> 语句组 */
        {
            auto p = make_shared<Stmt>();
            p->kind = SK::Group;
            p->ln = ln;
            parse_body_inner(nd->body, rt, p->body);
            ast.push_back(p);
            i++;
        }
    }
}

vector<StmtPtr> cfp_parse_body(const vector<TreeNodePtr> &nodes, Runtime &rt) {
    vector<StmtPtr> ast;
    parse_body_inner(nodes, rt, ast);
    return ast;
}

/* ============================================================
   4. 函数预登记（支持先调用后定义）
   ============================================================ */

void cfp_register_functions(Runtime &rt, const vector<StmtPtr> &ast) {
    for (auto &st : ast) {
        if (st->kind == SK::FuncDef) {
            FuncInfo fi;
            fi.params = st->params;
            fi.body = st->body;
            rt.funcs[st->name] = fi;
        } else if (st->kind == SK::Group) {
            cfp_register_functions(rt, st->body);
        }
    }
}

/* ============================================================
   5. 运行入口
   ============================================================ */

static vector<string> dedup(const vector<string> &in) {
    vector<string> out;
    for (auto &x : in) {
        bool seen = false;
        for (auto &y : out) if (x == y) { seen = true; break; }
        if (!seen) out.push_back(x);
    }
    return out;
}

/* ============================================================
   4.5 无限递归静态检测（执行前就报错）
   ============================================================ */

static bool cfp_expr_calls(const string &expr, const string &fname) {
    if (expr.empty()) return false;
    size_t p = 0;
    while ((p = expr.find(fname, p)) != string::npos) {
        bool left_ok = (p == 0);
        if (!left_ok) {
            unsigned char c = (unsigned char)expr[p - 1];
            left_ok = !(isalnum(c) || c == '_' || c >= 0x80);
        }
        size_t q = p + fname.size();
        while (q < expr.size() && isspace((unsigned char)expr[q])) q++;
        if (left_ok && q < expr.size() && expr[q] == '(') return true;
        p += fname.size();
    }
    return false;
}

static bool cfp_has_branch(const vector<StmtPtr> &body) {
    for (auto &st : body) {
        if (!st) continue;
        if (st->kind == SK::If || st->kind == SK::Loop || st->kind == SK::LoopCount ||
            st->kind == SK::LoopIter || st->kind == SK::LoopCFor)
            return true;
    }
    return false;
}

static void cfp_scan_rec(const vector<StmtPtr> &body, const string &fname,
                         bool conditional, int &hit) {
    for (auto &st : body) {
        if (!st) continue;
        vector<string> exprs;
        if (!st->expr.empty()) exprs.push_back(st->expr);
        if (!st->cond.empty()) exprs.push_back(st->cond);
        for (auto &it : st->items) exprs.push_back(it);
        if (st->kind == SK::LoopCFor) {
            if (!st->init_expr.empty() && !conditional && cfp_expr_calls(st->init_expr, fname))
                hit = st->ln;
        }
        for (auto &e : exprs)
            if (!conditional && cfp_expr_calls(e, fname) && !hit) hit = st->ln;

        if (st->kind == SK::If) {
            for (auto &br : st->branches) cfp_scan_rec(br.body, fname, true, hit);
            continue;
        }
        if (st->kind == SK::Loop || st->kind == SK::LoopCount ||
            st->kind == SK::LoopIter || st->kind == SK::LoopCFor) {
            cfp_scan_rec(st->body, fname, true, hit);
            continue;
        }
        if (st->kind == SK::Return || st->kind == SK::Break || st->kind == SK::Continue)
            break;   /* 后面同层代码不可达 */
    }
}

static void cfp_check_infinite_recursion(const vector<StmtPtr> &ast, Runtime &rt) {
    for (auto &st : ast) {
        if (!st || st->kind != SK::FuncDef) continue;
        if (cfp_has_branch(st->body)) continue;   /* 有判断/循环：可能存在出口，不拦 */
        int hit = 0;
        cfp_scan_rec(st->body, st->name, false, hit);
        if (hit) {
            rt.err(hit, "函数「" + st->name + "」在自己里面直接调用自己，没有停止条件，会无限递归",
                   "infinite recursion in '" + st->name + "'");
        }
    }
}

RunResult cfp_run(const string &code_text) {
    Runtime rt;

    auto lines = cfp_preprocess(code_text);
    auto tree = cfp_build_tree(lines, rt);
    auto ast = cfp_parse_body(tree, rt);

    cfp_register_functions(rt, ast);

    if (rt.err_cn.empty()) cfp_check_infinite_recursion(ast, rt);

    if (rt.err_cn.empty()) {
        int total_lines = 1;
        for (char c : code_text) if (c == '\n') total_lines++;
        try {
            cfp_exec_toplevel(rt, ast, total_lines);
        } catch (BreakSignal &) {
            rt.rt_err(0, "break 出现在循环外", "break used outside loop");
        } catch (ReturnSignal &) {
            rt.rt_err(0, "返回 出现在函数外", "return used outside function");
        }
    }

    /* 程序运行完毕：没有手动删除的堆变量自动回收 */
    for (auto &n : rt.heap_objs) rt.env.erase(n);
    rt.heap_objs.clear();

    rt.err_cn = dedup(rt.err_cn);
    rt.err_en = dedup(rt.err_en);

    vector<string> buf;
    if (!rt.err_cn.empty()) {
        buf.push_back("===== 中文报错区 =====");
        for (auto &e : rt.err_cn) buf.push_back(e);
    }
    if (!rt.err_en.empty()) {
        buf.push_back("===== English Error Area =====");
        for (auto &e : rt.err_en) buf.push_back(e);
    }
    if (rt.err_cn.empty()) buf.push_back("✅ 运行成功，无报错");

    string vars = "{";
    bool first = true;
    for (auto &name : rt.env_order) {
        auto it = rt.env.find(name);
        if (it == rt.env.end()) continue;
        if (!first) vars += ", ";
        first = false;
        vars += "'" + name + "': " + cfp_py_repr(it->second);
    }
    vars += "}";
    buf.push_back("\n【全部变量】" + vars);

    string out;
    for (size_t i = 0; i < buf.size(); i++) {
        if (i) out += "\n";
        out += buf[i];
    }

    RunResult r;
    r.output_text = out;
    r.draw_cmds = rt.draw_cmds;
    r.err_cn = rt.err_cn;
    r.err_en = rt.err_en;
    r.canvas_width = rt.canvas_w;
    r.canvas_height = rt.canvas_h;
    r.line_height = rt.canvas_lh;
    return r;
}
