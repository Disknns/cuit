
export class UdpSocketReceiveMessage {
  // 数据类型
  public dataType?: string
  // 消息内容字符串，dataType为text、hex的时候有用
  public data?: string
  // 消息字节数组，只有dataType为byte的时候才有用
  public byteData?: Uint8Array

  public toString(): string {
    return `{dataType=${this.dataType}, data=${this.data}, byteData=${this.byteData}}`;
  }
}