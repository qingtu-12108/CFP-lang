import os
from flask import Flask, request, jsonify
# 导入隔壁 interp.py 里面的解释器入口函数
from interp import run_interpreter

app = Flask(__name__)


@app.route("/run", methods=["POST"])
def api_run():
    payload = request.get_json()
    code = payload.get("code", "")
    ret = run_interpreter(code)
    return jsonify({
        "result": ret["output_text"],
        "draw_cmds": ret["draw_cmds"]
    })


@app.route("/")
def index_page():
    with open("index.html", "r", encoding="utf-8") as f:
        return f.read()


if __name__ == "__main__":
    port = int(os.environ.get("PORT", 5000))
    app.run(host="0.0.0.0", port=port, debug=False)
#（注：内容由AI生成）
