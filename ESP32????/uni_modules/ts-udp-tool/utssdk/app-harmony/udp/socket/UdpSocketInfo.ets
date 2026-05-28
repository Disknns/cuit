import { UdpSocketType } from './UdpSocketType'

export class UdpSocketInfo {
  /**
   * UDP类型
   */
  public udpSocketType: UdpSocketType = "UNICAST"
  // 本地P地址
  public localAddress?: string | null = null
  // 本地端口
  public localPort?: number = 0
  // 远程IP地址
  public remoteAddress?: string | null = null
  // 远程端口
  public remotePort?: number = 0
  // 链接创建时间
  public createTime: number = 0

  public toString(): string {
    return `{udpSocketType=${this.udpSocketType}, localAddress=${this.localAddress}, localPort=${this.localPort},
     remoteAddress=${this.remoteAddress}, remotePort=${this.remotePort}, createTime=${this.createTime},}`;
  }
}