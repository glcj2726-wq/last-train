# 末日列车 · The Last Train

一款用 C++17 和 Cocos2d-x 4.0 开发的回合制卡牌游戏。选择工程师或研究员，在角色生命与列车耐久耗尽前击退敌人。支持单人三战护送、同机双人和局域网合作。

**[下载 Windows 游戏包（v1.0.0）](https://github.com/glcj2726-wq/last-train/releases/download/v1.0.0/LastTrain-Windows-v1.0.0.zip)** · [发行说明与校验文件](https://github.com/glcj2726-wq/last-train/releases/tag/v1.0.0) · [完整操作说明](docs/PLAY.txt)

## 运行游戏

1. 在 Windows 10 或 11 上下载 `LastTrain-Windows-v1.0.0.zip`，右键选择「全部解压」。GitHub 自动提供的 Source code 压缩包只含源码。
2. 打开解压后的 `LastTrain-Windows-v1.0.0` 文件夹，双击 **`CoopDeckbuilder.exe`**。移动游戏时请保留同目录的四个 DLL 和整个 `Resources` 文件夹。
3. 需要支持 x86 应用、桌面 OpenGL 2.1 或更高版本的显卡驱动，以及简体中文字体。运行发行包无需安装开发工具。如需大窗口，在游戏目录打开 PowerShell，运行 `.\CoopDeckbuilder.exe --large`。

### 单人护送

选择「单人护送」和角色，点击「开始护送」。先看右上角的敌人行动预告，再将鼠标移到手牌上查看效果。点击卡牌，需要目标时再点击敌人。右下角拉杆结束回合，右上角「日志」可以回看结算顺序。

- **工程师**的「加固车厢」给列车加盾，「防御」只保护角色。每打出一张为列车加盾的牌获得 1 个零件，集满 3 个自动修复最多 4 点耐久。
- **研究员**携带毒液增幅器。毒气弹施加 4 层毒，增幅器额外施加 1 层。再打出「毒素催化」可消耗这 5 层毒，造成 10 点能被护盾抵挡的伤害。

依次挑战掠夺者、破轨手和装甲指挥官。前两战获胜后点击「继续冒险」，选牌加入牌组，再前往维修站恢复耐久，或在补给站多选一张牌。

### 双人合作

两人各自出牌，共享列车和敌人状态。双方都结束回合后敌人才行动。双人模式为独立的一场战斗，不继承单人冒险遗物。

- **局域网**：两台电脑使用同一版本，接入同一局域网，均选择「双人合作」→「局域网联机」。房主创建房间，队友输入房主显示的局域网 IPv4 地址加入。选择不同角色，双方点击「准备」，由房主开始战斗。连接使用 TCP 28888 端口。
- **同机双人**：在一台电脑上选择「双人合作」→「同机双人」，通过「换视角」轮流操作。此模式无需联网。

## 源码导览

| 模块 | 主要职责 | 代码入口 |
| --- | --- | --- |
| 战斗核心 | 回合、出牌校验、伤害和护盾结算、胜负判定 | [Battle](src/core/battle.h) · [实现](src/core/battle.cpp) |
| 界面与交互 | 选牌、目标选择、战况更新、动画与日志 | [BattleScene](src/app/battle_scene.cpp) · [BattleSession 与 BattleHost](src/app/battle_session.cpp) |
| 卡牌和遗物 | 卡牌费用、效果、角色能力与遗物触发 | [卡牌定义](src/content/cards.json) · [能力实现](src/content/abilities.cpp) |
| 敌人与冒险 | 选招、战后选牌、站点和跨战状态 | [敌人策略](src/adventure/enemy.cpp) · [Run](src/adventure/run.cpp) |
| 局域网 | 房间、通信、请求去重与战况同步 | [房间](src/network/game_room.cpp) · [BattleLink](src/network/battle_link.cpp) |

以一次出牌为例，界面把手牌实例编号和目标交给 `BattleSession`。单人模式由本地处理，联机模式则交由房主处理。`BattleHost` 核对战况版本后调用 `Battle::play`。战斗核心完成结算，再将各自可见的战况与事件返回给玩家。

## 从源码构建

在 Windows 上准备 Visual Studio 2022 或 2026，安装「使用 C++ 的桌面开发」、MSVC x86 工具链、Windows SDK 及 CMake 工具。目标平台为 Win32（x86）Release。建议将源码放在较短的英文路径。

在仓库根目录的 PowerShell 中运行以下命令，可以先测试不依赖游戏引擎的逻辑。

```powershell
.\scripts\build.ps1 -TestsOnly
```

构建图形界面需要另行下载 [Cocos2d-x 4.0 完整发行包](https://digitalocean.cocos2d-x.org/Cocos2D-X/cocos2d-x-4.0.zip)，其中应包含 `metal-support-22` 预编译依赖。将 ZIP 保存到下载目录后运行以下命令。准备脚本会校验文件的 SHA-256。

```powershell
.\scripts\prepare.ps1 -Zip "$HOME\Downloads\cocos2d-x-4.0.zip"
.\scripts\build.ps1 -Run
```

生成的程序位于 `build\win32\Release\CoopDeckbuilder.exe`。使用 Git 克隆的干净工作区还可运行 `.\scripts\package.ps1` 生成游戏包。联机界面的两个源文件使用 CP936 编码，构建配置已指定对应字符集。

## 素材与组件

本仓库提供 v1.0.0 的独立源码快照。图像包含团队使用生成式 AI 制作的素材和来自 Game-icons.net 的 Lorc 图标。详见[素材来源与署名](assets/train/CREDITS.md)和[第三方组件许可](docs/THIRD_PARTY_NOTICES.txt)。

