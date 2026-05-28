import socket from '@ohos.net.socket';
import common from '@ohos.app.ability.common';
import { HexUtil } from '../util/HexUtil';
import { UdpSocketConfig } from '../socket/UdpSocketConfig'
import { UdpSocketCallback } from '../socket/UdpSocketCallback'
import { UdpSocketInfo } from '../socket/UdpSocketInfo'
import { UdpSocketType } from '../socket/UdpSocketType'
import { UdpSocketSendMessage } from '../socket/UdpSocketSendMessage'
import { Logger } from '../log/Logger'
import { UdpSocketReceiveMessage } from '../socket/UdpSocketReceiveMessage';
import { Constants } from '../common/Constants'
import { UdpSocket } from '../socket/UdpSocket';

/**
 * UDP客户端
 */
export class UdpClient {
  private udpSocket: UdpSocket = new UdpSocket()
  /**
   * 初始化UDP链接
   * @param config 配置
   * @param callback 回调
   * @returns Promise
   */
  initUdpSocket(config: UdpSocketConfig, callback: UdpSocketCallback, resultCallback: (code: number, msg: string) => void): void {
    // 本地绑定的端口必须为0，代表由系统随机分配可用端口
    // 2026-01-31: 去掉这个约束，需要支持UDP客户端同端口收发的场景
    // config.listenLocalPort = 0
    if (config.udpSocketType.toUpperCase() == "MULTICAST") {
      config.multicastGroup = config.destAddress
    }
    this.udpSocket.initUdpSocket(config, callback)
      .then(() => {
        resultCallback(Constants.RESULT_CODE_SUCCESS, "success")
      })
      .catch((error: string) => {
        resultCallback(Constants.RESULT_CODE_FAIL, error)
      })
  }

  /**
   * 发送消息
   * @param sendConfig
   * @returns
   */
  sendUdpMessage(message: UdpSocketSendMessage, resultCallback: (code: number, msg: string) => void): void {
    // 如果是作为客户端
    // 这个地址则是在创建Socket的时候就传递过来了
    message.destAddress = this.udpSocket?.getConfig()?.destAddress!
    message.destPort = this.udpSocket?.getConfig()?.destPort!
    this.udpSocket.sendUdpMessage(message)
      .then(() => {
        resultCallback(Constants.RESULT_CODE_SUCCESS, "success")
      })
      .catch((error: string) => {
        resultCallback(Constants.RESULT_CODE_FAIL, error)
      })
  }

  /**
   * 关闭链接
   */
  closeUdpSocket(): void {
    this.udpSocket.closeUdpSocket()
  }

  /**
   * 获取UDP链接信息
   */
  getSocketInfo(): UdpSocketInfo | null {
    return this.udpSocket.getSocketInfo()
  }

  /**
   * UDP是否运行中
   */
  isRunning(): boolean {
    return this.udpSocket.isRunning()
  }
}