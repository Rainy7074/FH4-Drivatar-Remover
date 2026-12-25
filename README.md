# FH4 Drivatar Remover

**《极限竞速：地平线4》单人自由漫游人机车辆清除 Mod**

[English](README.en.md) · [技术与验证记录](docs/VERIFICATION.md) · [更新日志](CHANGELOG.md)

> **本 Mod 专用于《极限竞速：地平线4》（Forza Horizon 4）单人模式，可清除单人自由漫游中的所有人机车辆（Drivatar），不包括 NPC 车辆。**
>
> **This mod is for single-player Forza Horizon 4 only. It removes all Drivatar (AI driver) vehicles from free roam and does not affect NPC vehicles.**

![FH4 Drivatar Remover 生效后的自由漫游](docs/screenshots/after-auto-applied.png)

## 功能

- 清除单人自由漫游中**已经存在**的 Drivatar 人机车辆。
- 让 Freeroam Drivatar 不再继续生成。
- 不处理 **NPC 车辆**（普通环境交通）；玩家车辆、道路、建筑、植被、天气也不在修改范围内。
- 不处理赛事、Horizon Story 或活动的对手；本 Mod 面向自由漫游的 Drivatar 系统。
- 不改存档、不改游戏文件、不改车辆性能、物理或经济系统。
- 游戏启动时自动加载，无需额外启动器；游戏内 <kbd>F9</kbd> 可以临时开关。

### 人机车辆与 NPC 车辆的区别

| 类型 | 本 Mod 是否处理 | 说明 |
|---|---|---|
| Drivatar 人机车辆 | 是 | 自由漫游里头顶显示玩家名、等级标识的 AI 车，由 FreeroamDrivatarComponent 控制 |
| NPC 车辆 | 否 | 普通环境交通车辆；不带头顶玩家名牌 |
| 赛事 / 活动对手 | 否 | 属于赛事流程，不是自由漫游 Drivatar 组件 |
| 玩家车辆 | 否 | 完全不修改 |

## 适用环境

- 游戏：Forza Horizon 4 / 极限竞速：地平线4（Steam 版）
- 模式：单人模式 — 离线自由漫游
- 已验证游戏版本：**1.478.564.0**
- 系统：Windows 10 / 11 x64
- 其他版本或 Microsoft Store / Xbox 版未验证；版本或 vtable 校验失败时不会写入。

## 安装

仓库里的 **dist/** 就是可直接安装的成品（不需要自己编译）：

- dist/dinput8.dll
- dist/FH4Mods/FH4DrivatarControl/FH4DrivatarControl.asi
- dist/FH4Mods/FH4DrivatarControl/FH4DrivatarControl.ini
- dist/INSTALL.txt

步骤：

1. 退出《极限竞速：地平线4》。
2. 把 dist/ 里面的 **dinput8.dll** 和 **FH4Mods** 文件夹复制到 ForzaHorizon4 游戏根目录（与 ForzaHorizon4.exe 同层）。
3. 如果游戏根目录已有另一套 dinput8.dll 加载器，**不要覆盖**；当前版本没有做加载器共存。
4. 正常从 Steam 启动游戏，进入离线单人的自由漫游。无需运行额外的 exe。

> 首次安装需要游戏根目录的 dinput8.dll 加载器。之后更新本 Mod 时，只替换
> FH4Mods/FH4DrivatarControl/ 目录里的内容即可。

## 使用

- 进入离线单人自由漫游并等待地图完全载入。
- 模组会在后台周期扫描目标组件。找到后自动把两个控制字段从 11 / 15 改为 0 / 0。
- 已有带名牌的 Drivatar 会在短时间内消失，之后不再继续生成。
- 游戏内按 **F9**：关闭会恢复原始字段（11 / 15），再按一次重新置 0。
- 退出游戏后，所有内存写入随进程结束；下次启动仍按配置自动生效。

### 日志确认

日志都在游戏目录内：

- FH4Mods/FH4ModsLoader.log
- FH4Mods/FH4DrivatarControl/FH4DrivatarControl.log

生效时应出现：

~~~text
已应用 (自动): MinDrivatarsForFreeroam=0, MaxDrivatarsToAcquire=0
~~~

加载画面中若出现“超过时间预算已中止”，这是正常的加载期保护：单次扫描最多 2 秒，中止后会自动重试。

## 配置

编辑 FH4Mods/FH4DrivatarControl/FH4DrivatarControl.ini，然后重启游戏：

| 键 | 默认值 | 说明 |
|---|---|---|
| StartEnabled | 1 | 定位后立即禁用；0 表示等 F9 手动启用 |
| ToggleHotkey | F9 | F1–F12，或 CTRL+ALT+D 形式；留空禁用热键 |
| RefreshMs | 250 | 应用后复查/纠偏间隔，100–5000 毫秒 |
| RequireVersion | 1 | 必须匹配 1.478.564.0 才写入（建议保持 1） |
| Verbose | 1 | 是否输出未命中的扫描诊断日志 |

## 工作原理

这个 Mod 是进程内的原生 C 代码，通过游戏本身会导入的 dinput8.dll 被自动加载：

1. **加载器**：游戏导入 DirectInput8Create；本地的 dinput8.dll 把调用转发给
   C:\Windows\System32\dinput8.dll，并在独立线程里扫描 FH4Mods 中的 .asi。
2. **版本校验**：核对 ForzaHorizon4.exe 文件版本 1.478.564.0。
3. **签名校验**：核对 FreeroamDrivatarComponent 的主/二级 vtable。
4. **定位对象**：在可读的 MEM_PRIVATE 内存区中按大小降序扫描主 vtable 指针，
   再用二级 vtable 确认候选对象。
5. **写入**：只修改该组件的两个 32 位整数：
   - MinDrivatarsForFreeroam（+0x108，原值 11）
   - MaxDrivatarsToAcquire（+0x158，原值 15）
   改成 0 后，自由漫游池保持为空。

不修改游戏 .text 代码节、存档、注册表、Steam 配置、Steam 启动选项或后台服务。
不读写普通环境交通的 CarSpawnModule。

## 卸载

- 退出游戏。
- 删除 FH4Mods/FH4DrivatarControl/ 文件夹。
- 如果游戏根目录的 dinput8.dll 只为本 Mod 安装，也一并删除。
- 如果只是本次游戏不想生效，在游戏内按 F9 即可（退出后自然失效）。

如需保留加载器供其他 FH4Mods 使用，只删除本 Mod 的子文件夹即可。

## 版本信息

- 当前版本：**v2.0.0** — 2026-12-25
- 新增：进程内自动加载、游戏内 F9 开关、大内存区优先扫描、2 秒扫描预算
- 更新：README 改为中英文；加入使用 Steam 正常启动的实机验证记录
- 构建哈希与更多文件信息见 [dist/SHA256SUMS.txt](dist/SHA256SUMS.txt)

## 目录结构

~~~text
FH4-Drivatar-Remover/
├─ README.md                 中文说明（本文件）
├─ README.en.md              英文说明
├─ CHANGELOG.md
├─ .gitignore
├─ build.ps1                 Zig 构建脚本
├─ src/                      原生 C 源码与配置模板
├─ dist/                     可直接安装的编译产物
├─ docs/                     技术验证记录与截图
└─ tests/                    隔离加载冒烟测试源码
~~~

本项目是原生 DLL Mod，不包含贴图、模型或外部运行时依赖，也不需要安装 Python、Node、.NET 或驱动。

## 开发 / 编译

需要 Zig 0.17.1：

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Zig "C:\path\to\zig.exe"
~~~

构建脚本把输出写入 dist/。源码结构与编译方法详见 build.ps1 与 docs/VERIFICATION.md。

## 已验证 / 未验证

- 已验证：Steam 1.478.564.0；dinput8 自动加载；版本和 vtable 校验；自动 11/15 → 0/0；
  独立 --check 读回 0/0；快速 F9 在 0/0 → 11/15 → 0/0 间切换。
- 未验证：赛事、Horizon Story、线上模式、长时间稳定性、普通交通数量的定量对比。
- v2 关闭后的观察窗口内没有目视到新的 Drivatar；同一 1.478.564.0 的早期 v1 对照曾在写回 11/15 后看到重新出现。
- 详细的实测环境、日志摘录、证据边界见 [docs/VERIFICATION.md](docs/VERIFICATION.md)。

## 注意事项

- **只应在离线单人模式使用**。修改游戏内存可能违反游戏服务条款。
- 仅支持 Steam 1.478.564.0；游戏更新后可能失效，校验不通过时不会写入。
- 非官方 Mod。Forza Horizon 4 及相关商标属于其权利人。
- 两个 DLL 未做数字签名；安全软件可能误报。请自行判断并保留安全防护。
- 游戏根目录需要 dinput8.dll 这个一次性加载器；其他已使用 dinput8.dll 的 Mod 不应被覆盖。
- 本仓库不附 LICENSE 文件；除非另外明确说明，代码版权归仓库所有者所有。
