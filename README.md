# BulkCurveFix — 高力量体型平滑收敛补丁（“古神之躯/肉瘤子”修复）

> **开源仓库 / Source Code**: https://github.com/wueghbfc/Kenshi-BulkCurveFix  
> **最新版本下载 / Latest Release**: https://github.com/wueghbfc/Kenshi-BulkCurveFix/releases/latest  
> **开源协议 / License**: MIT  
>
> **双模式（两头通吃）原生 x64 插件**：既支持 **零前置独立安装**（原生 Ogre3D `Plugins_x64.cfg`），也原生兼容 **`RE_Kenshi` 创意工坊自动加载**（同时导出 `dllStartPlugin` / `dllStopPlugin` 与 `?startPlugin@@YAXXZ`）。

---

## 为什么需要 DLL 插件？

Kenshi 的角色体型分为两套系统：
1. **肌肉青筋线条（Normal Map）**：可用纯 FCS `.mod` 替换法线贴图（如 Shidan 的 *No Muscle Definition*）。
2. **物理体积膨胀（Physical Bulk）**：由 `kenshi_x64.exe` 引擎硬编码计算 `(max(力量, 武器锻造, 护甲锻造) * 0.01 - 0.2) / 0.79`，并且**没有对 100 以上的力量做上限或收敛**。配合高上限 Mod（如 `MaxStats500`）时，力量 500 会让 `bulk` 飙升至 `6.076`（骨骼粗度直接变成 `2.64x`），这就是玩家戏称的“肉瘤子 / 古神之躯”。

纯 FCS `.mod` 无法修改该公式，因此本 Mod 通过 Kenshi 引擎原生的插件接口加载一个轻量级 `.dll`，在内存中对 `AppearanceHuman::calculateStatsAppearance` 做平滑重映射：
- **v1.1 默认平滑有理渐近曲线（`CurveMode=1`）**：在 `KneeBulk=0.50`（力量约 60）之前完全保持原版线性成长，之后柔和过渡至渐近上限 `MaxBulk=0.92`（主骨骼缩放上限 `1.248x`，稳稳收在美术设计的 `1.270x` 头身比例以内）；从 60 → 100 → 500 → 99,999 **全程平滑、无折角、永不畸变**；
- **兼容旧版**：如需 v1.0 的 `tanh` 曲线，可在 INI 中改设 `CurveMode=0`；
- **全图生效**：玩家队员、NPC、以及自定义种族全部自动生效，读老存档即刻恢复正常体型，无需整形医生，也不污染存档。

### 曲线对比表（v1.1 默认参数）

| 力量 | 原版 `bulk` | 原版主骨骼缩放 | **v1.1 `bulk`** | **v1.1 主缩放 (男 `1.27`)** | **v1.1 主缩放 (女 `1.24`)** |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | `-0.2532` | `0.932x` | `-0.2532` | `0.932x` | `0.939x` |
| 20 | `0.0000` | `1.000x` | `0.0000` | `1.000x` | `1.000x` |
| 50 | `0.3797` | `1.103x` | `0.3797` | `1.103x` | `1.091x` |
| 60 | `0.5063` | `1.137x` | `0.5052` | `1.136x` | `1.121x` |
| 80 | `0.7595` | `1.205x` | `0.6427` | `1.174x` | `1.154x` |
| 99 | `1.0000` | `1.270x` | `0.7092` | `1.191x` | `1.170x` |
| 100 | `1.0127` | `1.273x` | `0.7118` | `1.192x` | `1.171x` |
| 200 | `2.2785` | `1.615x` | `0.8273` | `1.223x` | `1.199x` |
| 500 | `6.0759` | **`2.641x`** | `0.8852` | `1.239x` | `1.212x` |
| 2000 | `25.0633` | **`7.767x`** | `0.9116` | `1.246x` | `1.219x` |
| **99999** | `1265.5569` | **`342.700x`** | **`0.9198`** | **`1.248x`** | **`1.221x`** |

---

## 安全性与透明说明

本插件 **完全开源**（见 `src/` 目录及 [GitHub 仓库](https://github.com/wueghbfc/Kenshi-BulkCurveFix)），**绝不修改 `kenshi_x64.exe` 本体文件**，也**不修改存档数据**，仅在游戏运行时通过 AOB 特征码在内存中做 14 字节无损 Hook（如版本不匹配会自动放弃挂载并写入日志，不会崩溃）。

- 零第三方 C++ 运行库依赖（仅导入 `KERNEL32.dll` 与 Windows 系统 UCRT）；
- 独立安装时仅改动两个地方：
  1. 将 `BulkCurveFix.dll`（及默认 `BulkCurveFix.ini`）复制到 Kenshi 根目录；
  2. 在 `Plugins_x64.cfg` 末尾追加一行 `Plugin=BulkCurveFix`（安装脚本首次运行会自动备份为 `Plugins_x64.cfg.bak`）。
- 附带的 `Install_Uninstall_Standalone.bat` 为**纯明文批处理脚本**（非打包 `.exe`），右键用记事本打开即可审阅每一行命令。

---

## 安装方式（二选一）

### 方式 A：零前置独立安装（推荐纯原版玩家，无需 `RE_Kenshi`，无需降级 `1.0.68`）
- **自动安装**：双击 `Install_Uninstall_Standalone.bat`，输入 `1` 回车即可（输入 `2` 一键卸载）。
- **纯手动安装**（如果你不想运行任何脚本）：
  1. 把 `BulkCurveFix.dll` 和 `BulkCurveFix.ini` 复制到 `kenshi_x64.exe` 所在的游戏根目录；
  2. 用记事本打开根目录下的 `Plugins_x64.cfg`，在末尾新增一行：
     ```ini
     Plugin=BulkCurveFix
     ```
  3. 卸载时删掉 `BulkCurveFix.dll` 和那一行即可。

### 方式 B：`RE_Kenshi` 创意工坊自动加载（已装 `RE_Kenshi` 的玩家）
1. 订阅本 Mod 并在启动器中勾选 `BulkCurveFix.mod`；
2. 无需复制 DLL 或修改 `Plugins_x64.cfg`，`RE_Kenshi` 会自动识别并加载本 Mod 目录下的 `BulkCurveFix.dll`。

*(两种方式同时存在时也不会重复挂载，内部已做幂等保护。)*

---

## 参数微调（`BulkCurveFix.ini`）

INI 读取优先级：`DLL 同目录` > `游戏根目录` > `mods\BulkCurveFix\`，修改后重启游戏生效：

| 参数 | 默认值 | 说明 |
| :--- | :---: | :--- |
| `Enabled` | `1` | `1` 启用 / `0` 临时禁用 |
| `CurveMode` | `1` | `1` 平滑有理渐近曲线（v1.1 默认） / `0` 旧版 `tanh` |
| `KneeBulk` | `0.50` | 开始柔和收束曲线的原始 bulk 阈值（`0.50` ≈ 力量 60） |
| `MaxBulk` | `0.92` | 渐近上限（`0.92` 对应主骨骼 `1.248x`，稳稳收在原版 `1.270x` 设计比例内） |
| `CurveSoftness` | `1.20` | `CurveMode=1` 过渡柔和度（越大越平缓，`1.00` 为严格 C1 切线连续） |
| `Over100Span` | `3.00` | 仅 `CurveMode=0`（旧版 `tanh`）生效的跨度参数 |
| `MinBulk` | `-0.35` | 低力量偏瘦下限保护 |
| `BaseScale` | `1.00` | `KneeBulk` 以下区间整体缩放系数 |
| `FemaleBulkScale` | `1.00` | 女性正向体型系数（嫌金刚芭比可改为 `0.70~0.85`） |
| `MuscleMax` / `FemaleMuscleMax` | `1.00` | 肌肉青筋法线贴图混合上限 `[0~1]` |
| `EnableLogging` | `1` | 输出精简日志至 `<游戏根目录>\BulkCurveFix.log` |

---

## 验证是否生效

启动游戏并读取包含高力量角色的存档后，查看游戏根目录下的 `BulkCurveFix.log`：
- 看到 `AOB matched uniquely` 与 `Hook installed successfully` 表示挂载成功；
- 看到 `[Sample 1] isFemale=... rawBulk=... -> newBulk=...` 表示曲线重映射已实时生效。

---

## English Summary

**BulkCurveFix** is an open-source (MIT), dependency-free dual-mode x64 plugin for Kenshi (`1.0.65`–`1.0.68`) that smoothly remaps high-Strength physical muscle bulk so characters stay naturally proportioned all the way from Strength `0` to `99,999` instead of bloating into grotesque blobs.

- **Source & Releases**: https://github.com/wueghbfc/Kenshi-BulkCurveFix
- **Standalone (Zero Requirements)**: Exports `dllStartPlugin` / `dllStopPlugin` for Kenshi's native `Plugins_x64.cfg`. Run the plain-text `Install_Uninstall_Standalone.bat` (or manually copy `BulkCurveFix.dll` + `BulkCurveFix.ini` into your Kenshi root and add `Plugin=BulkCurveFix` to `Plugins_x64.cfg`). Does **not** modify `kenshi_x64.exe` or your saves.
- **`RE_Kenshi` Compatible**: Also exports `?startPlugin@@YAXXZ` with `BulkCurveFix.mod` for automatic Workshop loading if you already use `RE_Kenshi`.
- **Configurable**: Tweak `CurveMode`, `KneeBulk`, `MaxBulk`, `CurveSoftness`, `FemaleBulkScale`, and `MuscleMax` in `BulkCurveFix.ini`.
