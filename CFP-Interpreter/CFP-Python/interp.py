# -*- coding: utf-8 -*-
"""
CFP 中文编程解释器（重写版）
支持：变量、if/elif/else、循环/for、break、pass、函数、返回/return、注释
"""

import re

# ============================================================
# 1. 基础常量
# ============================================================

# 类型名：中文为主，英文别名 int / float / string / bool / list
TYPE_CANON = ("整数", "浮点", "布尔", "字符", "列表")
TYPE_ALIAS = {
    "整数": "整数", "int": "整数",
    "浮点": "浮点", "float": "浮点", "real": "浮点",
    "布尔": "布尔", "bool": "布尔", "BOOL": "布尔",
    "字符": "字符", "string": "字符", "str": "字符", "char": "字符",
    "列表": "列表", "list": "列表",
}
TYPE_WORDS = tuple(sorted(TYPE_ALIAS, key=len, reverse=True))

_IDENT_TAIL = re.compile(r"[\w\u4e00-\u9fff]")


def match_type_word(text):
    """识别开头的类型名，返回 (规范中文名, 剩下的文本) 或 (None, None)"""
    for w in TYPE_WORDS:
        if text.startswith(w):
            rest = text[len(w):]
            if w.isascii() and rest and _IDENT_TAIL.match(rest[0]):
                continue          # intx 这种不算 int
            return TYPE_ALIAS[w], rest
    return None, None

# 全角 -> 半角（仅引号外生效）
FULL2HALF = {
    "（": "(", "）": ")", "，": ",", "：": ":", "；": ";",
    "＝": "=", "＋": "+", "－": "-", "＊": "*", "／": "/",
    "＜": "<", "＞": ">", "％": "%", "！": "!", "＆": "&", "｜": "|",
    "｛": "{", "｝": "}",
}

# 允许在表达式里使用的安全内建函数
def _cfp_sorted(x):
    return sorted(x)


def _cfp_reversed(x):
    return list(reversed(x))


def _cfp_enumerate(x):
    return list(enumerate(x))


def _cfp_zip(*args):
    return list(zip(*args))


def _cfp_append(lst, v):
    """给列表加一个元素，原地修改，返回这个列表本身"""
    lst.append(v)
    return lst


def _cfp_pop(lst, i=-1):
    return lst.pop(i)


def _cfp_insert(lst, i, v):
    lst.insert(i, v)
    return lst


def _cfp_remove(lst, v):
    lst.remove(v)
    return lst


def _cfp_sort(lst, reverse=False):
    lst.sort(reverse=reverse)
    return lst


def _cfp_reverse(lst):
    lst.reverse()
    return lst


def _cfp_appender(lst, v):
    lst.append(v)
    return lst


def _cfp_inserter(lst, i, v):
    lst.insert(i, v)
    return lst


def _cfp_remover(lst, v):
    lst.remove(v)
    return lst


def _cfp_popper(lst, i=-1):
    return lst.pop(i)


def _cfp_sorter(lst, reverse=False):
    lst.sort(reverse=reverse)
    return lst


def _cfp_reverser(lst):
    lst.reverse()
    return lst


def _cfp_to_char(v):
    """字符(x)：整数→对应字符，字符串→第一个字符，其它→转文本"""
    if isinstance(v, bool):
        return str(v)
    if isinstance(v, int):
        return chr(v)
    if isinstance(v, str):
        return v[:1] if v else ""
    return str(v)


SAFE_BUILTINS = {
    # 英文（类型名当转换函数：int / float / string / bool / list）
    "len": len, "text": str, "int": int, "float": float, "string": _cfp_to_char,
    "bool": bool, "list": list,
    "abs": abs, "min": min, "max": max, "rnd": round,
    "rng": lambda *a: list(range(*a)), "list": list, "sum": sum,
    "ord": ord, "chr": chr,
    "sort": _cfp_sorted, "rev": _cfp_reversed,
    "char": _cfp_to_char,
    # 兼容旧英文名（不建议再用）
    "str": str, "real": float, "BOOL": bool, "round": round,
    "range": lambda *a: list(range(*a)),
    "sorted": _cfp_sorted, "reversed": _cfp_reversed,
    "enumerate": _cfp_enumerate, "zip": _cfp_zip, "bool": bool,
    # 英文函数形式（对列表做操作）
    "append": _cfp_appender, "insert": _cfp_inserter, "remove": _cfp_remover,
    "pop": _cfp_popper, "sort": _cfp_sorter, "reverse": _cfp_reverser,
    # 中文别名（教学友好）
    "长度": len, "文本": str, "整数": int, "浮点": float, "字符": _cfp_to_char,
    "绝对值": abs, "最大值": max, "最小值": min, "求和": sum,
    "范围": lambda *a: list(range(*a)),
    "排序": _cfp_sorted, "反转": _cfp_reversed, "取整": round, "布尔": bool,
    "转编码": ord, "转字符": chr,
    # 兼容旧中文名（不建议再用）
    "转文本": str, "转整数": int, "转浮点": float, "转布尔": bool,
    "添加": _cfp_append, "删除": _cfp_remove, "插入": _cfp_insert,
    "弹出": _cfp_pop, "倒序": _cfp_reverse, "正序": _cfp_sort,
}


# ============================================================
# 2. 控制流信号
# ============================================================

class BreakSignal(Exception):
    pass


class ContinueSignal(Exception):
    pass


class GoSignal(Exception):
    """go(行号) / 跳转(行号)：把执行指针挪到指定行"""
    def __init__(self, target, ln):
        self.target = target
        self.ln = ln


class ReturnSignal(Exception):
    def __init__(self, value):
        self.value = value


# ============================================================
# 3. 运行时上下文
# ============================================================

# 画布字号体系：正文 24，标题 h1~h6 逐级收小
BODY_SIZE = 24
HEADING_SIZE = {"h1": 48, "h2": 36, "h3": 28, "h4": 24, "h5": 20, "h6": 16}

STYLE_TAG_RE = re.compile(r"^([hH][1-6]|标题\s*[1-6])$")
STYLE_COLOR_RE = re.compile(r"^#([0-9a-fA-F]{3}|[0-9a-fA-F]{6})$")


def heading_size(tag):
    """h1 -> 48；不认识的标签回落到正文 24"""
    return HEADING_SIZE.get(tag, BODY_SIZE)


def line_step(size):
    """一行占多高：正文 24 -> 30，标题按比例放大，行距跟着字号走"""
    return max(20, int(round(size * 1.25)))


def match_style_tag(text):
    """打印(...) 里的 h1~h6 / 标题1~标题6，返回规范标签 h1..h6"""
    t = text.strip().strip('"\'“”')
    m = STYLE_TAG_RE.match(t)
    if not m:
        return None
    raw = m.group(1).lower()
    if raw.startswith("标题"):
        raw = "h" + raw[-1]
    return raw


def match_style_color(text):
    """打印(...) 里的 #RGB / #RRGGBB（可以带引号），返回 #rrggbb"""
    t = text.strip().strip('"\'“”').strip()
    m = STYLE_COLOR_RE.match(t)
    if not m:
        return None
    hexs = m.group(1)
    if len(hexs) == 3:
        hexs = "".join(c * 2 for c in hexs)
    return "#" + hexs


class Runtime:
    def __init__(self):
        self.env = {}        # 全局变量
        self.funcs = {}      # 函数表 name -> {"params":[...], "body":AST}
        self.err_cn = []
        self.err_en = []
        self.draw_cmds = []
        self.print_y = 0
        self.canvas_w = 1000     # CFP width，默认 1000
        self.canvas_h = 0        # CFP height，0 = 按内容自动算
        self.canvas_lh = 30      # 名义行距（正文 24 对应 30）
        self.canvas_imported = False   # 导入 画布 之后为 True
        self.depth = 0       # 函数递归深度
        self.loop_count = 0  # 循环次数保护
        self.heap_objs = set()   # 堆变量名：程序结束自动回收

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
    # 上一行开了 @@@ 长注释，本行继续吃，直到遇到 @@@
    if state.get("in_long"):
        close = text.find("@@@")
        if close == -1:
            return ""
        state["in_long"] = False
        text = text[close + 3:]
        state = dict(state)

    out = []
    i = 0
    n = len(text)
    quote = None  # 当前引号字符

    while i < n:
        ch = text[i]

        # ---------- 块注释优先：里面的引号、括号全部忽略 ----------
        if state["in_block"]:
            if is_at(ch) and i + 1 < n and is_at(text[i + 1]):
                state["in_block"] = False
                i += 2
                continue
            i += 1
            continue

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
        # @@@...@@@ = 长注释（可以跨行，一直吃到下一个 @@@）
        # @@内容@@   = 块注释（本行内闭合，可切断关键字）
        # 只有开头 @@  = 行注释（吃掉本行剩下的内容）
        if text.startswith("@@@", i):
            close = text.find("@@@", i + 3)
            if close != -1:
                i = close + 3
                continue
            state["in_long"] = True
            break
        if is_at(ch) and i + 1 < n and is_at(text[i + 1]):
            close = text.find("@@", i + 2)
            if close != -1:
                i = close + 2
                continue
            break
        if is_at(ch):
            out.append("@")  # 单个 @ 是普通字符（邮箱）
            i += 1
            continue

        # ---------- 全角转半角 / 逻辑符 ----------
        if ch in ("!", "！"):
            if i + 1 < n and text[i + 1] == "=":
                out.append(" != ")
                i += 2
                continue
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

        # ---------- 中文逻辑词 -> and / or / not ----------
        for src, dst in (("并且", " and "), ("或者", " or "),
                         ("且", " and "), ("或", " or "),
                         ("与", " and "), ("非", " not ")):
            if text.startswith(src, i):
                out.append(dst)
                i += len(src)
                break
        else:
            out.append(to_half(ch))
            i += 1
        continue

    return "".join(out).strip()


def preprocess(code_text):
    """把源码文本 -> [(规范化后的行, 行号)]"""
    state = {"in_block": False, "in_long": False}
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

def tight_block_header(text):
    """把 「如果 (x)」「否则 如果 (x)」「循环 (x)」 里的空格压成 如果(x)，
    只压关键字和左括号之间的空格，括号里面的内容不动"""
    t = re.sub(r"^(否则)\s*(如果)\s*\(", r"否则如果(", text.strip())
    t = re.sub(r"^(如果|否则如果|循环|for)\s*\(", lambda m: m.group(1) + "(", t)
    # 英文别名：if / else if / else / while
    t = re.sub(r"^else\s+if\s*\(", "否则如果(", t)
    t = re.sub(r"^else\s*\(", "否则(", t)
    t = re.sub(r"^if\s*\(", "如果(", t)
    t = re.sub(r"^while\s*\(", "循环(", t)
    t = re.sub(r"^(else|if|while)$", lambda m: {"else": "否则", "if": "如果", "while": "循环"}[m.group(1)], t)
    return t


def parse_params(param_str, ln, rt):
    """解析形参。写类型就查类型；只写变量名 = 模板形参，任何值都能代入"""
    if not param_str.strip():
        return []
    parts = [p.strip() for p in split_top_level(param_str, ",")]
    params = []
    for p in parts:
        if not p:
            continue
        ptype = None
        for t in TYPE_WORDS:
            if p.startswith(t) and p[len(t):].strip():
                ptype = t
                break
        name = p[len(ptype):].strip() if ptype else p
        if not name or not IDENT_RE.match(name):
            rt.err(ln, f"形参「{p}」写得不对，要写变量名，或者 类型 变量名",
                   f"bad parameter '{p}'")
            return None
        params.append({"type": ptype, "name": name})
    return params


IDENT_RE = re.compile(r"^[\w\u4e00-\u9fff]+$")


FUNC_PREFIX_RE = re.compile(r"^(函数|定义|func|def)\s+")


def bad_func_header(text):
    """函数头前面写了 函数/定义/返回类型：这种写法已禁用"""
    if not text.endswith(")"):
        return None
    lp = text.find("(")
    if lp <= 0:
        return None
    head = text[:lp].strip()
    if FUNC_PREFIX_RE.match(head):
        return head
    for t in TYPE_WORDS:
        if head.startswith(t) and IDENT_RE.match(head[len(t):].strip()):
            return head
    return None


def match_func_header(text):
    """只认 函数名(参数) 这种裸写法"""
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


CALL_TARGET_RE = re.compile(r"^[\w\u4e00-\u9fff]+(?:\s*\.\s*[\w\u4e00-\u9fff]+)*$")


def match_call_text(text):
    """判断是不是一条调用语句：f(x) 或 对象.方法(x)"""
    if not text.endswith(")"):
        return None
    lp = text.find("(")
    if lp <= 0:
        return None
    target = text[:lp].strip()
    if not CALL_TARGET_RE.match(target):
        return None
    return target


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
            s_tight = tight_block_header(s)
            # 如果 / 循环 / 函数 头部，但后面没有块
            if s_tight.startswith("如果(") or s_tight.startswith("循环(") or s_tight.startswith("for("):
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
        hs = tight_block_header(header["s"]) if header else ""

        # 1) 如果
        if hs.startswith("如果("):
            rp = hs.rfind(")")
            if rp < 0:
                rt.err(ln, "如果 缺少右括号 )", "if missing right bracket )")
                i += 1
                continue
            cond = normalize_cond(hs[len("如果("):rp])
            branches = [(cond, parse_body(blk["body"], rt))]
            i += 1
            # 收集 否则如果 / 否则
            while i < n and node_list[i]["t"] == "block":
                h = node_list[i]["header"]
                hs2 = h["s"] if h else ""
                if hs2.startswith("否则如果("):
                    rp2 = hs2.rfind(")")
                    cond2 = normalize_cond(hs2[len("否则如果("):rp2]) if rp2 > 0 else ""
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

        # 关键字后面忘了括号
        for kw in ("如果", "否则如果", "循环", "for"):
            if hs == kw or (hs.startswith(kw) and "(" not in hs and
                            not re.match(r"^(循环|for)\s+", hs)):
                rt.err(ln, f"「{kw}」后面要写括号，例如 {kw}(条件) {{ }}",
                       f"'{kw}' needs parentheses")
                i += 1
                break
        else:
            pass
        if hs == "如果" or (hs.startswith("如果") and "(" not in hs):
            i += 1
            continue

        # 2a) 不带括号的写法不再支持，给一句提示
        m_bad = re.match(
            r"^(循环|for)\s+([\w\u4e00-\u9fff]+)\s+(?:从|在|in)", hs)
        if m_bad:
            rt.err(ln,
                   f"循环要写成括号形式：循环(10)、循环(条件)、"
                   f"循环(整数 i = 1, i <= 10, i += 1)、循环(i in 列表)",
                   "loop header must use parentheses")
            i += 1
            continue

        # 2) 循环 / for（括号里三种：次数 / 条件 / 三段的 for）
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

            # 遍历：循环(i in 列表) / 循环(i 在 列表)
            m_iter = re.match(r"^([\w\u4e00-\u9fff]+)\s+(?:in|在)\s+(.+)$", cond)
            if m_iter:
                ast.append({"t": "loop_iter", "ln": ln,
                            "var": m_iter.group(1).strip(),
                            "iter": m_iter.group(2).strip(),
                            "body": body})
                i += 1
                continue
            parts = split_top_level(cond, ",")
            if len(parts) == 3:
                init_txt, cond_txt, upd_txt = (x.strip() for x in parts)
                if not cond_txt or not upd_txt:
                    rt.err(ln, "循环(初值, 条件, 更新) 三段都要写",
                           "for-loop needs three parts")
                    i += 1
                    continue
                ast.append({"t": "loop_cfor", "ln": ln,
                            "init": parse_statement(init_txt, ln, rt),
                            "cond": cond_txt,
                            "update": parse_statement(upd_txt, ln, rt),
                            "body": body})
                i += 1
                continue

            ast.append({"t": "loop", "ln": ln, "cond": cond, "body": body})
            i += 1
            continue

        # 3) 函数定义（不许写 函数/定义/返回类型 前缀）
        bad = bad_func_header(hs)
        if bad is not None:
            rt.err(ln,
                   f"函数定义别写「{bad}」这种前缀，直接写 名字(参数) {{ }}，例如 加(a, b) {{ 返回 a + b }}",
                   "no prefix before function name, write name(params) { }")
            i += 1
            continue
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


def normalize_cond(s):
    """条件里的单个 = 当成相等比较：if(a=3) 等价于 if(a==3)"""
    t = s
    for _ in range(4):
        i = find_top_eq(t)
        if i < 0:
            break
        t = t[:i] + "=" + t[i:]
    return t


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


def parse_index_chain(text):
    """a[0][1] -> ("a", ["0", "1"])；不是这个形状就返回 None"""
    text = text.strip()
    m = re.match(r"^[\w\u4e00-\u9fff]+", text)
    if not m:
        return None
    name = text[:m.end()]
    i = m.end()
    indices = []
    while i < len(text) and text[i] == "[":
        depth = 0
        j = i
        while j < len(text):
            if text[j] == "[":
                depth += 1
            elif text[j] == "]":
                depth -= 1
                if depth == 0:
                    break
            j += 1
        if j >= len(text):
            return None
        indices.append(text[i + 1:j].strip())
        i = j + 1
    if i != len(text) or not indices:
        return None
    return name, indices


def parse_statement(s, ln, rt):
    """解析单条语句"""
    # 控制（中英双写）
    if s in ("break", "跳出", "退出循环", "stop"):
        return {"t": "break", "ln": ln}
    if s in ("continue", "继续", "跳过本次", "next"):
        return {"t": "continue", "ln": ln}
    if s in ("pass", "跳过", "什么都不做", "skip"):
        return {"t": "pass", "ln": ln}

    # 返回 / return
    if s.startswith("返回"):
        expr = s[len("返回"):].strip()
        if not expr:
            rt.err(ln, "返回 后面必须写要返回的值；函数没有返回值就把 返回 整个省掉",
                    "return needs a value; omit it entirely if nothing is returned")
            return None
        return {"t": "return", "ln": ln, "expr": expr}
    if s.startswith("return"):
        rest = s[len("return"):].strip()
        if not rest:
            rt.err(ln, "返回 后面必须写要返回的值；函数没有返回值就把 返回 整个省掉",
                    "return needs a value; omit it entirely if nothing is returned")
            return None
        return {"t": "return", "ln": ln, "expr": rest}
    if s == "ret" or s.startswith("ret ") or s.startswith("ret("):
        rest = s[3:].strip()
        if not rest:
            rt.err(ln, "返回 后面必须写要返回的值；函数没有返回值就把 返回 整个省掉",
                    "return needs a value; omit it entirely if nothing is returned")
            return None
        return {"t": "return", "ln": ln, "expr": rest}

    # 导入 画布 / import 画布
    for kw in ("导入", "import", "加载"):
        if s == kw or s.startswith(kw + " ") or s.startswith(kw + "("):
            rest = s[len(kw):].strip()
            rest = rest.strip("()（）").strip().strip('"\'“”').strip()
            if rest in ("画布", "canvas", "Canvas"):
                return {"t": "canvas_import", "ln": ln}
            if not rest:
                rt.err(ln, "导入 后面要写模块名，例如 导入 画布",
                       "'import' needs a module name")
                return None
            rt.err(ln, f"没有名为「{rest}」的模块，目前只支持：导入 画布",
                   f"no module '{rest}', only '导入 画布' is supported")
            return None

    # CFP width = 900 / CFP height = 600 / CFP line_height = 30
    if s.startswith("CFP") and len(s) > 3 and (s[3] in " .\t·"):
        m = re.match(
            r"^CFP\s*(?:\.\s*)?(width|height|line_height|line-height|宽度|高度|行距)\s*=\s*(.+)$",
            s, re.I)
        if not m:
            rt.err(ln, "画布设置要写成 CFP width = 900 / CFP height = 600 / CFP line_height = 30",
                   "canvas setting must be 'CFP width = 900' style")
            return None
        key = m.group(1).lower()
        key = {"宽度": "width", "高度": "height", "行距": "line_height"}.get(key, key)
        key = "line_height" if key == "line-height" else key
        expr = m.group(2).strip()
        if not expr:
            rt.err(ln, f"CFP {key} 等号右边不能为空", f"CFP {key} needs a value")
            return None
        return {"t": "canvas_set", "ln": ln, "name": key, "expr": expr}

    # 打印 / print
    for kw in ("打印", "say", "print"):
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
            tag, color, content = None, None, []
            for x in items:
                tg = match_style_tag(x)
                if tg is not None:
                    if tag is not None:
                        rt.err(ln, "打印 里标题级只能写一个（h1~h6 挑一个）",
                               "only one heading tag per 打印")
                        return None
                    tag = tg
                    continue
                if re.match(r"^([hH][0-9]|标题\s*[0-9])$", x.strip().strip('"\'“”')):
                    rt.err(ln, f"标题级只支持 h1~h6（{x.strip()} 不存在）",
                           "heading tag must be h1~h6")
                    return None
                col = match_style_color(x)
                if col is not None:
                    if color is not None:
                        rt.err(ln, "打印 里颜色只能写一个",
                               "only one color per 打印")
                        return None
                    color = col
                    continue
                content.append(x)
            if not content:
                rt.err(ln, "打印内容不能为空", "print content cannot be empty")
                return None
            return {"t": "print", "ln": ln, "items": content,
                    "tag": tag, "color": color}

    # 删除(x) / delete(x) 手动释放堆变量
    for kw in ("删除", "delete"):
        if s.startswith(kw + "(") and s.endswith(")"):
            inner = s[len(kw) + 1:-1].strip()
            if IDENT_RE.fullmatch(inner):
                return {"t": "free", "ln": ln, "name": inner}

    # 堆 类型 名 = 值 / new 类型 名 = 值
    for kw in ("堆", "new"):
        if s.startswith(kw) and len(s) > len(kw) and not _IDENT_TAIL.match(s[len(kw)]):
            inner = parse_statement(s[len(kw):].strip(), ln, rt)
            if inner is None:
                return None
            if inner["t"] != "decl":
                rt.err(ln, f"{kw} 后面要跟变量声明，例如 堆 int a = 2",
                       f"'{kw}' must be followed by a declaration")
                return None
            inner["heap"] = True
            return inner

    # 变量声明（中文类型名，或 int / float / string / bool / list）
    t, rest_raw = match_type_word(s)
    if t is not None and "=" in s and not rest_raw.strip().startswith("("):
        if True:
            rest = rest_raw.strip()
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
        if IDENT_RE.match(left):
            return {"t": "assign", "ln": ln, "name": left, "expr": right, "op": op}
        chain = parse_index_chain(left)
        if chain is not None:
            iname, idxs = chain
            return {"t": "setitem", "ln": ln, "name": iname,
                    "indices": idxs, "expr": right, "op": op}
        rt.err(ln, f"赋值左边「{left}」不是合法变量名或列表下标",
               f"invalid assignment target '{left}'")
        return None

    # go(行号) / 跳转(行号)
    for kw in ("go", "跳转"):
        if s.startswith(kw + "(") and s.endswith(")"):
            inner = s[len(kw) + 1:-1].strip()
            if not inner:
                rt.err(ln, f"{kw} 里面要写行号，例如 {kw}(10)",
                       f"'{kw}' needs a line number")
                return None
            return {"t": "go", "ln": ln, "expr": inner}

    # 函数调用语句（含 列表.添加() 这种 对象.方法 形式）
    if match_call_text(s) is not None:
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
            # 小数赋值给整数：保留整数位（截断）
            return int(value), True
        rt.rt_err(ln, f"{where}只能装整数，不能装 {type(value).__name__}",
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

    if type_name == "列表":
        if isinstance(value, list):
            return value, True
        rt.rt_err(ln, f"{where}要求列表，实际是 {type(value).__name__}",
                  f"{where} expects a list")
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
    ns["真"] = True
    ns["假"] = False
    ns["空"] = None
    ns["yes"] = True
    ns["no"] = False
    ns["nil"] = None
    ns["True"] = True
    ns["False"] = False
    ns["None"] = None
    ns["_yue"] = cfp_yue
    ns["__builtins__"] = SAFE_BUILTINS
    for fname in rt.funcs:
        if IDENT_RE.match(fname):
            def _make(name=fname):
                def caller(*args):
                    return call_function(rt, name, list(args), local_env, ln)
                return caller
            ns[fname] = _make()
    return ns


METHOD_ALIAS = {
    # 列表
    "添加": "append", "追加": "append", "插入": "insert", "删除": "remove",
    "弹出": "pop", "正序": "sort", "排序": "sort", "倒序": "reverse", "反转": "reverse",
    "清空": "clear", "复制": "copy", "扩展": "extend", "计数": "count",
    "查找位置": "index", "位置": "index", "查找": "find",
    # 字符
    "去空格": "strip", "大写": "upper", "小写": "lower", "替换": "replace",
    "切分": "split", "分割": "split", "连接": "join", "查找": "find",
    "开头是": "startswith", "结尾是": "endswith",
}

# 乘方：底数里的负号先算，-2^2 -> (-2)^2 = 4
POW_NEG = re.compile(
    r"(?<![\w\u4e00-\u9fff)\]\"''])-"
    r"(\d+(?:\.\d+)?|[A-Za-z_\u4e00-\u9fff][\w\u4e00-\u9fff]*)\s*\^")

SINGLE_EQ = re.compile(r"(?<![=<>!])=(?!=)")


def cfp_float_str(x):
    """浮点转文本：2.0 -> "2.0"，3.14 -> "3.14"（和 C++ 版一致）"""
    if x != x or x in (float("inf"), float("-inf")):
        return str(x)
    if x == int(x) and abs(x) < 1e16:
        return str(int(x)) + ".0"
    t = format(x, ".15g")
    if "." not in t and "e" not in t and "E" not in t:
        t += ".0"
    return t


def cfp_type_rank(v):
    """bool < int < float < string；别的（列表/空/图元）返回 None"""
    if isinstance(v, bool):
        return 0
    if isinstance(v, int):
        return 1
    if isinstance(v, float):
        return 2
    if isinstance(v, str):
        return 3
    return None


def cfp_to_rank(v, rank):
    r = cfp_type_rank(v)
    if r is None:
        return None
    if rank == 0:
        return bool(v)
    if rank == 1:                      # 公共类型 int
        if r == 0:
            return 1 if v else 0
        if r == 1:
            return v
        return None
    if rank == 2:                      # 公共类型 float
        if r == 0:
            return 1.0 if v else 0.0
        if r == 1:
            return float(v)
        if r == 2:
            return v
        return None
    # 公共类型 string
    if r == 0:
        return "1" if v else "0"
    if r == 1:
        return str(v)
    if r == 2:
        return cfp_float_str(v)
    return v


def cfp_yue(a, b):
    """≈（写成 ~）约等于：对称，向上取公共类型再严格比较"""
    ra, rb = cfp_type_rank(a), cfp_type_rank(b)
    if ra is None or rb is None:
        # 列表 / 空 / 图元：不参与弱相等，一律 false
        return False
    if ra == rb:
        return a == b
    target = max(ra, rb)
    x = cfp_to_rank(a, target)
    y = cfp_to_rank(b, target)
    if x is None or y is None:
        return False
    return x == y


def eq_to_double(text):
    """表达式里的单个 = 视为相等，换成 ==（引号里的不动）"""
    out = []
    i, n = 0, len(text)
    quote = None
    while i < n:
        ch = text[i]
        if quote is not None:
            out.append(ch)
            if ch == quote and (i == 0 or text[i - 1] != "\\"):
                quote = None
            i += 1
            continue
        if ch in ('"', "'"):
            quote = ch
            out.append(ch)
            i += 1
            continue
        if ch == "=":
            if i + 1 < n and text[i + 1] == "=":
                out.append("==")
                i += 2
                continue
            prev = text[i - 1] if i > 0 else ""
            if prev in "=<>!":
                out.append("=")
                i += 1
                continue
            out.append("==")
            i += 1
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def replace_outside_quotes(text, old, new):
    if old not in text:
        return text
    out = []
    i = 0
    quote = None
    while i < len(text):
        ch = text[i]
        if quote is not None:
            out.append(ch)
            if ch == quote:
                quote = None
            i += 1
            continue
        if ch in ('"', "'"):
            quote = ch
            out.append(ch)
            i += 1
            continue
        if text.startswith(old, i):
            out.append(new)
            i += len(old)
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def mask_strings(text):
    """把引号里的内容抹成空格，只用来做语法检查"""
    out = []
    quote = None
    for ch in text:
        if quote is not None:
            out.append(" ")
            if ch == quote:
                quote = None
            continue
        if ch in ('"', "'"):
            quote = ch
            out.append(" ")
            continue
        out.append(ch)
    return "".join(out)


LIST_METHOD_NAMES = ("append", "insert", "remove", "sort", "reverse")


def _find_receiver_start(s, dot):
    """从 dot 往前找接收者的起点"""
    i = dot - 1
    while i >= 0 and s[i].isspace():
        i -= 1
    depth = 0
    while i >= 0:
        c = s[i]
        if c in ")]":
            depth += 1
            i -= 1
            continue
        if c in "([":
            if depth == 0:
                break
            depth -= 1
            i -= 1
            continue
        if depth == 0 and (c.isspace() or c in "+-*/%<>=,!:&|^"):
            break
        i -= 1
    return i + 1


def rewrite_list_methods(expr):
    """把 接收者.append(...) 改写为 append(接收者, ...)，让方法返回列表本身"""
    changed = True
    guard = 0
    while changed and guard < 40:
        changed = False
        guard += 1
        for name in LIST_METHOD_NAMES:
            key = "." + name + "("
            idx = expr.find(key)
            while idx != -1:
                start = _find_receiver_start(expr, idx)
                if start > idx:
                    idx = expr.find(key, idx + 1)
                    continue
                receiver = expr[start:idx].strip()
                arg_open = idx + len(key) - 1
                depth = 0
                j = arg_open
                while j < len(expr):
                    if expr[j] == "(":
                        depth += 1
                    elif expr[j] == ")":
                        depth -= 1
                        if depth == 0:
                            break
                    j += 1
                if j >= len(expr):
                    break
                args = expr[arg_open + 1:j].strip()
                if name in ("insert", "remove"):
                    new = f"{name}({receiver}, {args})" if args else f"{name}({receiver})"
                elif args:
                    new = f"{name}({receiver}, {args})"
                else:
                    new = f"{name}({receiver})"
                expr = expr[:start] + new + expr[j + 1:]
                changed = True
                break
            if changed:
                break
    return expr


_BRACKET_PAIRS = {"(": ")", "[": "]", "{": "}"}


def _rewrite_brackets(text, fn):
    """把每对括号里的内容交给 fn 处理，引号里的不动"""
    out = []
    i, n = 0, len(text)
    while i < n:
        ch = text[i]
        if ch in "\"'":
            j = i + 1
            while j < n:
                if text[j] == ch and text[j - 1] != "\\":
                    break
                j += 1
            out.append(text[i:j + 1])
            i = j + 1
            continue
        if ch in _BRACKET_PAIRS:
            stack = [ch]
            j = i + 1
            quote = None
            while j < n:
                c = text[j]
                if quote:
                    if c == quote and text[j - 1] != "\\":
                        quote = None
                elif c in "\"'":
                    quote = c
                elif c in _BRACKET_PAIRS:
                    stack.append(c)
                elif stack and c == _BRACKET_PAIRS[stack[-1]]:
                    stack.pop()
                    if not stack:
                        break
                j += 1
            if j >= n:
                out.append(text[i:])
                break
            out.append(ch + fn(text[i + 1:j]) + _BRACKET_PAIRS[ch])
            i = j + 1
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def _split_at(text, sep, literal=False):
    """按 sep 在括号外、引号外切分"""
    parts, cur = [], []
    depth = 0
    quote = None
    i = 0
    n = len(text)
    while i < n:
        ch = text[i]
        if quote:
            cur.append(ch)
            if ch == quote and text[i - 1] != "\\":
                quote = None
            i += 1
            continue
        if ch in "\"'":
            quote = ch
            cur.append(ch)
            i += 1
            continue
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if depth == 0:
            if literal and text.startswith(sep, i):
                parts.append("".join(cur))
                cur = []
                i += len(sep)
                continue
            if not literal and ch == sep:
                parts.append("".join(cur))
                cur = []
                i += 1
                continue
        cur.append(ch)
        i += 1
    parts.append("".join(cur))
    return parts


def rewrite_yue(text):
    """把 a ~ b 改写成 _yue(a, b)；括号里的先递归处理"""
    if "~" not in text:
        return text
    text = _rewrite_brackets(text, rewrite_yue)
    for lop in (" or ", " and "):
        segs = _split_at(text, lop, literal=True)
        if len(segs) > 1:
            return lop.join(rewrite_yue(x) for x in segs)
    parts = _split_at(text, "~")
    if len(parts) > 1:
        expr = "_yue(" + parts[0].strip() + ", " + parts[1].strip() + ")"
        for k in range(2, len(parts)):
            expr = "_yue(" + expr + ", " + parts[k].strip() + ")"
        return expr
    return text


def prepare_expr(expr):
    """乘方符号 ^、中文方法名、都在这儿统一翻译"""
    expr = POW_NEG.sub(lambda m: "(" + m.group(1) + ") ^", expr)
    expr = replace_outside_quotes(expr, "^", "**")
    for cn, en in METHOD_ALIAS.items():
        expr = replace_outside_quotes(expr, "." + cn + "(", "." + en + "(")
    expr = rewrite_list_methods(expr)
    return expr


def eval_expr(rt, expr, ln, local_env):
    if expr is None:
        return None
    expr = replace_outside_quotes(expr, "约等于", " ~ ")
    expr = replace_outside_quotes(expr, "不等于", "!=")
    expr = replace_outside_quotes(expr, "等于", "==")
    expr = rewrite_yue(prepare_expr(eq_to_double(expr)))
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
    except AttributeError as e:
        m = re.search(r"attribute '(.+?)'", str(e))
        name = m.group(1) if m else str(e)
        if name == "find":
            # 列表没有 find：查找 在列表上按 查找位置(index) 处理
            try:
                return eval(expr.replace(".find(", ".index("),
                            make_namespace(rt, local_env, ln))
            except Exception:
                pass
        if name in ("append", "insert", "remove", "sort", "reverse", "pop", "clear",
                    "copy", "extend", "count", "index"):
            rt.rt_err(ln, f"这里不能这样调用 {name}，请检查是不是对不是列表的值用了列表方法",
                      f"bad method call: {name}")
        else:
            rt.rt_err(
                ln,
                f"没有这个方法：{name}。列表能用 添加/插入/删除/弹出/正序/倒序/清空/复制/扩展/计数/查找位置；"
                f"字符能用 去空格/大写/小写/替换/切分/连接/查找/开头是/结尾是",
                f"unknown method: {name}")
        return None
    except ZeroDivisionError:
        rt.rt_err(ln, "除数不能为 0", "division by zero")
        return None
    except IndexError:
        rt.rt_err(ln, "下标越界：列表没有这个位置（从 0 开始数）",
                  "list index out of range")
        return None
    except RecursionError:
        rt.rt_err(ln, "递归太深了，检查一下函数是不是忘记写结束条件",
                  "recursion too deep")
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
    if v is None:
        return "空"
    if isinstance(v, bool):
        return "真" if v else "假"
    if isinstance(v, float) and v.is_integer() and abs(v) < 1e16:
        return str(int(v))
    if isinstance(v, list):
        return "[" + ", ".join(_elem_text(x) for x in v) + "]"
    return str(v)


def _elem_text(v):
    """列表里的元素：字符带引号（和 Python 风格一致），其余照常"""
    if isinstance(v, str):
        return repr(v)
    return to_text(v)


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
        if not p.get("type"):
            local[p["name"]] = args[idx]
            continue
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
        except GoSignal:
            rt.rt_err(ln, "go/跳转 只能写在程序主体里，不能写在函数里",
                      "go can only be used in the top level")
    rt.depth -= 1
    return result


MAX_JUMPS = 200000


def exec_toplevel(rt, ast, total_lines):
    """程序主体：按行号跳转的线性执行器（go/跳转 在这里生效）"""
    i = 0
    steps = 0
    while i < len(ast):
        steps += 1
        if steps > MAX_JUMPS:
            rt.rt_err(ast[i]["ln"], "跳转次数太多，可能是死循环，检查一下 go/跳转 的目标",
                      "too many jumps, possible infinite loop")
            return
        st = ast[i]
        try:
            exec_stmt(rt, st, None)
            i += 1
        except GoSignal as g:
            if g.target <= 0 or g.target > total_lines:
                rt.rt_err(g.ln, f"目标行号 {g.target} 不存在（文件一共 {total_lines} 行）",
                          f"line {g.target} does not exist")
                return
            j = 0
            while j < len(ast) and ast[j]["ln"] < g.target:
                j += 1
            if j >= len(ast):
                return            # 跳到文件末尾之后：程序结束
            if j == i:
                i += 1            # 跳到本行：照常往下走
            else:
                i = j


def exec_block(rt, ast, local_env):
    for stmt in ast:
        exec_stmt(rt, stmt, local_env)


def exec_stmt(rt, stmt, local_env):
    t = stmt["t"]
    ln = stmt["ln"]

    # ---------- 跳转 ----------
    if t == "go":
        v = eval_expr(rt, stmt["expr"], ln, local_env)
        if rt.err_cn:
            return
        if isinstance(v, bool) or not isinstance(v, int):
            rt.rt_err(ln, f"go/跳转 的行号必须是整数，写的是 {v}",
                      "go needs an integer line number")
            return
        raise GoSignal(v, ln)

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
        if stmt.get("heap"):
            rt.heap_objs.add(stmt["name"])
        return

    # ---------- 删除/delete 释放堆变量 ----------
    if t == "free":
        name = stmt["name"]
        scope = local_env if local_env is not None else rt.env
        if name not in scope:
            rt.rt_err(ln, f"删除 的变量「{name}」不存在", f"cannot delete '{name}'")
            return
        del scope[name]
        rt.heap_objs.discard(name)
        return

    # ---------- 赋值 ----------
    # ---------- 列表下标赋值 ----------
    if t == "setitem":
        scope = local_env if local_env is not None else rt.env
        if stmt["name"] in scope:
            base = scope[stmt["name"]]
        elif stmt["name"] in rt.env:
            base = rt.env[stmt["name"]]
        else:
            rt.rt_err(ln, f"变量「{stmt['name']}」没有定义，请先用类型声明",
                      f"variable '{stmt['name']}' not defined")
            return
        if not isinstance(base, (list, dict, str)):
            rt.rt_err(ln, f"「{stmt['name']}」不是列表，不能用下标赋值",
                      f"'{stmt['name']}' is not a list")
            return
        # 一级一级往下走
        cur = base
        try:
            for expr_i in stmt["indices"][:-1]:
                k = eval_str_value(rt, expr_i, ln, local_env)
                if k is None and rt.err_cn:
                    return
                cur = cur[k]
        except Exception as e:
            rt.rt_err(ln, f"下标取值失败：{e}", f"index failed: {e}")
            return
        base = cur
        idx = eval_str_value(rt, stmt["indices"][-1], ln, local_env)
        if idx is None and rt.err_cn:
            return
        v = eval_str_value(rt, stmt["expr"], ln, local_env)
        if v is None and rt.err_cn:
            return
        if stmt["op"] is not None:
            try:
                cur = base[idx]
            except Exception:
                rt.rt_err(ln, f"下标 {idx} 越界", f"index {idx} out of range")
                return
            if stmt["op"] == "+":
                v = cur + v
            elif stmt["op"] == "-":
                v = cur - v
            elif stmt["op"] == "*":
                v = cur * v
            elif stmt["op"] == "/":
                if v == 0:
                    rt.rt_err(ln, "除数不能为 0", "division by zero")
                    return
                v = cur / v
        try:
            base[idx] = v
        except Exception as e:
            rt.rt_err(ln, f"下标赋值失败：{e}", f"index assignment failed: {e}")
        return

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
        line = " ".join(parts)
        size = heading_size(stmt.get("tag") or "")
        rt.draw_cmds.append({
            "text": line,
            "x": 0,
            "y": rt.print_y,
            "size": size,
            "color": stmt.get("color") or "#000000",
        })
        rt.print_y += line_step(size)
        return

    # ---------- 画布设置 ----------
    if t == "canvas_import":
        rt.canvas_imported = True
        return

    if t == "canvas_set":
        v = eval_str_value(rt, stmt["expr"], ln, local_env)
        if v is None and rt.err_cn:
            return
        if isinstance(v, bool) or not isinstance(v, (int, float)):
            rt.rt_err(ln, f"CFP {stmt['name']} 后面要写数字，例如 CFP width = 900",
                      f"CFP {stmt['name']} needs a number")
            return
        n = int(v)
        if stmt["name"] == "width":
            if n < 200 or n > 8000:
                rt.rt_err(ln, "CFP width 要在 200~8000 之间", "CFP width must be 200~8000")
                return
            rt.canvas_w = n
        elif stmt["name"] == "height":
            if n != 0 and (n < 120 or n > 20000):
                rt.rt_err(ln, "CFP height 要在 120~20000 之间（0 表示自动）",
                          "CFP height must be 120~20000 (0 = auto)")
                return
            rt.canvas_h = n
        else:
            if n < 10 or n > 400:
                rt.rt_err(ln, "CFP line_height 要在 10~400 之间",
                          "CFP line_height must be 10~400")
                return
            rt.canvas_lh = n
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
    # ---------- 三段 for：循环(整数 i = 1, i <= 10, i += 1) ----------
    if t == "loop_cfor":
        err0 = len(rt.err_cn)   # 只关心本次循环新产生的错误
        if stmt["init"] is not None:
            exec_stmt(rt, stmt["init"], local_env)
            if len(rt.err_cn) > err0:
                return
        guard = 0
        while True:
            v = eval_str_value(rt, stmt["cond"], ln, local_env)
            if v is None and rt.err_cn:
                return
            if not v:
                break
            try:
                exec_block(rt, stmt["body"], local_env)
            except BreakSignal:
                break
            except ContinueSignal:
                pass
            if stmt["update"] is not None:
                exec_stmt(rt, stmt["update"], local_env)
                if len(rt.err_cn) > err0:
                    return
            guard += 1
            if guard > MAX_LOOP:
                rt.rt_err(ln, "循环次数太多，可能忘了更新循环变量",
                          "loop runs too many times")
                return
        return

    # ---------- 计数循环：从 1 到 10（旧写法，保留执行） ----------
    if t == "loop_count":
        a = eval_str_value(rt, stmt["start"], ln, local_env)
        if a is None and rt.err_cn:
            return
        b = eval_str_value(rt, stmt["end"], ln, local_env)
        if b is None and rt.err_cn:
            return
        if not isinstance(a, int) or not isinstance(b, int):
            rt.rt_err(ln, "从…到… 的两头必须是整数", "loop bounds must be integers")
            return
        scope = local_env if local_env is not None else rt.env
        step = 1 if a <= b else -1
        for k in range(a, b + step, step):
            scope[stmt["var"]] = k
            try:
                exec_block(rt, stmt["body"], local_env)
            except BreakSignal:
                break
            except ContinueSignal:
                continue
        return

    # ---------- 遍历：循环 i 在 列表 ----------
    if t == "loop_iter":
        seq = eval_str_value(rt, stmt["iter"], ln, local_env)
        if seq is None and rt.err_cn:
            return
        if not isinstance(seq, (list, str, range)):
            rt.rt_err(ln, "遍历的对象必须是列表或字符", "cannot iterate this value")
            return
        scope = local_env if local_env is not None else rt.env
        for item in list(seq):
            scope[stmt["var"]] = item
            try:
                exec_block(rt, stmt["body"], local_env)
            except BreakSignal:
                break
            except ContinueSignal:
                continue
        return

    if t == "loop":
        cond = stmt["cond"].strip()
        # 遍历形式：循环 (i in 列表)
        m_iter = re.match(r"^([\w\u4e00-\u9fff]+)\s+(?:in|在)\s+(.+)$", cond)
        if m_iter:
            var = m_iter.group(1)
            seq = eval_str_value(rt, m_iter.group(2).strip(), ln, local_env)
            if seq is None and rt.err_cn:
                return
            try:
                items = list(seq)
            except TypeError:
                rt.rt_err(ln, f"「{m_iter.group(2).strip()}」不能遍历，要用列表或 range()",
                          "object is not iterable")
                return
            scope = local_env if local_env is not None else rt.env
            for item in items:
                scope[var] = item
                try:
                    exec_block(rt, stmt["body"], local_env)
                except BreakSignal:
                    break
                except ContinueSignal:
                    continue
            return
        # 纯整数 -> 循环次数
        times = None
        if re.fullmatch(r"\d+", cond):
            times = int(cond)
        elif IDENT_RE.match(cond):
            v = eval_str_value(rt, cond, ln, local_env)
            if not rt.err_cn and isinstance(v, int) and not isinstance(v, bool):
                times = v
        if times is not None:
            # 次数循环自动生成计数变量 i（1 到 times）；已有 i 就沿用，不另建
            scope = local_env if local_env is not None else rt.env
            for k in range(1, times + 1):
                scope["i"] = k
                try:
                    exec_block(rt, stmt["body"], local_env)
                except BreakSignal:
                    break
                except ContinueSignal:
                    continue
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
            except ContinueSignal:
                continue
        return

    # ---------- break / 跳出 ----------
    if t == "break":
        raise BreakSignal()

    # ---------- continue / 跳过 ----------
    if t == "continue":
        raise ContinueSignal()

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


# ============================================================
# 无限递归静态检测（执行前就报错）
# ============================================================

_SELF_CALL_CACHE = {}


def _expr_calls_self(expr, fname):
    if not expr:
        return False
    pat = r"(?<![\w\u4e00-\u9fff])" + re.escape(fname) + r"\s*\("
    return re.search(pat, expr) is not None


def _scan_block(stmts, fname, conditional, hits):
    """conditional=True 表示这段代码在判断/循环里，不一定执行，不算必然无限递归"""
    for st in stmts:
        if st is None:
            continue
        t = st.get("t")
        if t == "func":
            continue
        exprs = []
        for k in ("expr", "cond", "text"):
            if st.get(k):
                exprs.append(st[k])
        for e in st.get("items") or []:
            exprs.append(e)
        if t == "loop_cfor":
            for k in ("init", "update"):
                sub = st.get(k)
                if sub:
                    _scan_block([sub], fname, conditional, hits)
        for e in exprs:
            if not conditional and _expr_calls_self(e, fname):
                hits.append(st.get("ln", 0))
        if t == "if":
            for br in st.get("branches") or []:
                _scan_block(br[1] or [], fname, True, hits)
            continue
        if t in ("loop", "loop_count", "loop_iter", "loop_cfor"):
            _scan_block(st.get("body") or [], fname, True, hits)
            continue
        if t == "return":
            break          # 返回之后同一层不可达
        if t in ("break", "continue"):
            break


def _has_branch(stmts):
    """函数体里有没有 如果 / 循环 —— 有就说明这条递归有出口的可能，不拦"""
    for st in stmts:
        if st is None:
            continue
        if st.get("t") in ("if", "loop", "loop_count", "loop_iter", "loop_cfor"):
            return True
    return False


def check_infinite_recursion(ast, rt):
    """函数体里一条直线走到头、还直接调用自己 -> 必然无限递归，解析完就报错"""
    for st in ast:
        if st is None or st.get("t") != "func":
            continue
        body = st.get("body") or []
        if _has_branch(body):
            continue
        hits = []
        _scan_block(body, st["name"], False, hits)
        if hits:
            rt.err(hits[0],
                   f"函数「{st['name']}」在自己里面直接调用自己，没有停止条件，会无限递归",
                   f"infinite recursion in '{st['name']}'")


def run_interpreter(code_text):
    """
    返回 {"output_text": str, "draw_cmds": [...]}
    """
    rt = Runtime()
    ast = compile_code(code_text, rt)
    register_functions(rt, ast)

    if not rt.err_cn:
        check_infinite_recursion(ast, rt)

    if not rt.err_cn:
        try:
            exec_toplevel(rt, ast, len(code_text.split("\n")))
        except BreakSignal:
            rt.rt_err(0, "跳出 出现在循环外", "break used outside loop")
        except ContinueSignal:
            rt.rt_err(0, "跳过 出现在循环外", "continue used outside loop")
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

    # 程序运行完毕：没有手动删除的堆变量自动回收
    for _name in list(rt.heap_objs):
        if _name in rt.env:
            del rt.env[_name]
    rt.heap_objs.clear()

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
    def _fmt(v):
        if isinstance(v, bool):
            return "真" if v else "假"
        if isinstance(v, list):
            return "[" + ", ".join(_fmt(x) for x in v) + "]"
        return repr(v)

    buf.append("\n【全部变量】{" +
               ", ".join(f"'{k}': {_fmt(v)}" for k, v in rt.env.items()) + "}")

    return {
        "output_text": "\n".join(buf),
        "draw_cmds": rt.draw_cmds,
        "err_cn": rt.err_cn,
        "err_en": rt.err_en,
        "canvas_width": rt.canvas_w,
        "canvas_height": rt.canvas_h,
        "line_height": rt.canvas_lh,
    }


# ============================================================
# 13. 画布输出接口（与 C++ 版 cfp_result_json 完全同构）
# ============================================================

def canvas_json(result, width=1000, line_height=30):
    """
    把 run_interpreter 的返回值转成画布 JSON（普通 dict，可直接 json.dumps）。
    结构和 C++ 版 cfp -j 的输出一模一样，前端一套代码两边通用。
    """
    cmds = result.get("draw_cmds", [])
    err_cn = result.get("err_cn", [])
    err_en = result.get("err_en", [])

    width = result.get("canvas_width", width) or width
    line_height = result.get("line_height", line_height) or line_height

    bottom = 0
    for c in cmds:
        b = c.get("y", 0) + c.get("size", 24)
        if b > bottom:
            bottom = b
    height = bottom + 40
    if height < 320:
        height = 320
    fixed_h = result.get("canvas_height", 0) or 0
    if fixed_h > 0:
        height = fixed_h

    return {
        "ok": not err_cn,
        "canvas": {"width": width, "height": height, "line_height": line_height},
        "cmds": [
            {
                "text": c.get("text", ""),
                "x": c.get("x", 0),
                "y": c.get("y", 0),
                "size": c.get("size", 24),
                "color": c.get("color", "#000000"),
            }
            for c in cmds
        ],
        "output": result.get("output_text", ""),
        "errors_cn": err_cn,
        "errors_en": err_en,
    }


if __name__ == "__main__":
    import sys

    argv = sys.argv[1:]
    as_json = "-j" in argv or "--json" in argv
    files = [a for a in argv if not a.startswith("-")]

    if files:
        with open(files[0], encoding="utf-8") as f:
            src = f.read()
    else:
        src = "" if sys.stdin.isatty() else sys.stdin.read()

    if src.strip():
        res = run_interpreter(src)
        if as_json:
            import json as _json
            print(_json.dumps(canvas_json(res), ensure_ascii=False, indent=2))
        else:
            for _c in res["draw_cmds"]:
                print(_c["text"])
            print(res["output_text"])
