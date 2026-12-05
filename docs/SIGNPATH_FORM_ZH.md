# SignPath 官网申请表填写稿

2026-12-05 已通过独立空白浏览器读取 https://signpath.org/apply 的实际表单。
未填写或提交个人信息，未勾选服务条款、数据处理同意或营销订阅，也未操作验证码。
以下标签对应当时表单，未来可能调整；申请和审批均未完成。

## 项目字段

| 官网字段 | 建议填写 |
| --- | --- |
| Project Name | AUST WiFi |
| Repository URL | `https://github.com/Mengxun326/AUST-WIFI` |
| Homepage URL | `https://github.com/Mengxun326/AUST-WIFI`；README 已链接签名政策和隐私说明 |
| Download URL | 首次申请可留空。它是选填项，官网要求该下载页说明使用 Foundation 签名；目前还未获批，不应把旧版下载页写成已获赞助 |
| Privacy Policy URL | `https://github.com/Mengxun326/AUST-WIFI/blob/main/docs/PRIVACY_WINDOWS_NATIVE.md` |
| Wikipedia URL (optional) | 留空，不编造百科条目 |
| Tagline | 使用下方一句话介绍 |
| Category | 按实际选项选择最接近网络连接工具的类别，不选择安全扫描或渗透测试类别 |
| Description | 使用下方功能介绍，不复制版本清单或依赖列表 |
| Reputation | 使用下方公开历史说明，并补上最新成功的 CI 地址 |
| Maintainer Type | 按实际选项选择个人维护者，不虚构基金会、公司或学校官方身份 |
| Build System | 按实际选项选择 GitHub Actions |
| First Name / Last Name | 你本人的名字及姓氏；这是将创建的 SignPath 账号信息 |
| Email | 你本人可接收审核邮件的邮箱，只在官网填写 |
| Company Name | 没有对应组织就留空，不把安徽理工大学写成项目维护单位 |
| Primary Discovery Channel | 如实选择实际获知渠道；本次由 AI 助手协助调研，不编造推荐方 |
| Please specify the exact source (optional) | 可以写 `OpenAI ChatGPT-assisted research; official SignPath Foundation website`，或留空 |

## Tagline

```text
A free campus-network authentication and reconnection helper for Anhui University of Science and Technology.
```

## Description

```text
AUST WiFi helps students and teachers at Anhui University of Science and Technology sign in to the campus network using their own authorized accounts and reconnect after interruptions. It uses the school's normal authentication portal and does not bypass authentication, scan for vulnerabilities, or exploit network services. The Windows client stores passwords locally using Windows DPAPI and does not send campus credentials to the project's update server. Project-owned source code is available under the MIT License.
```

## Reputation

```text
The public repository was created in July 2025 and has a history of Windows installer releases, including V2.0, V3.0 and v4.2.2. The software serves a specific university community rather than a general-purpose global audience. We do not claim independently verified active-user counts or media endorsements.

Repository and history:
https://github.com/Mengxun326/AUST-WIFI
https://github.com/Mengxun326/AUST-WIFI/releases
https://github.com/Mengxun326/AUST-WIFI/releases/tag/v4.2.2

Build workflow:
https://github.com/Mengxun326/AUST-WIFI/actions/workflows/native-build.yml

Successful native build with the packaged MIT notice:
https://github.com/Mengxun326/AUST-WIFI/actions/runs/47492079795
```

提交前在 Reputation 后补充最新成功的构建记录，不使用尚在运行、失败或过期的构建作为已通过证据。
增加 MIT 随包分发后的构建已成功；记录见上述链接和 SIGNPATH_APPLICATION.md。CI 产物仍未签名，不代表申请已获批。
不要把 GitHub 下载次数当成独立用户数，也不要为提高审核通过率夸大规模。

## 需要向审核方说明的依赖问题

如果表单没有备注栏，可在审核邮件往来中说明：

```text
The self-contained Windows distribution includes Microsoft's Windows App SDK runtime under its redistribution license. We will sign only our own executable and installer and preserve upstream licenses and signatures. Please confirm whether this runtime redistribution is acceptable under the Foundation's dependency/system-library rules.
```

## 同意项与提交

1. 自行阅读并决定是否接受 SignPath Foundation Code of Conduct，以及证书以基金会名义签发、可能被撤销的条款。
2. `I agree to receive other communications from SignPath` 是营销订阅，不是技术申请材料，不必为了申请而勾选。
3. 自行决定是否允许 SignPath 存储和处理申请所需的个人数据；不接受时不要让他人代为勾选。
4. 如出现验证码，由你本人操作。不向聊天提供验证码、账号密码或身份材料。
5. 点击提交后保留确认邮件和申请编号。不要把准备材料、推送代码或构建成功误认为签名申请已经提交或获批。

提交前另请确认 GitHub 双重验证、分支保护、项目图片授权及维护者角色。当前 `main` 在初次检查时未开启分支保护，API 未返回可确认的 MFA 状态；不能把它们写成已验证通过。
