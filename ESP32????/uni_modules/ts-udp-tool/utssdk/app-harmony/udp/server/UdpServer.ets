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
 * UDP服务器
 */
export class UdpServer {
  private udpSocket: UdpSocket = new UdpSocket()
  /**
   * 初始化UDP链接
   * @param config 配置
   * @param callback 回调
   * @returns Promise
   */
  initUdpSocket(config: UdpSocketConfig, callback: UdpSocketCallback, resultCallback: (code: number, msg: string) => void): void {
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
    if (this.udpSocket.getConfig().udpSocketType == "MULTICAST") {
      message.destAddress = this.udpSocket.getConfig().multicastGroup!
    }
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