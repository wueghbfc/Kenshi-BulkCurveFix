# BulkCurveFix

修复《Kenshi》高力量属性（100+ / 500 / 99,999）时角色体型无限膨胀、变成“肉瘤子/古神之躯”的小插件。

与传统锁死体型或纯贴图 Mod 不同，它只在内存中平滑重映射引擎的物理膨胀曲线（`bulk`）：低力量仍保持自然变壮，高力量柔和收敛到原版美术设计比例以内（玩家、NPC 和自定义种族均生效）。**不修改 `kenshi_x64.exe` 本体，不污染存档，老存档读档即刻恢复正常。**

**安装（二选一）：**
- **零前置原版玩家（推荐）**：下载 [Latest Release](https://github.com/wueghbfc/Kenshi-BulkCurveFix/releases/latest) 解压，运行纯明文脚本 `Install_Uninstall_Standalone.bat` 输入 `1` 安装（输入 `2` 卸载）；或手动把 `BulkCurveFix.dll` 与 `BulkCurveFix.ini` 放到游戏根目录，并在 `Plugins_x64.cfg` 末尾加一行 `Plugin=BulkCurveFix`。
- **已装 `RE_Kenshi` 的玩家**：放入 `mods/` 或创意工坊订阅后勾选 `BulkCurveFix.mod` 即可自动加载。

**微调：** 打开 `BulkCurveFix.ini` 可自行调整体型上限（`MaxBulk`）、过渡柔和度（`CurveSoftness`）以及女性体型系数（`FemaleBulkScale`），保存后重启游戏生效。开源协议：MIT。

---

## English

A tiny dual-mode x64 plugin for *Kenshi* (`1.0.65`–`1.0.68`) that prevents characters from bloating into grotesque proportions at high Strength (`100+` / `500` / `99,999`).

Instead of locking body sliders or replacing textures, it smoothly remaps the engine's physical bulk curve in memory so characters still grow naturally while converging comfortably within the rig's intended proportions (works for player squads, NPCs, custom races, and existing saves). **Does not modify `kenshi_x64.exe` or save files.**

**Installation (pick one):**
- **Standalone (zero requirements)**: Download the [Latest Release](https://github.com/wueghbfc/Kenshi-BulkCurveFix/releases/latest), run the plain-text `Install_Uninstall_Standalone.bat` (`1` to install, `2` to uninstall), or manually copy `BulkCurveFix.dll` + `BulkCurveFix.ini` to your Kenshi root and add `Plugin=BulkCurveFix` to `Plugins_x64.cfg`.
- **`RE_Kenshi` users**: Place in `mods/` or subscribe on Steam Workshop and enable `BulkCurveFix.mod` for automatic loading.

Edit `BulkCurveFix.ini` to tweak `MaxBulk`, `CurveSoftness`, or `FemaleBulkScale` (restart game to apply). Licensed under MIT.
