
export class  UdpSocketSendMessage {
  /**
   * 数据格式。hex-HEX字符串，text-明文字符串，byte-byte数组
   */
  public dataType?: string
  /**
   * 消息内容字符串，dataType为text、hex的时候有用
   */
  public data?: string
  /**
   * 消息字节数组，只有dataType为byte的时候才有用
   */
  public byteData?: Uint8Array
  /**
   * 目标地址。
   * 如果是单播，则指定为目标IP地址。必填。
   * 如果是广播，则指定广播的网络地址，例如：192.168.50.255代表192.168.50.x子网的广播。"255.255.255.255"代表全网广播
   * 如果是组播，则忽略本参数，默认使用创建UDP的时候设置的
   */
  public destAddress: string = ""
  /**
   * 目标端口。
   * 如果是单播，则指定为目标端口
   * 如果是广播，则指定广播的端口
   * 如果是组播，则指定组播的端口
   */
  public destPort: number = 0

  public toString(): string {
    return `{dataType=${this.dataType}, data=${this.data}, byteData=${this.byteData}, destAddress=${this.destAddress}, destPort=${this.destPort}}`;
  }
}