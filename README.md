# 简派 CFP
## CFP (Jianpai)

> 面向教学的编程语言，支持中英双语关键字，未来还会加入更多语言。操作简单，语法比 Python 更加简洁，无需担心缩进问题，可以轻松编写程序并在画布输出内容，项目目前仍在开发中。

> A teaching-oriented programming language that supports Chinese and English keywords, with more languages planned for the future. It is easy to operate and has simpler syntax than Python. You don't need to worry about indentation, and you can easily write programs for canvas output. This project is still under development.

## ✨ 项目特点

- 定位：新手编程教学
- 多语言关键字：当前支持中文、英文，后续拓展其他语种
- 语法：不强制缩进，降低入门门槛
- 可视化：支持画布输出，`打印` 本身就带位置、字号、颜色
- 画布参数必须显式：`CFP width` / `CFP height` / `CFP canvas`，前缀不能省，`导入 画布` 不能省——宁可多打三个字母，也不让「我明明设了宽高却没生效」这种事发生
- 两个实现：Python 版（`CFP-Interpreter/CFP-Python`）与 C++ 版（`CFP-Interpreter/CFP-C++`），同一份代码行为逐位一致
- ⚠️ 状态：持续迭代开发，暂不适合生产环境

## 📌 快速示例

```cfp
打印("你好简派")
print("Hello CFP")
```

画布示例（系统变量必须带 `CFP` 前缀，且必须先 `导入 画布`）：

```cfp
导入 画布
CFP width = 900
CFP height = 600
打印("这行字画在画布上", h1, "#1b6fd1")
CFP canvas = 0
打印("这行输出到终端")
```

写错不会悄悄放过：

| 写法 | 结果 |
|---|---|
| `width = 900` | 语法错误：「width」是画布自带的系统变量，必须带 CFP 前缀 |
| `CFP width = 900`，但没 `导入 画布` | 语法错误：还没有导入「画布」库 |
| `整数 width = 900` | 语法错误：系统变量不能自己定义 |

## 📁 目录结构

```
CFP-lang/
├── CFP-Interpreter/
│   ├── CFP-Python/
│   │   ├── interp.py          解释器（唯一必需文件，纯标准库）
│   │   ├── app.py             本地画布后端（Flask）
│   │   ├── index.html         画布前端
│   │   └── requirements.txt
│   └── CFP-C++/
│       ├── cfp_main.cpp       运行时、内建函数、输出
│       ├── cfp_main.h         共享声明（Runtime / 语句节点）
│       ├── cfp_parser.cpp     词法 + 语法解析 + 模块加载
│       ├── cfp_teach.cpp      exe 本地教学模块
│       ├── cfp_http.cpp       HTTP 客户端（连云端）
│       ├── cfp_net.cpp        云端菜单（登录 / 榜单 / 作业 / PK）
│       ├── cfp_setup.cpp      桌面图标、关联 .cfp 文件
│       ├── cfp_edit.cpp       内置全屏编辑器
│       ├── cfp_gui.cpp        Windows GUI 外壳（-mwindows）
│       ├── cfp_docs.h         教程包（由帮助文档生成，内嵌进 exe）
│       ├── cfp_quiz_data.h    题库数据（内嵌）
│       ├── cfp_web_assets.h   编辑器页面（由 editor/desktop.html 生成）
│       ├── gen_web_assets.py  生成 cfp_web_assets.h
│       ├── demo.cfp           演示程序
│       └── 编译说明.txt       各平台编译命令
├── help/
│   ├── 语法速查.md            全语法参考（含 16 章画布）
│   ├── CFP使用手册.md         从零到能写程序
│   ├── 画布接口.md            /run 返回的 JSON 字段约定
│   └── 常见坑.md              20 条踩坑对照
├── docs/
│   └── index.html
├── LICENSE
└── README.md
```

## 🔧 编译

Python 版不用编译：

```
python3 CFP-Interpreter/CFP-Python/interp.py 你的程序.cfp
```

C++ 版（Windows，MinGW / zig）：

```
g++ -std=c++17 -O2 -DUNICODE -D_UNICODE -o CFP.exe cfp_gui.cpp cfp_main.cpp cfp_parser.cpp cfp_teach.cpp cfp_http.cpp cfp_net.cpp cfp_setup.cpp cfp_edit.cpp -mwindows -lwinhttp -lws2_32 -lcomctl32 -lcomdlg32 -lshell32 -lgdi32
```

Linux / macOS（无 GUI 外壳）：

```
g++ -std=c++17 -O2 -o cfp cfp_main.cpp cfp_parser.cpp cfp_teach.cpp cfp_http.cpp cfp_net.cpp cfp_setup.cpp cfp_edit.cpp -pthread
```

详细参数见 `CFP-Interpreter/CFP-C++/编译说明.txt`。

## 🌐 相关

- 在线试用与文档：https://cfplang.pythonanywhere.com
- 许可：MIT

## ⚠️ 已知限制

- 第三方模块（`导入 模块名`）在命令行版从同目录 `模块/` 文件夹读取，网页版从审核通过的模块库读取，两边不自动同步
- 模块内部不能再 `导入` 其它模块
- C++ 版的云功能需要联网，离线时只走本地教学模块