# 双端发布记录

下载站 `https://austlogin.meng-xun.top/` 已同步 Windows 4.2.2、Android 1.1.2（19）、安装要求、下载体积和直接下载链接，撤下含真实示例学号的历史截图。

## 原更新入口保留

- Windows：`https://www.meng-xun.top/aust-wifi/update.json`
- Android：`https://www.meng-xun.top/aust-wifi/android/update.json`
- Windows 保留供旧客户端读取的顶层字段及 V4 RSA 签名 payload，下载文件不更换签名密钥。
- Android 保留包名 `top.mengxun.austwifi`、arm64-v8a ABI、正式签名证书，Version Code 升为 19。
- 旧站下载链接 `/downloads/AUST-WIFI-Setup.exe` 同步到最新 Windows 安装包，另提供 `/downloads/AUST-WIFI-Android.apk`。

## 部署与检查

安装包先暂存并核对哈希，再替换版本文件、更新清单和页面。服务器已在非公开目录保存旧页面、清单、下载文件及 Nginx rewrite 备份。修改仅涉及该静态站的 rewrite 缓存规则，未修改域名、证书或主配置；`nginx -t` 通过。

下载站 `release.json` 禁止直接复用缓存，JS/CSS 使用版本查询参数。桌面和手机浏览器检查覆盖版本展示、两个下载入口、移动菜单、脚本错误及横向溢出。

本地校验：`node tests/verify-published-release.cjs`。
公网完整下载校验：`node tests/verify-published-release.cjs --remote`。
公网页面校验：`node tests/check-download-site.cjs https://austlogin.meng-xun.top/`，需先在 `build/site-check` 安装 Playwright，并使用本机 Edge。

“自动更新”指旧客户端自动检查和提示更新，不包含静默安装。早期没有更新功能的版本，以及 Android 1.0.0 的 TLS 缺库情况，不能仅靠服务器变更修复，需要手动安装一次新版。
