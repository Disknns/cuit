<template>
  <view class="page">
    <!-- 已连接：显示顶栏 + WebView -->
    <template v-if="host">
      <view class="header">
        <view class="title">ESP32 实验室</view>
        <view class="addr">
          当前设备：<text class="addr-text">{{ displayUrl }}</text>
        </view>
        <view class="actions">
          <button class="small-btn" size="mini" @click="goBack">更换设备</button>
          <button class="small-btn" size="mini" @click="reload">重新加载</button>
        </view>
      </view>
      <view class="webview-wrapper">
        <web-view :src="url" />
      </view>
    </template>

    <!-- 未连接：开屏/无 host 时显示，引导去输入 IP 或自动匹配 -->
    <view class="connect-guide" v-else>
      <view class="guide-card">
        <view class="guide-title">尚未连接设备</view>
        <view class="guide-desc">请先在首页输入设备 IP 或使用「搜索设备」自动匹配</view>
        <button class="guide-btn" type="primary" @click="goToIndex">
          去连接设备
        </button>
      </view>
    </view>
  </view>
</template>

<script>
export default {
  data() {
    return {
      host: '',
      url: ''
    }
  },
  computed: {
    displayUrl() {
      if (!this.host) return ''
      return 'http://' + this.host + '/'
    }
  },
  onLoad(options) {
    let host = ''
    if (options && options.host) {
      try {
        host = decodeURIComponent(options.host).trim()
      } catch (e) {
        host = (options.host || '').trim()
      }
    }
    if (!host) {
      try {
        const saved = uni.getStorageSync('esp32_host')
        if (saved && typeof saved === 'string') {
          host = saved.trim()
        }
      } catch (e) {
        // ignore
      }
    }
    if (host) {
      this.setHost(host)
    }
  },
  methods: {
    setHost(host) {
      this.host = host
      this.url = 'http://' + host + '/'
    },
    goToIndex() {
      uni.reLaunch({ url: '/pages/index/index' })
    },
    showNoHostDialog() {
      uni.showModal({
        title: '未配置设备地址',
        content: '请先在“设备连接”页面配置 ESP32 的 IP 或域名。',
        showCancel: false,
        success: () => {
          this.goBack(true)
        }
      })
    },
    goBack(relaunch = false) {
      if (relaunch) {
        uni.reLaunch({
          url: '/pages/index/index'
        })
      } else {
        uni.navigateBack({
          delta: 1,
          fail: () => {
            uni.reLaunch({
              url: '/pages/index/index'
            })
          }
        })
      }
    },
    reload() {
      if (!this.host) {
        this.showNoHostDialog()
        return
      }
      // 重新赋值触发 web-view 刷新
      const old = this.url
      this.url = ''
      setTimeout(() => {
        this.url = old
      }, 50)
    }
  }
}
</script>

<style scoped>
.page {
  flex: 1;
  min-height: 100vh;
  background-color: #1d2021;
  display: flex;
  flex-direction: column;
}

.header {
  padding: 20rpx 24rpx;
  background-color: #282828;
  border-bottom: 1px solid #3c3836;
}

.title {
  font-size: 32rpx;
  font-weight: 600;
  color: #ebdbb2;
}

.addr {
  margin-top: 12rpx;
  font-size: 24rpx;
  color: #a89984;
}

.addr-text {
  color: #b8bb26;
}

.addr-warn {
  color: #fb4934;
}

.actions {
  margin-top: 16rpx;
  display: flex;
  flex-direction: row;
  gap: 16rpx;
}

.small-btn {
  background-color: #3c3836;
  color: #ebdbb2;
  border-radius: 999rpx;
  padding: 0 24rpx;
}

.webview-wrapper {
  flex: 1;
  min-height: 0;
}

.connect-guide {
  flex: 1;
  min-height: 100vh;
  padding: 32rpx;
  box-sizing: border-box;
  display: flex;
  align-items: center;
  justify-content: center;
  background-color: #1d2021;
}

.guide-card {
  width: 100%;
  max-width: 560rpx;
  background-color: #282828;
  border-radius: 24rpx;
  padding: 48rpx 40rpx;
  box-sizing: border-box;
  text-align: center;
}

.guide-title {
  font-size: 36rpx;
  font-weight: 600;
  color: #ebdbb2;
}

.guide-desc {
  margin-top: 24rpx;
  font-size: 28rpx;
  color: #a89984;
  line-height: 1.5;
}

.guide-btn {
  margin-top: 48rpx;
  height: 88rpx;
  border-radius: 16rpx;
  background-color: #83a598;
  color: #1d2021;
  font-weight: 600;
  font-size: 30rpx;
}
</style>

