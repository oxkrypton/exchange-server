# exchange-server

撮合引擎演进考证（Truth Repository）与后续自研实现仓库。

本仓库以杨海坡（haipome）博客文章《重写撮合引擎 如何实现每秒百万订单》为线索，完整归档**十年前初代版本**、**2026 百万级重写版**及其**核心底层组件库**源码与设计文档，作为 AI 与人工双向考证的本地真相源（Single Source of Truth）。

`reference/` 为只读上游对照区；后续自研 Go 版本可直接放在仓库根目录（如 `go.mod`、`cmd/`、`internal/`），与参考源码完全隔离。

---

## 目录架构

```text
exchange-server/
├── README.md                              # 本文件：真相仓库索引与考证地图
├── .gitignore
├── docs/
│   └── article-matchengine.md             # 原文归档（2026-12-14）
└── reference/                             # 上游 C 真相源码（只读对照，已剔除开源托管冗余文件）
    ├── legacy/
    │   └── viabtc_exchange_server/        # 十年前初代版本：单线程 + operlog + MySQL 快照（2~3 万/秒）
    ├── rewrite/
    │   └── exchange_server/               # 2026 重写版：按市场分片 + 组提交 binlog + 无全局锁切点（325 万/秒）
    │       ├── doc/                       # 6 份核心系统设计文档（matchengine/gateway/websocket/kline/history/index）
    │       ├── matchengine/               # 撮合引擎核心源码与配置样例
    │       ├── accesshttp/                # HTTP 接入层
    │       ├── asnw/                      # 引擎内置引用的 asnw 裁剪快照
    │       ├── utils/                     # ut_rwlock / ut_dict_mt / ut_skiplist / ut_pack 及内置 ut_json / ut_dec
    │       └── test/                      # 功能测试、崩溃恢复测试（kill -9 / 截断 binlog）、压测工具 me_bench
    └── libs/                              # 独立上游组件库（含完整单测、示例与 benchmark）
        ├── asnw/                          # 异步网络与线程库（nw_svr / nw_hub / nw_exe / nw_job / nw_http / nw_ws）
        ├── hijson/                        # 小消息高性能 JSON 库（替代 jansson）
        └── sdec/                          # int64 定点数库（替代 mpdecimal）
```

---

## 同步上游仓库

仓库根目录提供 [Makefile](Makefile)，可一键拉取并同步全部 5 个上游仓库（自动复用 `.cache/upstream/` 增量拉取、自动清理开源托管冗余文件、重命名 `AGENTS.md` 为 `UPSTREAM_NOTES.md`，并同步刷新下方 Commit 快照表）：

```bash
make pull   # 一键拉取并同步全部 5 个上游仓库
```

---

## 上游真相源与版本快照

已剥离各子仓库的 `.git`、`LICENSE`/`COPYING`、`.travis.yml`、`CHANGELOG.md`、`.gitignore`、`CLAUDE.md` 及残留缓存目录，并将上游 `AGENTS.md` 重命名为 `UPSTREAM_NOTES.md`（保留架构与构建约束，避免干扰当前仓库的 AI Agent 指令加载）。

| 本地路径 | 上游仓库 | 抓取 Commit | 提交日期 | 角色说明 |
| :--- | :--- | :--- | :--- | :--- |
| `reference/legacy/viabtc_exchange_server` | `https://github.com/viabtc/viabtc_exchange_server` | `2289c53f` | 2021-08-25 | 初代开源版（单线程、operlog、jansson、mpdecimal） |
| `reference/rewrite/exchange_server` | `https://github.com/haipome/exchange_server` | `f93661cb` | 2026-12-25 | 2026 重写 Demo（完整持久化下 325 万~567 万/秒） |
| `reference/libs/asnw` | `https://github.com/haipome/asnw` | `e3513347` | 2026-12-25 | 异步网络与多线程/多进程框架（基于 libev） |
| `reference/libs/hijson` | `https://github.com/haipome/hijson` | `58501393` | 2026-12-22 | 无树直写、单次分配小消息 JSON 库 |
| `reference/libs/sdec` | `https://github.com/haipome/sdec` | `ad095283` | 2026-12-22 | 16 字节 `int64` 栈上定点数库 |

---

## AI 考证速查地图（旧版 vs 新版）

当需要对文章中的任何设计做源码级核实时，优先按以下路径对照：

| 考证主题 | 旧版（`reference/legacy/viabtc_exchange_server/`） | 新版（`reference/rewrite/exchange_server/`） | 对应设计文档 / 组件库 |
| :--- | :--- | :--- | :--- |
| **整体设计规范与约束** | `README.md` | `README.md`、`UPSTREAM_NOTES.md` | `doc/matchengine_design.md` |
| **撮合核心与订单簿** | `matchengine/me_market.c`、`me_trade.c` | `matchengine/me_order.c`、`me_market.c` | `doc/matchengine_design.md` §5, §7 |
| **资产与余额（名 vs ID）** | `matchengine/me_balance.c`、`me_update.c` | `matchengine/me_asset.c`、`me_balance.c`、`me_funds.c` | `doc/matchengine_design.md` §3, §5 |
| **持久化（operlog vs binlog 组提交）** | `matchengine/me_operlog.c` | `matchengine/me_binlog.c`、`utils/ut_pack.c` | `doc/matchengine_design.md` §9 |
| **快照与恢复（MySQL vs fork 本地）** | `matchengine/me_dump.c`、`me_load.c`、`me_persist.c` | `matchengine/me_snapshot.c` | `doc/matchengine_design.md` §10 |
| **并发模型与读写分离** | 单线程 `matchengine/me_server.c` | `me_server.c`（IO）、`me_writer.c`（按市场写）、`me_reader.c`（读） | `doc/matchengine_design.md` §4, §6；`reference/libs/asnw/` |
| **深度快照（现算 vs 定时只读快照）** | `matchengine/me_server.c`（查询遍历订单簿） | `matchengine/me_depth.c` | `doc/matchengine_design.md` §13 |
| **底层锁与并发哈希表** | 无多线程锁 | `utils/ut_rwlock.c`、`utils/ut_dict_mt.c`、`utils/ut_skiplist.c` | `doc/matchengine_design.md` §6 |
| **JSON 与定点数替代** | 依赖 `jansson` + `mpdecimal` | `utils/ut_json.c`、`utils/ut_dec.c` | `reference/libs/hijson/`、`reference/libs/sdec/` |
| **功能、崩溃与性能验证** | `test/` | `test/me_test.py`、`test/me_crash_test.py`、`test/me_bench.c` | `UPSTREAM_NOTES.md`（Build and test） |
| **周边扩展系统设计草稿** | `accessws/`、`marketprice/`、`readhistory/` | `doc/{websocket,kline,history,gateway,index}_design.md` | — |
