# ESP32 智慧终端（uni-app 封装）

基于 ESP32 设备端的 `web_server.c` 所提供的 Web 仪表盘，将网页通过 uni-app 封装成 Android App，在 App 内通过 WebView 打开 `http://<ESP32_IP>/`。

## 目录结构

- `pages.json`：uni-app 页面路由配置
- `manifest.json`：应用基础配置（名称、版本、Android 网络权限等）
- `pages/index/index.vue`：设备 IP / 域名配置页
- `pages/console/console.vue`：内嵌 WebView 的控制台页面，加载 ESP32 提供的网页

## 使用步骤（在 HBuilderX / uni-app 项目中）

1. 在 HBuilderX 中打开本目录作为 uni-app 项目（或将这些文件合并到你现有的 uni-app 项目里）。
2. 确认 `pages.json` 中已包含：
   - `pages/index/index`
   - `pages/console/console`
3. 使用 HBuilderX 运行到手机或打包 Android APK。
4. 手机与 ESP32 处于同一局域网：
   - 在首页输入 `ESP32` 的 IP（浏览器访问 `http://<IP>/` 能打开同样网页的地址）。
   - 点击“连接设备”，会跳转到控制台页，通过 WebView 打开 `http://<IP>/`。

## 说明

- 设备端不需要修改现有 `web_server.c`，继续提供：
  - `GET /`：合并页（仪表盘 + WebSocket 手柄 + 留言板）
  - `GET /api/status`
  - `POST /api/pager`
  - `GET /ws`
- App 内的 WebView 会直接复用这些接口，实现和浏览器中一致的体验。

