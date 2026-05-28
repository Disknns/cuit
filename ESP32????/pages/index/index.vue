<template>
  <view class="page">
    <view class="card">
      <view class="title">ESP32 智慧终端</view>
      <view class="subtitle">请输入设备的 IP 或域名</view>
      <input
        class="input"
        type="text"
        v-model="host"
        placeholder="例如：192.168.4.1 或 192.168.31.100"
        placeholder-class="input-placeholder"
        confirm-type="done"
        @confirm="onConnect"
      />
      <!-- #ifdef APP-PLUS -->
      <button
        class="btn btn-scan"
        type="default"
        :loading="scanning"
        :disabled="scanning"
        @click="scanDevice"
      >
        {{ scanning ? '搜索中...' : '搜索设备' }}
      </button>
      <!-- #endif -->
      <button class="btn" type="primary" @click="onConnect">
        连接设备
      </button>
      <view class="tip">
        确保手机和 ESP32 在同一局域网内，
        浏览器访问同样地址可以打开 Web 仪表盘。
      </view>
    </view>
  </view>
</template>

<script>
// #ifdef APP-PLUS
import { UtsUdpClient } from '@/uni_modules/ts-udp-tool'
// #endif

export default {
  data() {
    return {
      host: '',
      scanning: false,
      udpSocket: null,
      scanTimeoutId: null
    }
  },
  onLoad() {
    try {
      const saved = uni.getStorageSync('esp32_host')
      if (saved) {
        this.host = saved
      }
    } catch (e) {
      // ignore
    }
  },
  methods: {
    scanDevice() {
      if (this.scanning) return
      // #ifdef APP-PLUS
      this.scanning = true
      uni.showLoading({
        title: '搜索设备中...',
        mask: true
      })
      const udpClient = new UtsUdpClient()
      this.udpSocket = udpClient
      const self = this
      const cleanup = () => {
        if (self.scanTimeoutId) {
          clearTimeout(self.scanTimeoutId)
          self.scanTimeoutId = null
        }
        if (self.udpSocket && typeof self.udpSocket.closeUdpSocket === 'function') {
          try {
            self.udpSocket.closeUdpSocket()
          } catch (e) {}
        }
        self.udpSocket = null
        self.scanning = false
        uni.hideLoading()
      }
      udpClient.initUdpSocket(
        {
          broadcastType: 'broadcast',
          dataType: 'text',
          destAddress: '255.255.255.255',
          destPort: 3333
        },
        {
          onReceivedData(session, message) {
            const ip = (session && session.remoteAddress) || ''
            if (!ip) return
            self.host = ip
            try {
              uni.setStorageSync('esp32_host', ip)
            } catch (e) {}
            cleanup()
            uni.showToast({ title: '已发现设备 ' + ip, icon: 'none' })
            uni.navigateTo({
              url: '/pages/console/console?host=' + encodeURIComponent(ip)
            })
          },
          onErrorStr(errorMsg) {
            cleanup()
            uni.showToast({ title: 'UDP 搜索失败', icon: 'none' })
          }
        },
        (errMsg) => {
          if (errMsg && errMsg.code === 0) {
            udpClient.sendUdpMessage(
              { dataType: 'text', data: 'WHO_IS_ESP32?' },
              () => {}
            )
            self.scanTimeoutId = setTimeout(() => {
              const stillScanning = self.scanning
              cleanup()
              if (stillScanning) {
                uni.showToast({ title: '未发现设备', icon: 'none' })
              }
            }, 5000)
          } else {
            cleanup()
            uni.showToast({
              title: (errMsg && errMsg.msg) || 'UDP 初始化失败',
              icon: 'none'
            })
          }
        }
      )
      // #endif
      // #ifndef APP-PLUS
      uni.showToast({ title: '搜索设备仅支持 App 端', icon: 'none' })
      // #endif
    },
    onConnect() {
      const host = (this.host || '').trim()
      if (!host) {
        uni.showToast({
          title: '请输入设备 IP 或域名',
          icon: 'none'
        })
        return
      }

      try {
        uni.setStorageSync('esp32_host', host)
      } catch (e) {
        // ignore
      }

      uni.navigateTo({
        url: '/pages/console/console?host=' + encodeURIComponent(host)
      })
    }
  }
}
</script>

<style scoped>
.page {
  flex: 1;
  min-height: 100vh;
  background-color: #1d2021;
  padding: 32rpx;
  box-sizing: border-box;
  display: flex;
  align-items: center;
  justify-content: center;
}

.card {
  width: 100%;
  max-width: 640rpx;
  background-color: #282828;
  border-radius: 24rpx;
  padding: 40rpx 32rpx 48rpx;
  box-sizing: border-box;
  box-shadow: 0 12rpx 40rpx rgba(0, 0, 0, 0.5);
}

.title {
  font-size: 40rpx;
  font-weight: 600;
  color: #ebdbb2;
  text-align: center;
}

.subtitle {
  margin-top: 16rpx;
  font-size: 26rpx;
  color: #a89984;
  text-align: center;
}

.input {
  margin-top: 40rpx;
  height: 80rpx;
  padding: 0 24rpx;
  border-radius: 16rpx;
  background-color: #1d2021;
  color: #ebdbb2;
  font-size: 28rpx;
  border: 1px solid #3c3836;
}

.input-placeholder {
  color: #665c54;
}

.btn {
  margin-top: 32rpx;
  height: 80rpx;
  border-radius: 16rpx;
  background-color: #83a598;
  color: #1d2021;
  font-weight: 600;
  font-size: 30rpx;
}

.btn-scan {
  background-color: #3c3836;
  color: #ebdbb2;
}

.tip {
  margin-top: 32rpx;
  font-size: 24rpx;
  color: #a89984;
  line-height: 1.6;
}
</style>
