# -*- coding: utf-8 -*-
"""
CFP 中文编程解释器（重写版）
支持：变量、if/elif/else、循环/for、break、pass、函数、返回/return、注释
"""

import re

# ============================================================
# 1. 基础常量
# ============================================================

TYPE_WORDS = ("整数", "浮点", "布尔", "字符")

# 全角 -> 半角（仅引号外生效）
FULL2HALF = {
    "（": "(", "）": ")", "，": ",", "：": ":", "；": ";",
    "＝": "=", "＋": "+", "－": "-", "＊": "*", "／": "/",
    "＜": "<", "＞": ">", "％": "%", "！": "!", "＆": "&", "｜": "|",
    "｛": "{", "｝": "}",
}

# 允许在表达式里使用的安全内建函数
SAFE_BUILTINS = {
    "len": len, "str": str, "int": int, "float": float,
    "abs": abs, "min": min, "max": max, "round": round,
    "range": range, "list": list, "sum": sum, "ord": ord, "chr": chr,
}


# ============================================================
# 2. 控制流信号
# ============================================================

class BreakSignal(Exception):
    pass


class ReturnSignal(Exception):
    def __init__(self, value):
        self.value = value


# ============================================================
# 3. 运行时上下文
# ============================================================

class Runtime:
    def __init__(self):
        self.env = {}        # 全局变量
        self.funcs = {}      # 函数表 name -> {"params":[...], "body":AST}
        self.err_cn = []
        self.err_en = []
        self.draw_cmds = []
        self.print_y = 24
        self.depth = 0       # 函数递归深度
        self.loop_count = 0  # 循环次数保护

    # ---- 报错 ----
    def err(self, ln, cn, en):
        self.err_cn.append(f"【语法错误】第{ln}行：{cn}")
        self.err_en.append(f"[Syntax Error] Line {ln}: {en}")

    def rt_err(self, ln, cn, en):
        self.err_cn.append(f"【运行错误】第{ln}行：{cn}")
        self.err_en.append(f"[Runtime Error] Line {ln}: {en}")


# ============================================================
# 4. 词法预处理：注释 + 全角转半角 + 逻辑符
# ============================================================

def is_at(ch):
    return ch in ("@", "＠")


def to_half(ch):
    """单个字符全角 -> 半角（数字、字母、标点、空格）"""
    o = ord(ch)
    if 0xFF01 <= o <= 0xFF5E:      # 全角 ASCII 区
        return chr(o - 0xFEE0)
    if ch == "　":                 # 全角空格
        return " "
    return FULL2HALF.get(ch, ch)


def strip_comment_and_normalize(text, state):
    """
    处理单行：
      - @@ 在引号外 -> 注释（成对则跨行块注释，单独则行尾注释）
      - 全角标点 -> 半角
      - ! && || -> not and or
    state: {"in_block": bool}
    """
    out = []
    i = 0
    n = len(text)
    quote = None  # 当前引号字符

    while i < n:
        ch = text[i]

        # ---------- 引号内原样保留 ----------
        if quote is not None:
            if ch == quote:
                out.append('"' if quote == "”" else ch)
                quote = None
            else:
                out.append(ch)
            i += 1
            continue

        # 引号开始
        if ch in ("“", "”"):
            # 中文引号成对，直接用英文双引号替代，简化表达式
            if ch == "“":
                quote = "”"
                out.append('"')
            else:  # 落单的右引号
                out.append('"')
            i += 1
            continue
        if ch in ('"', "'"):
            quote = ch
            out.append(ch)
            i += 1
            continue

        # ---------- 注释 ----------
        if state["in_block"]:
            if is_at(ch) and i + 1 < n and is_at(text[i + 1]):
                state["in_block"] = False
                i += 2
                continue
            i += 1
            continue

        if is_at(ch):
            paired = (i + 1 < n and is_at(text[i + 1]))
            if paired:
                code_so_far = "".join(out).strip()
                has_more_at = any(is_at(c) for c in text[i + 2:])
                if code_so_far == "" or has_more_at:
                    # 行首，或本行后面还有 @ -> 跨行块注释
                    state["in_block"] = True
                    i += 2
                    continue
                else:
                    break  # 行尾注释
            else:
                out.append("@")  # 单个 @ 是普通字符（邮箱）
                i += 1
                continue

        # ---------- 全角转半角 / 逻辑符 ----------
        if ch in ("!", "！"):
            out.append(" not ")
            i += 1
            continue
        if ch == "&":
            if i + 1 < n and text[i + 1] == "&":
                out.append(" and ")
                i += 2
                continue
            out.append("&")
            i += 1
            continue
        if ch == "｜" or ch == "|":
            if i + 1 < n and (text[i + 1] == "|" or text[i + 1] == "｜"):
                out.append(" or ")
                i += 2
                continue
            out.append("|")
            i += 1
            continue

        out.append(to_half(ch))
        i += 1

    return "".join(out).strip()


def preprocess(code_text):
    """把源码文本 -> [(规范化后的行, 行号)]"""
    state = {"in_block": False}
    result = []
    for idx, raw in enumerate(code_text.splitlines()):
        s = strip_comment_and_normalize(raw, state)
        result.append((s, idx + 1))
    return result


# ============================================================
# 5. 语法解析：先按大括号建树
# ============================================================

def split_segments(line):
    """
    把一行拆成 [("code", text)] / [("open",)] / [("close",)] 序列
    引号内的括号不算结构括号
    """
    segs = []
    buf = []
    quote = None
    for ch in line:
        if quote is not None:
            buf.append(ch)
            if ch == quote:
                quote = None
            continue
        if ch in ('"', "'"):
            quote = ch
            buf.append(ch)
            continue
        if ch == "{":
            if "".join(buf).strip():
                segs.append(("code", "".join(buf).strip()))
            buf = []
            segs.append(("open", None))
            continue
        if ch == "}":
            if "".join(buf).strip():
                segs.append(("code", "".join(buf).strip()))
            buf = []
            segs.append(("close", None))
            continue
        buf.append(ch)
    if "".join(buf).strip():
        segs.append(("code", "".join(buf).strip()))
    return segs


def build_tree(lines, rt):
    """
    输入 [(code, lineno)]
    输出树节点：
      {"t":"code", "s":..., "ln":...}
      {"t":"block", "header": code节点或None, "body":[...], "ln":...}
    """
    root = []
    cur = root
    parent_stack = []
    header_stack = []

    for text, ln in lines:
        for kind, val in split_segments(text):
            if kind == "code":
                cur.append({"t": "code", "s": val, "ln": ln})
            elif kind == "open":
                header = None
                if cur and cur[-1]["t"] == "code":
                    header = cur.pop()
                blk = {"t": "block", "header": header, "body": [], "ln": ln}
                cur.append(blk)
                parent_stack.append(cur)
                header_stack.append(header)
                cur = blk["body"]
            else:  # close
                if not parent_stack:
                    rt.err(ln, "多余的右大括号 }", "extra right brace }")
                    continue
                cur = parent_stack.pop()
                header_stack.pop()

    if parent_stack:
        hdrs = [h for h in header_stack if h]
        ln = hdrs[-1]["ln"] if hdrs else 0
        rt.err(ln, "缺少右大括号 }，代码块没有闭合", "missing closing brace }")
    return root


# ============================================================
# 6. 语法解析：建树 -> AST
# ============================================================

def parse_params(param_str, ln, rt):
    """解析 形参：字符 msg, 整数 line"""
    if not param_str.strip():
        return []
    parts = [p.strip() for p in param_str.split(",")]
    params = []
    for p in parts:
        if not p:
            continue
        ptype = None
        for t in TYPE_WORDS:
            if p.startswith(t):
                ptype = t
                break
        if ptype is None:
            rt.err(ln,
                   f"形参「{p}」缺少类型，必须写成 字符 msg 这种格式（整数/浮点/布尔/字符）",
                   f"parameter '{p}' missing type (integer/float/boolean/char)")
            return None
        name = p[len(ptype):].strip()
        if not name:
            rt.err(ln, f"形参「{p}」缺少变量名", f"parameter '{p}' missing name")
            return None
        params.append({"type": ptype, "name": name})
    return params


IDENT_RE = re.compile(r"^[\w\u4e00-\u9fff]+$")


def match_func_header(text):
    """判断是不是 函数名(参数) 结构。返回 (name, param_str) 或 None"""
    if not text.endswith(")"):
        return None
    lp = text.find("(")
    if lp <= 0:
        return None
    name = text[:lp].strip()
    if not IDENT_RE.match(name):
        return None
    param_str = text[lp + 1:-1]
    # 参数区不能再有括号嵌套
    if "(" in param_str or ")" in param_str:
        return None
    return name, param_str


def parse_body(node_list, rt):
    """把节点列表解析为 AST 语句列表"""
    ast = []
    i = 0
    n = len(node_list)
    while i < n:
        node = node_list[i]

        # ---------- 代码行 ----------
        if node["t"] == "code":
            s, ln = node["s"], node["ln"]
            # 如果 / 循环 / 函数 头部，但后面没有块
            if s.startswith("如果(") or s.startswith("循环(") or s.startswith("for("):
                rt.err(ln, f"「{s}」后面缺少代码块 {{ }}", f"'{s}' missing block {{ }}")
                i += 1
                continue
            if s.startswith("否则"):
                rt.err(ln, "否则/否则如果 前面没有对应的如果", "else without matching if")
                i += 1
                continue
            stmt = parse_statement(s, ln, rt)
            if stmt is not None:
                ast.append(stmt)
            i += 1
            continue

        # ---------- 代码块 ----------
        blk = node
        header = blk["header"]
        ln = header["ln"] if header else blk["ln"]
        hs = header["s"] if header else ""

        # 1) 如果
        if hs.startswith("如果("):
            rp = hs.rfind(")")
            if rp < 0:
                rt.err(ln, "如果 缺少右括号 )", "if missing right bracket )")
                i += 1
                continue
            cond = hs[len("如果("):rp]
            branches = [(cond, parse_body(blk["body"], rt))]
            i += 1
            # 收集 否则如果 / 否则
            while i < n and node_list[i]["t"] == "block":
                h = node_list[i]["header"]
                hs2 = h["s"] if h else ""
                if hs2.startswith("否则如果("):
                    rp2 = hs2.rfind(")")
                    cond2 = hs2[len("否则如果("):rp2] if rp2 > 0 else ""
                    branches.append((cond2, parse_body(node_list[i]["body"], rt)))
                    i += 1
                    continue
                if hs2.startswith("否则"):
                    else_body = parse_body(node_list[i]["body"], rt)
                    branches.append((None, else_body))
                    i += 1
                    continue
                break
            ast.append({"t": "if", "ln": ln, "branches": branches})
            continue

        # 2) 循环 / for
        if hs.startswith("循环(") or hs.startswith("for("):
            kw = "循环(" if hs.startswith("循环(") else "for("
            rp = hs.rfind(")")
            if rp < 0:
                rt.err(ln, "循环 缺少右括号 )", "loop missing right bracket )")
                i += 1
                continue
            cond = hs[len(kw):rp].strip()
            if not cond:
                rt.err(ln, "循环条件不能为空", "loop condition cannot be empty")
                i += 1
                continue
            body = parse_body(blk["body"], rt)
            ast.append({"t": "loop", "ln": ln, "cond": cond, "body": body})
            i += 1
            continue

        # 3) 函数定义
        m = match_func_header(hs)
        if m is not None:
            name, param_str = m
            params = parse_params(param_str, ln, rt)
            if params is not None:
                body = parse_body(blk["body"], rt)
                ast.append({"t": "func", "ln": ln, "name": name,
                            "params": params, "body": body})
            i += 1
            continue

        # 4) 匿名块：直接当语句组
        ast.append({"t": "group", "ln": ln, "body": parse_body(blk["body"], rt)})
        i += 1

    return ast


def split_top_level(text, sep):
    """按 sep 在最外层（忽略括号内）切分"""
    out, buf, dep, quote = [], [], 0, None
    for ch in text:
        if quote is not None:
            buf.append(ch)
            if ch == quote:
                quote = None
            continue
        if ch in ('"', "'"):
            quote = ch
            buf.append(ch)
            continue
        if ch in "([{":
            dep += 1
        elif ch in ")]}":
            dep -= 1
        if ch == sep and dep == 0:
            out.append("".join(buf))
            buf = []
            continue
        buf.append(ch)
    out.append("".join(buf))
    return out


def find_top_eq(s):
    """找到最外层、非比较运算符的 =（赋值用）"""
    dep = 0
    quote = None
    for i, ch in enumerate(s):
        if quote is not None:
            if ch == quote:
                quote = None
            continue
        if ch in ('"', "'"):
            quote = ch
            continue
        if ch in "([{":
            dep += 1
            continue
        if ch in ")]}":
            dep -= 1
            continue
        if ch == "=" and dep == 0:
            prev = s[i - 1] if i > 0 else ""
            nxt = s[i + 1] if i + 1 < len(s) else ""
            if prev in "<>=!" or nxt == "=":
                continue
            return i
    return -1


def parse_statement(s, ln, rt):
    """解析单条语句"""
    # 控制
    if s == "break":
        return {"t": "break", "ln": ln}
    if s == "pass":
        return {"t": "pass", "ln": ln}

    # 返回 / return
    if s.startswith("返回"):
        expr = s[len("返回"):].strip()
        return {"t": "return", "ln": ln, "expr": expr or None}
    if s.startswith("return"):
        rest = s[len("return"):].strip()
        return {"t": "return", "ln": ln, "expr": rest or None}

    # 打印 / print
    for kw in ("打印", "print"):
        if s.startswith(kw + "("):
            rp = s.rfind(")")
            if rp < 0:
                rt.err(ln, f"{kw} 缺少右括号 )", f"{kw} missing right bracket )")
                return None
            inner = s[len(kw) + 1:rp]
            items = [x.strip() for x in split_top_level(inner, ",")]
            if items == [""]:
                rt.err(ln, "打印内容不能为空", "print content cannot be empty")
                return None
            return {"t": "print", "ln": ln, "items": items}

    # 变量声明
    for t in TYPE_WORDS:
        if s.startswith(t) and "=" in s and not s.startswith(t + "("):
            rest = s[len(t):].strip()
            parts = split_top_level(rest, "=")
            if len(parts) < 2:
                rt.err(ln, f"变量声明必须写成「{t} 名字 = 值」",
                       f"declaration must be '{t} name = value'")
                return None
            name = parts[0].strip()
            expr = "=".join(parts[1:]).strip()
            if not name:
                rt.err(ln, "变量名不能为空", "variable name cannot be empty")
                return None
            if not expr:
                rt.err(ln, "等号右边不能为空", "right side cannot be empty")
                return None
            return {"t": "decl", "ln": ln, "type": t, "name": name, "expr": expr}

    # 赋值（含 += -= *= /=）
    eq = find_top_eq(s)
    if eq > 0:
        left = s[:eq].strip()
        right = s[eq + 1:].strip()
        op = None
        for o in "+-*/":
            if left.endswith(o):
                op = o
                left = left[:-1].strip()
                break
        if not left or not right:
            rt.err(ln, "赋值语句左边或右边为空", "assignment with empty side")
            return None
        if not IDENT_RE.match(left):
            rt.err(ln, f"赋值左边「{left}」不是合法变量名",
                   f"invalid assignment target '{left}'")
            return None
        return {"t": "assign", "ln": ln, "name": left, "expr": right, "op": op}

    # 函数调用语句
    m = match_func_header(s)
    if m is not None:
        return {"t": "call", "ln": ln, "text": s}

    rt.err(ln, f"无法识别的语句「{s}」", f"unrecognized statement '{s}'")
    return None


def compile_code(code_text, rt):
    lines = preprocess(code_text)
    tree = build_tree(lines, rt)
    return parse_body(tree, rt)


# ============================================================
# 7. 类型转换 / 取值
# ============================================================

def cast_value(rt, ln, type_name, value, where="变量"):
    """按类型检查并转换"""
    if type_name == "整数":
        if isinstance(value, bool):
            rt.rt_err(ln, f"{where}必须是整数，不能是布尔值", f"{where}must be integer, not boolean")
            return None, False
        if isinstance(value, int):
            return value, True
        if isinstance(value, float):
            rt.rt_err(ln, f"{where}必须是整数，不能是小数 {value}",
                      f"{where}must be integer, not float {value}")
            return None, False
        rt.rt_err(ln, f"{where}必须是整数，实际是 {type(value).__name__}",
                  f"{where}must be integer, got {type(value).__name__}")
        return None, False

    if type_name == "浮点":
        if isinstance(value, bool):
            rt.rt_err(ln, f"{where}要求浮点，但给了布尔值", f"{where} expects float, got boolean")
            return None, False
        if isinstance(value, (int, float)):
            return float(value), True
        rt.rt_err(ln, f"{where}要求浮点，但类型是 {type(value).__name__}",
                  f"{where} expects float, got {type(value).__name__}")
        return None, False

    if type_name == "布尔":
        if isinstance(value, bool):
            return value, True
        if value == 0 or value == 1:
            return bool(value), True
        rt.rt_err(ln, f"{where}要求布尔，只能写 0 / 1 / True / False",
                  f"{where} expects boolean, use 0/1/True/False")
        return None, False

    if type_name == "字符":
        if isinstance(value, str):
            return value, True
        rt.rt_err(ln, "字符变量必须用引号包住文本，例如 字符 msg = \"你好\"",
                  "char variable needs quoted text")
        return None, False

    rt.rt_err(ln, f"未知类型 {type_name}", f"unknown type {type_name}")
    return None, False


# ============================================================
# 8. 表达式求值（支持调用自定义函数）
# ============================================================

def make_namespace(rt, local_env, ln=0):
    ns = {}
    ns.update(rt.env)
    if local_env:
        ns.update(local_env)
    ns["__builtins__"] = SAFE_BUILTINS
    for fname in rt.funcs:
        if IDENT_RE.match(fname):
            def _make(name=fname):
                def caller(*args):
                    return call_function(rt, name, list(args), local_env, ln)
                return caller
            ns[fname] = _make()
    return ns


def eval_expr(rt, expr, ln, local_env):
    if expr is None:
        return None
    try:
        return eval(expr, make_namespace(rt, local_env, ln))
    except ReturnSignal:
        raise
    except BreakSignal:
        raise
    except NameError as e:
        m = re.search(r"name '(\w+)' is not defined", str(e))
        name = m.group(1) if m else str(e)
        rt.rt_err(ln, f"变量「{name}」没有定义，或函数不存在",
                  f"undefined variable or function '{name}'")
        return None
    except TypeError as e:
        msg = str(e)
        if "not supported between" in msg and "str" in msg:
            rt.rt_err(ln, "字符不能和数字比较大小，字符只能用 == 或 != 比较",
                      "cannot compare char with number")
        elif "unsupported operand type" in msg:
            rt.rt_err(ln, f"运算类型不匹配：{msg}", f"type mismatch: {msg}")
        else:
            rt.rt_err(ln, f"表达式计算出错：{msg}", f"expression error: {msg}")
        return None
    except ZeroDivisionError:
        rt.rt_err(ln, "除数不能为 0", "division by zero")
        return None
    except SyntaxError:
        rt.rt_err(ln, f"表达式写法错误：{expr}", f"invalid expression: {expr}")
        return None
    except Exception as e:
        rt.rt_err(ln, f"表达式计算出错：{e}", f"expression error: {e}")
        return None


def eval_str_value(rt, expr, ln, local_env):
    """取字符串：若写法是 "abc" 已经由 eval 得到 str；否则按表达式求值"""
    v = eval_expr(rt, expr, ln, local_env)
    return v


def to_text(v):
    if isinstance(v, bool):
        return "True" if v else "False"
    return str(v)


# ============================================================
# 9. 执行
# ============================================================

MAX_DEPTH = 200
MAX_LOOP = 3_000_000


def call_function(rt, name, args, caller_local, ln=0):
    """调用用户函数"""
    info = rt.funcs.get(name)
    if info is None:
        raise NameError(f"name '{name}' is not defined")

    params = info["params"]
    if len(args) != len(params):
        rt.rt_err(ln, f"函数 {name} 需要 {len(params)} 个参数，实际给了 {len(args)} 个",
                  f"function {name} expects {len(params)} args, got {len(args)}")
        return None

    rt.depth += 1
    if rt.depth > MAX_DEPTH:
        rt.depth -= 1
        rt.rt_err(ln, f"函数 {name} 递归太深（超过 {MAX_DEPTH} 层）",
                  f"recursion too deep in {name}")
        return None

    local = {}
    ok = True
    for idx, p in enumerate(params):
        val, good = cast_value(rt, ln, p["type"], args[idx], where=f"参数 {p['name']} ")
        if not good:
            ok = False
            break
        local[p["name"]] = val

    result = None
    if ok:
        try:
            exec_block(rt, info["body"], local)
        except ReturnSignal as r:
            result = r.value
        except BreakSignal:
            rt.rt_err(ln, f"函数 {name} 里 break 没有对应的循环",
                      f"break outside loop in {name}")
    rt.depth -= 1
    return result


def exec_block(rt, ast, local_env):
    for stmt in ast:
        exec_stmt(rt, stmt, local_env)


def exec_stmt(rt, stmt, local_env):
    t = stmt["t"]
    ln = stmt["ln"]

    # ---------- 变量声明 ----------
    if t == "decl":
        v = eval_str_value(rt, stmt["expr"], ln, local_env)
        if v is None and rt.err_cn:
            return
        val, ok = cast_value(rt, ln, stmt["type"], v,
                             where=f"{stmt['type']} 变量 {stmt['name']} ")
        if not ok:
            return
        (local_env if local_env is not None else rt.env)[stmt["name"]] = val
        return

    # ---------- 赋值 ----------
    if t == "assign":
        cur_scope = local_env if local_env is not None else rt.env
        if stmt["name"] not in cur_scope and stmt["name"] not in rt.env:
            rt.rt_err(ln, f"变量「{stmt['name']}」没有定义，请先用类型声明",
                      f"variable '{stmt['name']}' not defined")
            return
        v = eval_str_value(rt, stmt["expr"], ln, local_env)
        if v is None and rt.err_cn:
            return
        if stmt["op"] is not None:
            base = cur_scope.get(stmt["name"], rt.env.get(stmt["name"]))
            if stmt["op"] == "+":
                v = base + v
            elif stmt["op"] == "-":
                v = base - v
            elif stmt["op"] == "*":
                v = base * v
            elif stmt["op"] == "/":
                if v == 0:
                    rt.rt_err(ln, "除数不能为 0", "division by zero")
                    return
                v = base / v
        if stmt["name"] in cur_scope:
            cur_scope[stmt["name"]] = v
        else:
            rt.env[stmt["name"]] = v
        return

    # ---------- 打印 ----------
    if t == "print":
        parts = []
        for item in stmt["items"]:
            v = eval_str_value(rt, item, ln, local_env)
            if v is None and rt.err_cn:
                return
            parts.append(to_text(v))
        line = "".join(parts)
        rt.draw_cmds.append({
            "text": line,
            "x": 20,
            "y": rt.print_y,
            "size": 24,
            "color": "#000000",
        })
        rt.print_y += 30
        return

    # ---------- 如果 ----------
    if t == "if":
        for cond, body in stmt["branches"]:
            if cond is None:
                exec_block(rt, body, local_env)
                return
            v = eval_str_value(rt, cond, ln, local_env)
            if v is None and rt.err_cn:
                return
            if v:
                exec_block(rt, body, local_env)
                return
        return

    # ---------- 循环 ----------
    if t == "loop":
        cond = stmt["cond"].strip()
        # 纯整数 -> 循环次数
        times = None
        if re.fullmatch(r"\d+", cond):
            times = int(cond)
        elif IDENT_RE.match(cond):
            v = eval_str_value(rt, cond, ln, local_env)
            if not rt.err_cn and isinstance(v, int) and not isinstance(v, bool):
                times = v
        if times is not None:
            for _ in range(times):
                try:
                    exec_block(rt, stmt["body"], local_env)
                except BreakSignal:
                    break
            return
        rt.loop_count = 0
        while True:
            v = eval_str_value(rt, cond, ln, local_env)
            if v is None and rt.err_cn:
                return
            if not v:
                break
            rt.loop_count += 1
            if rt.loop_count > MAX_LOOP:
                rt.rt_err(ln, "循环执行次数过多，可能是死循环", "possible infinite loop")
                return
            try:
                exec_block(rt, stmt["body"], local_env)
            except BreakSignal:
                break
        return

    # ---------- break ----------
    if t == "break":
        raise BreakSignal()

    if t == "pass":
        return

    # ---------- 返回 ----------
    if t == "return":
        if stmt["expr"] is None:
            raise ReturnSignal(None)
        v = eval_str_value(rt, stmt["expr"], ln, local_env)
        if v is None and rt.err_cn:
            raise ReturnSignal(None)
        raise ReturnSignal(v)

    # ---------- 函数定义 ----------
    if t == "func":
        rt.funcs[stmt["name"]] = {"params": stmt["params"], "body": stmt["body"]}
        return

    # ---------- 函数调用语句 ----------
    if t == "call":
        eval_expr(rt, stmt["text"], ln, local_env)
        return

    # ---------- 语句组 ----------
    if t == "group":
        exec_block(rt, stmt["body"], local_env)
        return


# ============================================================
# 10. 入口
# ============================================================

def register_functions(rt, ast):
    """先登记所有顶层函数定义，实现「函数可以先调用后定义」"""
    for stmt in ast:
        if stmt["t"] == "func":
            rt.funcs[stmt["name"]] = {"params": stmt["params"], "body": stmt["body"]}
        elif stmt["t"] == "group":
            register_functions(rt, stmt["body"])


def run_interpreter(code_text):
    """
    返回 {"output_text": str, "draw_cmds": [...]}
    """
    rt = Runtime()
    ast = compile_code(code_text, rt)
    register_functions(rt, ast)

    if not rt.err_cn:
        try:
            exec_block(rt, ast, None)
        except BreakSignal:
            rt.rt_err(0, "break 出现在循环外", "break used outside loop")
        except ReturnSignal:
            rt.rt_err(0, "返回 出现在函数外", "return used outside function")

    # 去重
    def dedup(lst):
        seen, out = set(), []
        for x in lst:
            if x not in seen:
                seen.add(x)
                out.append(x)
        return out

    rt.err_cn = dedup(rt.err_cn)
    rt.err_en = dedup(rt.err_en)

    buf = []
    if rt.err_cn:
        buf.append("===== 中文报错区 =====")
        buf.extend(rt.err_cn)
    if rt.err_en:
        buf.append("===== English Error Area =====")
        buf.extend(rt.err_en)
    if not rt.err_cn:
        buf.append("✅ 运行成功，无报错")
    buf.append(f"\n【全部变量】{rt.env}")

    return {
        "output_text": "\n".join(buf),
        "draw_cmds": rt.draw_cmds,
    }


if __name__ == "__main__":
    import sys
    src = sys.stdin.read() if not sys.stdin.isatty() else ""
    if src.strip():
        print(run_interpreter(src)["output_text"])
