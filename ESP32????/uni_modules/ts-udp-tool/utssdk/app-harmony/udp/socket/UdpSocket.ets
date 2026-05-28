import socket from '@ohos.net.socket';
import connection from '@ohos.net.connection'
import common from '@ohos.app.ability.common';
import { HexUtil } from '../util/HexUtil';
import { UdpSocketConfig } from './UdpSocketConfig'
import { UdpSocketCallback } from './UdpSocketCallback'
import { UdpSocketInfo } from './UdpSocketInfo'
import { UdpSocketType } from './UdpSocketType'
import { UdpSocketSendMessage } from './UdpSocketSendMessage'
import { Logger } from '../log/Logger'
import { UdpSocketReceiveMessage } from './UdpSocketReceiveMessage';
import { Constants } from '../common/Constants'

/**
 * UDP链接Socket。封装了Socket相关的操作。
 * 由于鸿蒙系统的UDP链接，是集成了服务端、客户端功能，所以本类也同步整合了服务端和客户端的功能。
 */
export class UdpSocket {
  private udpSocket: socket.UDPSocket | socket.MulticastSocket | null = null;
  private config: UdpSocketConfig | null = null;
  private callback: UdpSocketCallback | null = null;
  private running: boolean = false;
  private createTime: number = new Date().getTime()

  // 绑定的本地地址
  private bindLocalAddress: string = ''
  // 绑定的本地端口
  private bindLocalPort: number = 0

  public getConfig(): UdpSocketConfig {
    return this.config!
  }

  /**
   * 初始化UDP链接
   * @param config 配置
   * @param callback 回调
   * @returns Promise
   */
  initUdpSocket(config: UdpSocketConfig, callback: UdpSocketCallback): Promise<void> {
    return new Promise((resolve, reject) => {
      try {
        // 关闭已有socket
        if (this.udpSocket) {
          reject('udp socket has been init');
          return
        }

        // 保留引用
        this.config = config;
        this.callback = callback;

        if (config.udpSocketType === 'MULTICAST') { // 组播
          if (!config.multicastGroup) {
            reject('Multicast group address is required for MULTICAST type');
            return;
          }
          this.udpSocket = socket.constructMulticastSocketInstance();
          // 加入组播
          (this.udpSocket as socket.MulticastSocket)?.addMembership({
            address: config.multicastGroup,
            port: config.listenLocalPort,
            family: 1 // AF_INET
          }, (joinErr) => {
            if (joinErr) {
              const errorMsg = `Join multicast group failed: ${JSON.stringify(joinErr)}`;
              Logger.error(errorMsg);
              callback.onError?.(errorMsg);
              reject(errorMsg);
              return;
            } else {
              // 加入多播组成功
              (this.udpSocket as socket.MulticastSocket)?.getLocalAddress()
                .then((netAddress) => {
                  this.bindLocalAddress = netAddress.address
                  if (netAddress.port) {
                    this.bindLocalPort = netAddress.port!
                  }

                  this.running = true;
                  // 开始订阅事件
                  this.setupEventListening(resolve, reject);
                }).catch(() => {
              })

            }
          });
        } else { // 单播、广播
          this.udpSocket = socket.constructUDPSocketInstance();
          // 根据类型设置socket选项
          switch (config.udpSocketType) {
            case 'UNICAST':
              // 单播不需要特殊设置
              break
            case 'BROADCAST':
              (this.udpSocket as socket.UDPSocket)?.setExtraOptions({
                broadcast: true
              });
              break;
            default:
              break;
          }
          // 绑定本地端口
          this.udpSocket.bind({
            address: '0.0.0.0',
            port: config.listenLocalPort,
            family: 1 // AF_INET
          }, (err) => {
            if (err) {
              const errorMsg = `UdpServer bind failed: ${JSON.stringify(err)}`;
              Logger.error(errorMsg);
              callback.onError?.(errorMsg);
              reject(errorMsg);
              return;
            } else {
              // 绑定端口成功
              this.udpSocket?.getLocalAddress()
                .then((netAddress) => {
                  this.bindLocalAddress = netAddress.address
                  if (netAddress.port) {
                    this.bindLocalPort = netAddress.port!
                  }

                  this.running = true;
                  // 开始订阅事件
                  this.setupEventListening(resolve, reject);
                }).catch(() => {
              })
            }
          });
        }

      } catch (error) {
        const errorMsg = `UdpServer init failed: ${error}`;
        Logger.error(errorMsg);
        callback.onError?.(errorMsg);
        reject(errorMsg);
      }
    });
  }
  /**
   * 订阅并监听UDP事件
   */
  private setupEventListening(resolve: () => void, reject: (error: string) => void): void {
    if (!this.udpSocket || !this.callback) return;

    // 已知BUG: 这个消息回调，当使用广播客户端的时候，外部设备发送的广播消息，同一个消息这里会被回调两次。单播、组播没有这个问题，就广播有问题
    this.udpSocket.on('message', (data: socket.SocketMessageInfo) => {
      let socketInfo = new UdpSocketInfo()
      socketInfo.udpSocketType = this.config?.udpSocketType!
      socketInfo.localAddress = this.bindLocalAddress
      socketInfo.localPort = this.bindLocalPort
      socketInfo.remoteAddress = data.remoteInfo.address
      socketInfo.remotePort = data.remoteInfo.port
      socketInfo.createTime = this.createTime

      let rawData = data.message
      if (!rawData || rawData.byteLength == 0) {
        return
      }
      Logger.info(`${this.config?.udpSocketType} socket received data (hex)${HexUtil.uint8ArrayToHexStr(new Uint8Array(rawData))} from ${data.remoteInfo.address}:${data.remoteInfo.port}`);
      let message = new UdpSocketReceiveMessage()
      message.dataType = this.config?.dataType
      if (this.config?.dataType == Constants.DATA_TYPE_TEXT) {
        message.data = HexUtil.uint8ArrayToString(new Uint8Array(rawData))
      } else if (this.config?.dataType == Constants.DATA_TYPE_HEX) {
        message.data = HexUtil.uint8ArrayToHexStr(new Uint8Array(rawData))
      } else if (this.config?.dataType == Constants.DATA_TYPE_BYTE) {
        message.byteData = new Uint8Array(rawData)
      } else {
        Logger.error("not support dataType")
        return
      }
      this.callback?.onReceiveMessage?.(socketInfo, message);
    });

    this.udpSocket.on('error', (err: Error) => {
      Logger.error(`UdpServer error: ${JSON.stringify(err)}`);
      this.running = false;
      this.callback?.onError?.(err.message);
    });

    this.udpSocket.on('close', () => {
      Logger.info('UdpServer socket closed');
      this.running = false;
    });

    // 回调
    resolve()
  }

  /**
   * 发送消息
   * @param sendConfig
   * @returns
   */
  sendUdpMessage(message: UdpSocketSendMessage): Promise<void> {
    return new Promise((resolve, reject) => {
      if (!this.udpSocket || !this.running) {
        const errorMsg = `${this.config?.udpSocketType} socket is not running`;
        Logger.error(errorMsg);
        this.callback?.onError?.(errorMsg);
        reject(errorMsg);
        return;
      }

      let dataType = message.dataType
      if (dataType == null) {
        dataType = this.config?.dataType
      }
      let data: ArrayBuffer
      if (dataType == Constants.DATA_TYPE_TEXT) {
        if (!message.data) {
          reject("data string is empty");
          return
        }
        data = HexUtil.stringToUint8Array(message.data).buffer as ArrayBuffer;
      } else if (dataType == Constants.DATA_TYPE_HEX) {
        if (!message.data) {
          reject("data string is empty");
          return
        }
        data = HexUtil.hexStrToUint8Array(message.data).buffer as ArrayBuffer;
      } else if (dataType == Constants.DATA_TYPE_BYTE) {
        if (!message.byteData) {
          reject("byteData string is empty");
          return
        }
        data = new Uint8Array(message.byteData!).buffer as ArrayBuffer;
      } else {
        Logger.error("not support dataType")
        reject("not support dataType");
        return
      }
      Logger.info(`${this.config?.udpSocketType} socket send data (hex)${HexUtil.uint8ArrayToHexStr(new Uint8Array(data))} to ${message.destAddress}:${message.destPort}`);
      this.udpSocket.send({
        address: {
          address: message.destAddress,
          port: message.destPort,
          family: 1
        } as socket.NetAddress,
        data: data
      }, (err) => {
        if (err) {
          const errorMsg = `${this.config?.udpSocketType} socket send data failed: ${JSON.stringify(err)}`;
          Logger.error(errorMsg);
          this.callback?.onError?.(errorMsg);
          reject(errorMsg);
        } else {
          resolve();
        }
      });

    });
  }

  /**
   * 关闭链接
   */
  closeUdpSocket(): void {
    if (this.udpSocket) {
      try {
        if (this.config?.udpSocketType === 'MULTICAST' && this.config.multicastGroup) { // 组播
          (this.udpSocket as socket.MulticastSocket)?.dropMembership({
            address: this.config.multicastGroup
          }, (leaveErr) => {
            if (leaveErr) {
              Logger.error(`Leave multicast group failed: ${JSON.stringify(leaveErr)}`);
            }
            this.finalizeClose();
          });
        } else { // 单播、广播
          this.finalizeClose();
        }
      } catch (error) {
        Logger.error(`UdpServer close failed: ${error}`);
        this.finalizeClose();
      }
    }
  }
  /**
   * 取消事件订阅并关闭链接
   */
  private finalizeClose(): void {
    if (this.udpSocket) {
      this.udpSocket.close();
      this.udpSocket.off('message');
      this.udpSocket.off('error');
      this.udpSocket.off('close');
      this.udpSocket = null;
      this.running = false;
      this.bindLocalAddress = ''
      this.bindLocalPort = 0
      Logger.info(`close udp socket`);
    }
  }

  /**
   * 获取UDP链接信息
   */
  getSocketInfo(): UdpSocketInfo | null {
    if (!this.udpSocket || !this.config) {
      return null;
    }
    let socketInfo = new UdpSocketInfo()
    socketInfo.udpSocketType = this.config?.udpSocketType
    socketInfo.localAddress = ""
    socketInfo.localPort = this.config?.listenLocalPort
    socketInfo.remoteAddress = ""
    socketInfo.remotePort = 0
    socketInfo.createTime = this.createTime
    return socketInfo;
  }

  /**
   * UDP是否运行中
   */
  isRunning(): boolean {
    return this.running;
  }
}