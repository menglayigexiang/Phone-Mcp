# Phone MCP

Phone MCP 是一个 Qt 6、C++ 和 QML 移动应用。它在前台提供 Streamable HTTP MCP 服务，将手机能力开放给 MCP 客户端。所有平台均提供 `ping`，Android 另外提供短信收发工具。

## 下载和安装

打开 GitHub 仓库的 **Actions → Build mobile apps**，选择一次成功的运行，在 **Artifacts** 下载所需产物。工作流也可以手动启动。

- Android 下载 `PhoneMcp-android-arm64-debug`，解压后将 APK 安装到 ARM64 Android 手机。
- iOS 下载 `PhoneMcp-ios-simulator-x86_64` 并解压到 `PhoneMcp.app`。使用支持 x86_64 的 iOS 模拟器。Apple Silicon Mac 需要支持 Rosetta 的模拟器运行环境。在模拟器启动后执行以下命令。

```bash
xcrun simctl install booted PhoneMcp.app
xcrun simctl launch booted com.phonemcp.app
```

## 连接与验收

在可信局域网内验收。所有 MCP 请求须带上 `Authorization: Bearer <令牌>`。HTTP 连接会以明文传输令牌和工具数据。

1. Android 真机与运行 MCP 客户端的电脑接入同一局域网。iOS 模拟器可以与 MCP 客户端运行在同一台 Mac。
2. 打开 App，点击「启动服务」。如果 iOS 提示是否允许访问局域网，选择允许。
3. 在桌面 MCP 客户端选择 Streamable HTTP，填入 App 显示的地址，例如 `http://192.168.1.20:8765/mcp`，并使用「复制令牌」配置 Authorization 请求头。如果同一台 Mac 上运行的客户端无法使用模拟器显示的地址，可试用 `http://127.0.0.1:8765/mcp`。
4. 连接后刷新工具列表，调用 `ping`，确认返回 `pong`。选择支持 MCP 初始化握手的客户端，服务支持协议版本 `2025-11-25`、`2025-06-18` 和 `2025-03-26`。
5. 将 App 切到后台，重新连接应失败。回到前台确认显示「服务已停止」。再次点击「启动服务」，重新连接并确认 `ping` 恢复。也可以点击「停止服务」验证手动停止。

分别在 Android 真机和 iOS 模拟器上执行以上步骤。若客户端在请求中附带浏览器 `Origin` 请求头，服务会返回 HTTP 403。

## Android 短信工具

在自用调试 APK 中点击「授权短信收发」。`READ_SMS` 和 `SEND_SMS` 的可用性取决于安装方式和系统授权。权限缺失时，对应工具会返回错误。

- `sms_list` 查询收件箱。可选参数为 `sender`（发件人精确匹配）、`from` 和 `to`（带时区的 ISO 8601 时间，含边界）、`limit`（1 至 100，默认 20）。结果按最新优先返回，每项包含 `sender`、`receivedAtMs`（Unix 毫秒）和 `body`。
- `sms_send` 要求 `recipient` 和 `body`。系统默认短信卡直接发送。工具等待 Android 回报，返回 `success`、`failed` 或 `timeout`。发送成功表示系统报告发送成功，超时表示结果未知。

真机验收时，先用错误令牌验证 HTTP 401，再用正确令牌调用工具列表。重置令牌后核对旧令牌被拒绝。用测试短信验证筛选，向自己控制的号码发送测试短信，并比对系统回报和接收端结果。

## Android 拍照和音频工具

首次安装的 MCP 初始密钥为 `123456`。已有安装读取此前保存的密钥，App 内的重置操作会生成随机密钥。

- `camera_capture` 接收可选的 `facing`（`back` 或 `front`，默认 `back`）。首次使用时在手机上授权。成功时，MCP 的 `content` 返回一条 `type: image`、`mimeType: image/jpeg` 的结果，`data` 为照片的 Base64。
- `audio_play` 接收 `format`（`mp3`、`wav` 或 `m4a`）和 `data`（音频文件的 Base64 原文，无 Data URL 前缀）。解码后的文件大小上限为 8 MiB。App 同时播放一条音频，音频数据仅保存在内存中。
- `audio_status` 查询状态。常见状态包括 `loading`、`playing`、`finished`、`stopped` 和 `failed`。
- `audio_stop` 停止播放。播放结束、手动停止、播放失败或 MCP 服务停止时，App 都会释放已上传的音频数据。

## 源码和构建

应用工程统一放在 `src`，包括 C++ 源码、`qml` 界面和 `ios` 打包配置。通过 Qt Creator 打开 `src/CMakeLists.txt`，选择 Qt 6.8 或更高版本的 Android 或 iOS Kit。Qt 安装需包含 Qt Quick、Qt Quick Controls 和 Qt HTTP Server。

GitHub Actions 使用 Qt 6.8.3。Android 作业生成 ARM64 调试 APK，iOS 作业生成 x86_64 模拟器 App。菜单路径、构建参数和上传路径以 `.github/workflows/mobile-build.yml` 为准。
