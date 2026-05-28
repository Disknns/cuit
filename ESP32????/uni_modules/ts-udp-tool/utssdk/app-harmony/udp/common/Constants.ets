
class ConstantsInternal {
  //字符串编码
  CHARSETS_UTF_8: string = "UTF-8"

  // 响应码
  RESULT_CODE_SUCCESS: number = 0 // 成功
  RESULT_CODE_FAIL: number = 9999 // 失败
  RESULT_CODE_BIND_ADDRESS_ERROR: number = 1000 // TCP服务绑定端口失败

  // 数据类型
  DATA_TYPE_HEX: string = "hex" // HEX十六进制字符串
  DATA_TYPE_TEXT: string = "text" // 明文字符串
  DATA_TYPE_BYTE: string = "byte" // 字节数组二进制流
}

export const Constants = new ConstantsInternal()