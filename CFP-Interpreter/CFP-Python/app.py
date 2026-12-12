# -*- coding: utf-8 -*-
"""
CFP 画布后端（Python 版）
------------------------------------------------------------
和 C++ 版的 `cfp --serve 8080` 完全同一套接口：

    GET  /            画布页面（同目录的 index.html）
    GET  /api/info    探活：返回版本、实现、可用接口
    POST /run         请求体放 CFP 源码（text/plain，UTF-8），返回画布 JSON

为了不让旧页面直接挂掉，/run 同时接受老的 JSON 请求体 {"code": "..."}，
返回里也保留了旧的 result / draw_cmds 两个字段。

启动：
    python app.py                 # 默认 5000
    PORT=8080 python app.py
"""

import os

from flask import Flask, jsonify, request

from interp import run_interpreter, canvas_json

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
PAGE = os.path.join(BASE_DIR, "index.html")

app = Flask(__name__)
app.json.ensure_ascii = False      # 中文原样输出，不转 \uXXXX
app.json.sort_keys = False
app.config["MAX_CONTENT_LENGTH"] = 8 * 1024 * 1024   # 源码最大 8MB，防手滑


def read_code():
    """兼容两种请求体：纯文本（推荐）或 JSON {"code": "..."}（老页面）"""
    if request.is_json:
        payload = request.get_json(silent=True) or {}
        return str(payload.get("code", ""))
    return request.get_data(as_text=True)


@app.route("/run", methods=["POST"])
def api_run():
    code = read_code()
    try:
        res = run_interpreter(code)
        data = canvas_json(res)
    except Exception as e:                      # 解释器自己崩了也要回 JSON，别让前端空白
        return jsonify({
            "ok": False,
            "canvas": {"width": 1000, "height": 320, "line_height": 30},
            "cmds": [],
            "output": "",
            "errors_cn": ["【服务内部错误】" + repr(e)],
            "errors_en": ["[Internal Error] " + repr(e)],
        }), 500

    # 老字段，给还在用旧前端的页面兜底
    data["result"] = res["output_text"]
    data["draw_cmds"] = res["draw_cmds"]
    return jsonify(data)


@app.route("/api/info", methods=["GET"])
def api_info():
    return jsonify({
        "name": "CFP",
        "version": "1.1.0",
        "impl": "python",
        "api": ["POST /run"],
    })


@app.route("/", methods=["GET"])
@app.route("/index.html", methods=["GET"])
def index_page():
    try:
        with open(PAGE, "r", encoding="utf-8") as f:
            return f.read()
    except FileNotFoundError:
        return ("<h1>找不到 index.html</h1><p>请把 index.html 放在 %s 旁边。</p>" % BASE_DIR,
                404,
                {"Content-Type": "text/html; charset=utf-8"})


@app.after_request
def add_cors(resp):
    """允许别的页面（比如本地 file:// 打开的画布）直接调这个服务"""
    resp.headers["Access-Control-Allow-Origin"] = "*"
    resp.headers["Access-Control-Allow-Headers"] = "Content-Type"
    resp.headers["Access-Control-Allow-Methods"] = "GET, POST, OPTIONS"
    return resp


if __name__ == "__main__":
    port = int(os.environ.get("PORT", 5000))
    print("CFP 画布服务（Python 版）")
    print("  画布页面： http://127.0.0.1:%d/" % port)
    print("  运行接口： POST http://127.0.0.1:%d/run" % port)
    app.run(host="0.0.0.0", port=port, debug=False)