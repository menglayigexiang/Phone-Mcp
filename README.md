# Phone MCP

Phone MCP 是一个 Qt 6、C++ 和 QML 移动应用，通过 Streamable HTTP MCP 将手机能力开放给可信局域网中的客户端。Android 窗口隐藏或移出最近任务后，由系统前台服务继续提供连接。所有平台均提供 `ping`，Android 另外提供短信收发等工具。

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
2. 打开 App。Android 自动启动 MCP 服务；iOS 点击「启动服务」，并在系统提示时允许访问局域网。
3. 在服务页保存手机名称（如「手机A」和「手机B」）。在电脑端为每台手机分别配置 Streamable HTTP：填写该机地址和与手机端相同的令牌，也可以复制 CC Switch 配置后在电脑端填写令牌。导出的配置使用不同的稳定连接键，不包含手机令牌。如果客户端不显示 MCP 握手提供的名称，在客户端为连接设置同名别名。
4. 连接后刷新工具列表并调用 `ping`，确认返回 `pong`。用缺失或错误令牌发起请求，应收到 HTTP 401。改令牌后旧值应立即失效；重置将恢复 `123456`。连接使用 MCP 协议版本 `2025-11-25`、`2025-06-18` 或 `2025-03-26`。
5. 在 Android 上分别按返回、锁屏、从最近任务划掉卡片，再从另一台设备调用 `ping`，确认端口继续响应。点「停止服务」或在系统设置强行停止后，应无法连接。手动停止后切到后台再切回，不应自行启动；强行停止后重新打开应用会自动启动。iOS 不提供后台监听。
6. 分别连接「手机A」和「手机B」，刷新工具列表并检查每个工具描述中的设备名。请求「让手机A拍照」时，客户端应只调用 A 对应的连接；A 离线或鉴权失败时不能改用 B。

若客户端在请求中附带浏览器 `Origin` 请求头，服务会返回 HTTP 403。Android 前台服务不保证在断网、系统停止应用或厂商省电策略下仍能访问。相机需要打开手机上的应用窗口；这不影响 MCP 连接在后台响应。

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

## Android Agent 工具

在「App 授权」中授予所需系统权限，后续调用复用已授予的权限。定位、录制和传感器采样受 Android 前后台状态和厂商省电策略影响。

| 工具 | 参数和返回 |
|---|---|
| `flashlight_get`、`flashlight_set` | 查询状态，或通过 `enabled` 开关手电筒。 |
| `audio_speak` | 输入 `text` 和可选的 BCP 47 `language` 标签。返回语音引擎接受的播报 ID。 |
| `audio_record_start`、`audio_record_stop` | 开始返回 `session_id`。可选最大时长为 1 至 120 秒，默认 30 秒。停止时传入会话 ID，取回 M4A。 |
| `camera_record_start`、`camera_record_stop` | 开始返回 `session_id`。可选 `facing`、`audio` 和 `max_duration_seconds`，默认后置、无声、15 秒，最大 30 秒。停止时传入会话 ID，取回 MP4。 |
| `location_get` | 请求一次新定位，返回经纬度、精度和采样时间。 |
| `phone_numbers_get`、`sim_list` | 查询启用的 SIM／eSIM。系统读不到号码时返回 `number: null`。SIM 清单还包含默认通话、短信和数据订阅。 |
| `sensors_list` | 枚举 Android 向应用开放的传感器和 ID。服务重启后重新获取 ID。 |
| `sensors_sample` | 输入 `sensor_ids`、`duration_ms` 和可选 `interval_ms`。返回每路状态、单位和以设备启动时间为基准的纳秒时间戳。 |
| `sensors_wait_event`、`device_orientation_get` | 按 `sensor_id` 和 `timeout_ms` 等待一次事件，或查询相对磁北的朝向、俯仰和横滚角。 |

录音录像达到最大时长后自动结束。用同一会话 ID 可取回最近一次对应类型的结果，文件保留最多两分钟，上限为 8 MiB。MCP 以嵌入资源返回 Base64 文件，交互历史记录文件摘要。

### 执行状态与设备能力

- `audio_record_status` 和 `camera_record_status` 接收开始录制返回的 `session_id`。状态有 `recording`、`ready`、`failed`、`expired` 和 `unknown`。`ready` 时用对应的 `*_record_stop` 取回文件。
- `audio_speak_status` 接收 `audio_speak` 返回的 `utterance_id`。状态由 Android 语音引擎回调更新，包括 `queued`、`playing`、`completed`、`failed` 和 `cancelled`。服务重启后，先前的会话或播报 ID 可能返回 `unknown`。
- `device_capabilities` 无需参数，返回硬件清单以及所有注册工具的状态。每项包含是否出现在 `tools/list`、是否要求打开应用窗口，以及不可用时的原因与恢复动作。状态反映查询时的系统条件，实际调用仍可能受硬件占用或系统后台规则影响。

## 源码和构建

应用工程统一放在 `src`，包括 C++ 源码、`qml` 界面和 `ios` 打包配置。通过 Qt Creator 打开 `src/CMakeLists.txt`，选择 Qt 6.8 或更高版本的 Android 或 iOS Kit。Qt 安装需包含 Qt Quick、Qt Quick Controls 和 Qt HTTP Server。

GitHub Actions 使用 Qt 6.8.3。Android 作业生成 ARM64 调试 APK，iOS 作业生成 x86_64 模拟器 App。菜单路径、构建参数和上传路径以 `.github/workflows/mobile-build.yml` 为准。
