import { UdpSocketType } from './UdpSocketType'
import { Constants } from '../common/Constants'

export class UdpSocketConfig {
  /**
   * 绑定的本地端口
   * 默认为0，代表系统会随机使用一个可用的端口
   */
  public listenLocalPort: number = 0
  /**
   * 数据格式。hex-HEX字符串，text-明文字符串，byte-byte数组
   * 默认为：text
   */
  public dataType: string = Constants.DATA_TYPE_TEXT
  /**
   * 广播类型
   * UNICAST-单播
   * MULTICAST-组播
   * BROADCAST-广播
   */
  public udpSocketType: UdpSocketType = 'UNICAST'
  /**
   * 组播地址(仅组播类型需要)
   */
  public multicastGroup?: string | null = null // 仅组播需要
  /**
   * 目标地址
   * 作为发送端（客户端）的时候使用
   */
  public destAddress?: string | null = null
  /**
   * 目标端口
   * 作为发送端（客户端）的时候使用
   */
  public destPort?: number | null = null
}