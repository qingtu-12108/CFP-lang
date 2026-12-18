# CFP 站点 API 说明（exe / 第三方客户端用）

站点：`https://cfpedu.pythonanywhere.com`；本地调试：`http://127.0.0.1:5000`。
EXE 想连自己的站，设环境变量 `CFP_API=http://你的地址` 再启动。

本文覆盖 8 组接口，都是**已经在线上跑着的**，exe 的云端菜单就是照这份文档实现的。

## 0. 通用约定

| 项 | 规则 |
|---|---|
| 编码 | 请求、响应一律 UTF-8 |
| 请求体 | `Content-Type: application/json`；发帖也支持表单（网页用的那种） |
| 登录态 | 服务端 `Set-Cookie: session=...`，之后每次带 `Cookie: session=...` |
| 成功 | `{"ok": true, ...}` |
| 失败 | `{"ok": false, "error": "中文原因"}`，配合状态码 400 / 401 / 403 / 404 / 413 |
| 时间 | 一律北京时间，`"2026-12-16 14:40"` 这种字符串 |
| 超时建议 | 连 5 s、读 8 s；exe 里就是这么设的 |

```bash
# 登一次，把 cookie 存下来，后面都带着
curl -c ck.txt -X POST https://cfpedu.pythonanywhere.com/api/login \
  -H 'Content-Type: application/json' \
  -d '{"username":"你的账号","password":"你的密码"}'
```

## 1. 认证

| 方法 | 路径 | 说明 |
|---|---|---|
| POST | `/api/register` | 注册。`username` `password` `email`（必填）`role`（student / teacher / school_admin / programmer） |
| POST | `/api/login` | 登录，成功回 `user` 并种 cookie |
| POST | `/api/logout` | 退出，清会话 |
| GET | `/api/me` | 当前登录用户；没登录回 `{"ok":true,"user":null}` |
| POST | `/api/auth/send-code` | 给邮箱发验证码（邮箱验证码登录用） |
| POST | `/api/auth/email-login` | 邮箱 + 验证码 登录 |

```json
POST /api/login
{"username":"测试小明","password":"abc123456"}

200 OK
{"ok":true,"user":{"id":1,"username":"测试小明","role":"student","email":"xm@example.com","school_id":null}}
```

## 2. 成长与排行榜

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/api/me/profile` | 等级、经验、本级进度、勋章、错题数、练习 / 作业 / PK 次数、作品数 |
| POST | `/api/xp/quiz` | 上报考卷成绩，`{"score":18,"total":20}`，按得分率折经验（×10 取整） |
| POST | `/api/xp/homework` | 交作业加经验（网页交作业时自动调，客户端不用管） |
| GET | `/api/rank/<window>` | `day` `week` `month` `year` `all`；回前 20 名 + `me` 自己的名次 |
| GET | `/api/wrongbook` | 错题本 |
| POST | `/api/wrongbook/add` | 加错题 `{"ids":["basic-003"]}` |
| POST | `/api/wrongbook/resolve` | 销一道 `{"id":"basic-003"}` |

```json
GET /api/rank/week
{"ok":true,"window":"week","me":{"username":"测试小明","xp":24,"rank":3},
 "items":[{"rank":1,"username":"小明","xp":120,"level":2}, ...]}
```

经验规则：答对一题 +2，交一次考卷 +15，PK 赢 +20 / 输 +5，交作业 +10。
升级所需：第 1 级 100，之后 `100 × (1 + (等级-1) × 0.25)`。

## 3. 题库

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/api/quiz/overview` | 总题数、10 个方面、15 张卷 |
| GET | `/api/quiz/area/<aid>` | 某方面的题（题面含选项） |
| GET | `/api/quiz/paper/<pid>` | 整卷 |
| POST | `/api/quiz/grade` | 判分：`{"ids":[...],"answers":{qid:答案},"codes":{qid:源码}}` |
| POST | `/api/quiz/assign` | 老师：勾题转作业 `{"class_id":1,"title":"...","ids":[...]}` |

**答案格式（踩过坑，照抄）**

- 单选：填选项字母 `"A"`（不是选项文字）
- 多选：字母排序拼起来 `"AC"`
- 填空：填文字，服务端做归一化（全角 / 空格 / 大小写都不计较）
- 编程：`codes` 里放源码，服务端真跑一遍比输出，再跑隐藏边界断言
- 题号是**字符串**：`basic-003`、`if-006`、`canvas-012`

```json
POST /api/quiz/grade
{"ids":["basic-003"],"answers":{"basic-003":"B"},"codes":{}}

{"ok":true,"score":3,"total":3,"rate":100.0,
 "items":[{"id":"basic-003","ok":true,"pts":3,"gain":3,"std":"B","mine":"B","explain":"..."}]}
```

## 4. 班级与作业

| 方法 | 路径 | 说明 |
|---|---|---|
| GET / POST | `/api/schools` | 学校列表 / 建校（机构管理员） |
| GET | `/api/schools/mine` | 我所在学校 |
| GET / POST | `/api/classes` | 我的班级 / 建班（老师，回 6 位邀请码） |
| POST | `/api/classes/join` | 学生进班 `{"code":"A1B2C3"}` |
| GET | `/api/class/<cid>` | 班级详情（成员、作业） |
| GET | `/api/homework` | 作业列表：学生看自己班的，老师看自己发的（含交了多少人、完成率） |
| POST | `/api/homework` | 老师发作业（题目文字 / 附件 / 截止时间 / 指定班级） |
| GET | `/api/homework/<hid>` | 作业详情 + 我的提交 |
| POST | `/api/homework/<hid>/submit` | 学生交作业 |
| POST | `/api/submission/<sid>/grade` | 老师评分 / 写评语 |
| GET | `/api/admin/review` | 管理员：待审帖子 |
| POST | `/api/admin/review/<pid>` | 通过 / 驳回 |
| GET | `/api/admin/stats` | 站点统计 |

一个班可以有多个老师，学生可以进多个班，**每个班任一老师发的作业都会出现在学生的列表里**。

## 5. PK 闯关

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/api/pk/queue` | 进匹配队列；已有对局直接回 `state`；没人就回 `waiting` |
| GET | `/api/pk/state` | 当前对局状态 |
| GET | `/api/pk/questions?ids=a,b,c` | 取题（不带 ids 就随机 5 道）；**不返回答案** |
| POST | `/api/pk/answer` | 交卷 `{"score":9,"total":15}` |
| POST | `/api/pk/leave` | 退出队列 / 放弃对局 |

流程（exe 里就是这么写的）：

1. `GET /api/pk/queue` → 若 `state.status == "playing"`，其中有 `qids`
2. `GET /api/pk/questions?ids=<qids>` 拿题面
3. 本地收答案 → 先 `POST /api/quiz/grade` 拿真实得分（**别自己算，也别瞎猜**）
4. `POST /api/pk/answer {"score":得分,"total":总分}`
   - 回 `{"waiting":true}`：真人对手还没交，隔 3 秒再发一次同样的分数
   - 回 `{"win":true,"myScore":9,"aiScore":7,"opponent":"小明","gained":20}`：结账

人机对手的得分率 = `min(0.92, 0.55 + 等级×0.03) ± 15% 运气`，保底给你赢面。

## 6. 社区

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/api/posts?sort=new&limit=10&offset=0&q=关键词` | 列表；`sort` 支持 `new` `hot` `following` |
| POST | `/api/posts` | 发作品；JSON 或表单都行 |
| GET | `/api/posts/<pid>` | 详情（正文、代码、附件、作者、赞 / 看 / 收藏） |
| DELETE | `/api/posts/<pid>` | 删自己的 |
| POST | `/api/posts/<pid>/like` | 点赞（再点一次取消） |
| POST | `/api/posts/<pid>/fav` | 收藏 |
| GET | `/api/users/<username>` | 用户主页 |
| GET | `/api/users/<username>/posts` | 某人作品 |
| POST | `/api/users/<username>/follow` | 关注 / 取关 |
| GET / POST | `/api/bugs` | 报 bug（有配额，`/api/bugs/quota` 查） |
| GET / POST | `/api/proposals` | 功能建议 / 投票 |

```json
POST /api/posts
{"title":"用 CFP 画个正弦波","description":"一行一个点","code":"导入 画布\n...","lang":"cfp"}

200 OK
{"ok":true,"id":12,"files":0,"pending":true,"msg":"已提交审核，管理员上线后处理；超过 24 小时会自动通过"}
```

发帖限制：标题 ≤ 80 字，介绍 ≤ 2000 字，代码 ≤ 30000 行且 ≤ 1 MB；
超了请存成 `.cfp` 用附件发。附件支持 `.cfp .py .cpp .h .txt .md .json .pdf .pptx .docx .xlsx .zip .png .jpg .mp4` 等。
**所有帖子先审后发**：管理员上线处理，超过 24 小时系统自动通过。

## 7. 代码库（网页编辑器用）

| 方法 | 路径 | 说明 |
|---|---|---|
| GET / POST | `/api/programs` | 我的云端代码：列出 / 新建或覆盖 |
| GET / DELETE | `/api/programs/<pid>` | 读一条 / 删一条 |

## 8. 运行接口（画布）

| 方法 | 路径 | 说明 |
|---|---|---|
| POST | `/run` | 传纯文本代码，回画布 JSON + 终端输出 + 中英文报错 |
| POST | `/api/check` | 只做语法检查（编辑器实时标红用），回 `{line,msg}` 数组 |
| GET | `/api/info` | 解释器版本、支持的库 |

```json
POST /run   打印("你好")
{"ok":true,"canvas":{"width":900,"height":600},
 "cmds":[{"type":"text","text":"你好","x":20,"y":20,"size":24,"color":"#000000"}],
 "lines":["你好"],"output":"你好","errors_cn":[],"errors_en":[]}
```

## 9. 错误码对照

| 状态码 | 含义 | exe 里怎么处理 |
|---|---|---|
| 400 | 参数不对 | 直接显示 `error` |
| 401 | 没登录 / 会话过期 | 提示重新登录，清掉本地 cookie |
| 403 | 没权限（比如看别人待审的帖） | 显示 `error` |
| 404 | 东西不存在 | 显示 `error` |
| 413 | 太大（代码超行数 / 附件超限） | 提示存成文件用附件发 |
| 500 | 服务端炸了 | 提示「服务器忙，稍后再试」，本地功能照常 |

## 10. 官方客户端怎么用这些接口

`CFP.exe` / `CFP-Student.exe` / `CFP-Teacher.exe` 的「云端」菜单就是这套 API 的参考实现：

- 登录：`POST /api/login`，`Set-Cookie` 存到 `CFP-learning/account.txt`
- 成长 / 排行 / 作业 / PK / 社区：对应上面各节
- 会话续期：每个响应里的 `Set-Cookie` 都回写，cookie 不会中途失效
- 断网：`cfp_http` 给中文提示（超时 / 域名解析失败），本地编辑器、题库、考卷照常跑

想接自己的客户端，照这份文档做就行；有缺的接口在「社区 → 报 bug」里提，或直接发邮件。
