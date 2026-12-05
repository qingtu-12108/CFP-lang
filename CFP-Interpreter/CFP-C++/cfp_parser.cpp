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

static const char *TYPE_WORDS[] = {"整数", "浮点", "布尔", "字符", "列表", nullptr};

/* ============================================================
   1. 函数头 / 形参
   ============================================================ */

static bool match_func_header(const string &text, string &name, string &param_str) {
    if (text.empty() || text.back() != ')') return false;
    size_t lp = text.find('(');
    if (lp == string::npos || lp == 0) return false;
    name = cfp_trim(text.substr(0, lp));
    /* 允许前面带返回类型：整数 阶乘(整数 n) */
    for (int k = 0; TYPE_WORDS[k]; k++) {
        string ty = TYPE_WORDS[k];
        if (name.size() > ty.size() && cfp_starts_with(name, ty)) {
            string rest = cfp_trim(name.substr(ty.size()));
            if (cfp_is_ident(rest)) { name = rest; break; }
        }
    }
    if (!cfp_is_ident(name)) return false;
    param_str = text.substr(lp + 1, text.size() - lp - 2);
    if (param_str.find('(') != string::npos || param_str.find(')') != string::npos) return false;
    return true;
}

/* 匹配 “关键字 ( 内容 )”，允许关键字和左括号之间有空格 */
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
        for (int k = 0; TYPE_WORDS[k]; k++) {
            string ty = TYPE_WORDS[k];
            if (cfp_starts_with(p, ty)) { ptype = ty; break; }
        }
        if (ptype.empty()) {
            rt.err(ln, "形参「" + p + "」缺少类型，必须写成 字符 msg 这种格式（整数/浮点/布尔/字符）",
                   "parameter '" + p + "' missing type (integer/float/boolean/char)");
            return false;
        }
        pname = cfp_trim(p.substr(ptype.size()));
        if (pname.empty()) {
            rt.err(ln, "形参「" + p + "」缺少变量名", "parameter '" + p + "' missing name");
            return false;
        }
        out.emplace_back(ptype, pname);
    }
    return true;
}

/* ============================================================
   2. 单条语句
   ============================================================ */

static StmtPtr parse_statement(const string &s, int ln, Runtime &rt) {
    auto mk = [&](SK k) {
        auto p = make_shared<Stmt>();
        p->kind = k;
        p->ln = ln;
        return p;
    };

    if (s == "break") return mk(SK::Break);
    if (s == "pass") return mk(SK::Pass);

    if (cfp_starts_with(s, KW_RET)) {
        auto p = mk(SK::Return);
        p->expr = cfp_trim(s.substr(KW_RET.size()));
        return p;
    }
    if (cfp_starts_with(s, "return")) {
        auto p = mk(SK::Return);
        p->expr = cfp_trim(s.substr(6));
        return p;
    }

    /* 打印 / print */
    for (const string &kw : {KW_PRINT, string("print")}) {
        string inner;
        if (match_kw_paren(s, kw, inner)) {
            vector<string> items;
            for (const string &x : cfp_split_top_level(inner, ',')) items.push_back(cfp_trim(x));
            if (items.size() == 1 && items[0].empty()) {
                rt.err(ln, "打印内容不能为空", "print content cannot be empty");
                return nullptr;
            }
            auto p = mk(SK::Print);
            p->items = items;
            return p;
        }
        if (cfp_starts_with(s, kw + "(")) {
            rt.err(ln, kw + " 缺少右括号 )", kw + " missing right bracket )");
            return nullptr;
        }
    }

    /* 变量声明 */
    for (int k = 0; TYPE_WORDS[k]; k++) {
        string t = TYPE_WORDS[k];
        if (cfp_starts_with(s, t) && s.find('=') != string::npos &&
            !cfp_starts_with(s, t + "(")) {
            string rest = cfp_trim(s.substr(t.size()));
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
    for (int k = 0; TYPE_WORDS[k]; k++) {
        string t = TYPE_WORDS[k];
        string fn2, ps2;
        if (cfp_starts_with(s, t) && !match_func_header(s, fn2, ps2)) {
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
            rt.err(ln, "赋值左边「" + left + "」不是合法变量名", "invalid assignment target '" + left + "'");
            return nullptr;
        }
        auto p = mk(SK::Assign);
        p->name = left;
        p->expr = right;
        p->op = op;
        return p;
    }

    /* 函数调用语句 */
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

        /* 1) 如果 / 否则如果 / 否则 */
        string cond;
        if (!nd->header.empty() && match_kw_paren(hs, KW_IF, cond)) {
            auto p = make_shared<Stmt>();
            p->kind = SK::If;
            p->ln = ln;

            IfBranch br;
            br.cond = cond;
            parse_body_inner(nd->body, rt, br.body);
            p->branches.push_back(br);
            i++;

            while (i < n && nodes[i]->is_block) {
                TreeNodePtr nx = nodes[i];
                string c2;
                if (!nx->header.empty() && match_kw_paren(nx->header, KW_ELSEIF, c2)) {
                    IfBranch b2;
                    b2.cond = c2;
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
            auto p = make_shared<Stmt>();
            p->kind = SK::Loop;
            p->ln = ln;
            p->cond = c;
            parse_body_inner(nd->body, rt, p->body);
            ast.push_back(p);
            i++;
            continue;
        }

        /* 3) 函数定义 */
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

RunResult cfp_run(const string &code_text) {
    Runtime rt;

    auto lines = cfp_preprocess(code_text);
    auto tree = cfp_build_tree(lines, rt);
    auto ast = cfp_parse_body(tree, rt);

    cfp_register_functions(rt, ast);

    if (rt.err_cn.empty()) {
        try {
            cfp_exec_block(rt, ast, nullptr);
        } catch (BreakSignal &) {
            rt.rt_err(0, "break 出现在循环外", "break used outside loop");
        } catch (ReturnSignal &) {
            rt.rt_err(0, "返回 出现在函数外", "return used outside function");
        }
    }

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
    return r;
}
//（注：内容由AI生成）
