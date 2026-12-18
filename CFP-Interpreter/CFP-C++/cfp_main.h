#ifndef CFP_MAIN_H
#define CFP_MAIN_H

#include <string>
#include <vector>
#include <map>
#include <variant>
#include <memory>
#include <iostream>
#include <sstream>
#include <fstream>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <algorithm>
#include <set>

using namespace std;

/* ============================================================
   1. 值类型
   ============================================================ */

struct CfpValue;
struct CfpList;
using CfpListPtr = shared_ptr<CfpList>;

struct CfpValue {
    variant<monostate, long long, double, bool, string, CfpListPtr> data;
    CfpValue() : data(monostate{}) {}

    static CfpValue Nil();
    static CfpValue Int(long long v);
    static CfpValue Float(double v);
    static CfpValue Bool(bool v);
    static CfpValue Str(const string &v);
    static CfpValue List(const vector<CfpValue> &items);
    static CfpValue ListPtr(const CfpListPtr &p);

    bool is_nil() const;
    bool is_int() const;
    bool is_float() const;
    bool is_bool() const;
    bool is_str() const;
    bool is_list() const;
    bool is_number() const;

    long long as_int() const;
    double as_float() const;
    bool as_bool() const;
    const string &as_str() const;
    CfpListPtr as_list() const;

    bool truthy() const;
    string type_cn() const;
    string to_text() const;
};

struct CfpList {
    vector<CfpValue> items;
};

using CfpVarEnv = map<string, CfpValue>;

/* ============================================================
   2. 控制流信号
   ============================================================ */

struct BreakSignal {};

struct ContinueSignal {};

/* go(行号) / 跳转(行号) */
struct GoSignal {
    long long target = 0;
    int ln = 0;
};

struct ReturnSignal {
    CfpValue val;
};

/* ============================================================
   3. 画布指令
   ============================================================ */

struct DrawCmd {
    string text;
    int x = 0;
    int y = 0;
    int size = 24;
    string color = "#000000";
};

/* ============================================================
   4. 语句节点
   ============================================================ */

enum class SK {
    Decl, Assign, SetIndex, Print, If, Loop, LoopCount, LoopIter, LoopCFor, Break, Continue, Pass, Return, FuncDef, Call, Free, Go, Group,
    CanvasImport, CanvasSet
};

struct Stmt;
using StmtPtr = shared_ptr<Stmt>;

struct IfBranch {
    string cond;
    bool is_else = false;
    vector<StmtPtr> body;
};

struct Stmt {
    SK kind = SK::Pass;
    int ln = 0;

    string type_name;   // Decl
    string name;        // Decl / Assign / FuncDef / Call
    string expr;        // Decl / Assign / SetIndex / Return
    string op;          // Assign : "+" "-" "*" "/"
    bool is_heap = false;   // Decl : 堆 / new 声明的堆变量

    vector<string> items;              // Print / SetIndex（下标链）
    string tag;                        // Print : h1~h6 标题级，空 = 正文
    string color;                      // Print / CanvasSet : #rrggbb
    vector<IfBranch> branches;         // If
    string cond;                       // Loop / SetIndex（下表表达式）
    vector<StmtPtr> body;              // Loop / FuncDef / Group
    vector<pair<string, string>> params;  // FuncDef : (类型, 名字)，类型为空 = 模板形参

    string init_expr;   // LoopCFor : 初值表达式
    string upd_op;      // LoopCFor : 更新运算符 "+" "=" ...
    string upd_expr;    // LoopCFor : 更新表达式
};

/* ============================================================
   5. 运行时
   ============================================================ */

struct FuncInfo {
    vector<pair<string, string>> params;
    vector<StmtPtr> body;
};

struct Runtime {
    CfpVarEnv env;
    vector<string> env_order;   // 变量定义顺序，用于输出【全部变量】
    set<string> heap_objs;      // 堆变量：程序结束自动回收
    map<string, FuncInfo> funcs;

    vector<string> err_cn;
    vector<string> err_en;

    vector<DrawCmd> draw_cmds;
    int print_y = 0;
    int canvas_w = 1000;      // CFP width
    int canvas_h = 0;         // CFP height，0 = 自动
    int canvas_lh = 30;       // CFP line_height（名义行距）
    bool canvas_imported = false;   // 导入 画布

    int depth = 0;
    long long loop_count = 0;

    void setv(const string &name, const CfpValue &v);
    void err(int ln, const string &cn, const string &en);
    void rt_err(int ln, const string &cn, const string &en);
};

const int CFP_MAX_DEPTH = 200;
const long long CFP_MAX_LOOP = 3000000LL;

/* ============================================================
   6. 字符串 / UTF-8 工具
   ============================================================ */

string cfp_trim(const string &s);
bool cfp_is_ident(const string &s);
bool cfp_is_all_digits(const string &s);
bool cfp_starts_with(const string &s, const string &prefix);
bool cfp_ends_with(const string &s, const string &suffix);
vector<string> cfp_split_top_level(const string &s, char sep);
int cfp_find_top_eq(const string &s);
size_t cfp_utf8_len(const string &s);

/* 画布字号 / 样式 */
int cfp_heading_size(const string &tag);
int cfp_line_step(int size);
bool cfp_style_tag(const string &s, string &tag);
bool cfp_style_color(const string &s, string &color);
string cfp_py_repr(const CfpValue &v);

/* ============================================================
   7. 预处理 / 建树
   ============================================================ */

struct TreeNode {
    bool is_block = false;
    string code;        // is_block == false
    int ln = 0;

    string header;      // is_block == true
    int header_ln = 0;
    vector<shared_ptr<TreeNode>> body;
};
using TreeNodePtr = shared_ptr<TreeNode>;

vector<pair<string, int>> cfp_preprocess(const string &code);
vector<TreeNodePtr> cfp_build_tree(const vector<pair<string, int>> &lines, Runtime &rt);

/* ============================================================
   8. 解析
   ============================================================ */

vector<StmtPtr> cfp_parse_body(const vector<TreeNodePtr> &nodes, Runtime &rt);

/* ============================================================
   9. 执行
   ============================================================ */

CfpValue cfp_eval(Runtime &rt, const string &expr, int ln, CfpVarEnv *local, bool *ok = nullptr);
void cfp_exec_block(Runtime &rt, const vector<StmtPtr> &ast, CfpVarEnv *local);
void cfp_exec_toplevel(Runtime &rt, const vector<StmtPtr> &ast, int total_lines);
void cfp_exec_stmt(Runtime &rt, const StmtPtr &st, CfpVarEnv *local);
CfpValue cfp_call_function(Runtime &rt, const string &name, vector<CfpValue> args, int ln, CfpVarEnv *caller);
pair<CfpValue, bool> cfp_cast(Runtime &rt, int ln, const string &tname, const CfpValue &v, const string &where);

/* ============================================================
   10. 入口
   ============================================================ */

void cfp_register_functions(Runtime &rt, const vector<StmtPtr> &ast);

struct RunResult {
    string output_text;
    vector<DrawCmd> draw_cmds;
    vector<string> err_cn;
    vector<string> err_en;
    int canvas_width = 1000;
    int canvas_height = 0;   // 0 = 自动
    int line_height = 30;
    bool ok() const { return err_cn.empty(); }
};

RunResult cfp_run(const string &code_text);

/* ============================================================
   11. 画布输出接口（JSON）
   ============================================================ */

string cfp_json_escape(const string &s);
string cfp_result_json(const RunResult &r, int width, int line_height);

#endif
