import { UdpSocketInfo } from './UdpSocketInfo'
import { UdpSocketReceiveMessage } from './UdpSocketReceiveMessage'

export interface UdpSocketCallback {
  onReceiveMessage?: (socketInfo: UdpSocketInfo, data: UdpSocketReceiveMessage) => void;
  onError?: (error: string) => void;
}