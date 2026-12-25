# FH4 Drivatar Remover 2.0.0 — 模组文件夹

本 Mod 专用于《极限竞速：地平线4》单人模式，可删除单人自由漫游中的所有人机车辆
（Drivatar），不包括 NPC 车辆。游戏根目录还需要 dinput8.dll 加载器（发布包已附带）。

完整加载需要以下位置：

- 游戏根目录\dinput8.dll
- 游戏根目录\FH4Mods\FH4DrivatarControl\FH4DrivatarControl.asi
- 游戏根目录\FH4Mods\FH4DrivatarControl\FH4DrivatarControl.ini

## 使用

1. 先退出游戏。
2. 把 dist 里的 dinput8.dll 和 FH4Mods 文件夹放到 ForzaHorizon4.exe 同层。
3. 从 Steam 正常启动，进入离线单人自由漫游。无需打开任何 exe。
4. 游戏内按 F9 可临时开关。关闭时会把 MinDrivatarsForFreeroam / MaxDrivatarsToAcquire
   写回启动时读到的原值（实测 11 / 15）。

日志：游戏目录\FH4Mods\FH4ModsLoader.log 和
游戏目录\FH4Mods\FH4DrivatarControl\FH4DrivatarControl.log。
看到“已应用 (自动): MinDrivatarsForFreeroam=0, MaxDrivatarsToAcquire=0”即已生效。

只支持 Steam 版 1.478.564.0，仅在离线单人自由漫游使用。详细原理、编译、风险与
验证记录见项目根目录 README.md。

卸载：退出游戏后删除整个 FH4DrivatarControl 文件夹；如果游戏根目录的 dinput8.dll
只为这个模组安装，也一并删除。无需修改任何 Steam 设置。
