# 末日列车 · 素材来源

## 项目自制

world、fx、ui、cards 共 16 幅原图采用 Codex 内置 image_gen 生成，参考本项目此前创作的 B-painted.png。原图不含游戏文字。运行版按显示尺寸缩小并保留透明通道。

## 主菜单与成员选择

`menu/` 使用 项目组 提供的 Codex 内置 image_gen 生成的原创手绘风素材。`title-bg.png` 是含题字的列车夕照，`depot.png` 是车库。主菜单按钮图集从 `title.png` 取出，角色立绘、标题、返回、查看初始牌组按钮、心形、选中角标和出发按钮从 `select.png` 分别截取。角色框线、姓名、生命和牌组信息由程序绘制。两张完整效果图仅供校对。

## 战斗仪表台

`cockpit/` 下的深青铜制台面、角色头像、表盘、螺母、遗物、纸卡底、回合徽章、预告、拉杆和日志图标由项目组使用 AI 图像生成，基于已确认的机械仪表台与浅扇形手牌设计。运行 PNG 从 `console.png`、`instruments.png`、`controls.png` 整理，拆分时保留透明通道并清理两个重叠裁切角。运行时文字、血条、表针及状态均由程序绘制。设计参考图未随游戏分发。

动效用 `fx/battle-fx.png` 为 项目组 提供的 Codex 内置 image_gen 原创透明图集。程序按四行四列取纹理区域，用于爆炸、枪口、毒气、护盾、维修和胜败。弹道、火花、飘字及机械运动由程序绘制。

`world/researcher.png` 为 项目组 提供的 AI 原创研究员立绘，运行版按显示尺寸缩小并保留透明通道。

`world/track_breaker.png`（破轨手）、`world/armored_commander.png`（装甲指挥官）由 项目组 提供，使用 OpenAI 图像生成工具创作。保留透明原图，战斗立绘和仪表台头像共用同一纹理，由程序缩放和取景。

用于毒素催化（卡牌 8）的插画 `cards/08-catalyst.png` 由项目组使用 Codex 内置 image_gen 生成。运行时裁切显示，卡名、费用及伤害预览由程序绘制。

## 图标

以下四幅 PNG 的作者为 Lorc，来源为 [Game-icons.net](https://game-icons.net/)，许可为 [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)。白色透明版本原文件保留。运行样例对能量图标作显示缩放和暖色着色。分发时请保留作者、作品和许可链接。

| 文件 | 原作 | 用途建议 |
| --- | --- | --- |
| icons/bolt-shield.png | [Bolt shield](https://game-icons.net/1x1/lorc/bolt-shield.html) | 护盾 |
| icons/heartburn.png | [Heart burn](https://game-icons.net/1x1/lorc/heartburn.html) | 生命 |
| icons/lightning-trio.png | [Lightning trio](https://game-icons.net/1x1/lorc/lightning-trio.html) | 能量 |
| icons/poison-bottle.png | [Poison bottle](https://game-icons.net/1x1/lorc/poison-bottle.html) | 中毒 |

本包未收录 Kenney 素材或其他字体。
