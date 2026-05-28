import { PluginSetting } from '../common/PluginSetting'
import { LoggerConstants } from './LoggerConstants'

class LoggerInternal {
  TAG = "UDP_TOOL_PLUGIN"

  info(text?: string) {
    if (PluginSetting.logLevelString.toUpperCase() === LoggerConstants.LOG_LEVEL_DEBUG.toUpperCase()) {
      console.log(`[${this.TAG}] ${text}`)
    }
  }

  error(text?: string) {
    if (PluginSetting.logLevelString.toUpperCase() === LoggerConstants.LOG_LEVEL_DEBUG.toUpperCase()) {
      console.log(`[${this.TAG}] ${text}`)
    }
  }
}

export const Logger = new LoggerInternal()