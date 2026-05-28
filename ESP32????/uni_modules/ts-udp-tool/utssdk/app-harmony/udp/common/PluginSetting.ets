import { LoggerConstants } from '../log/LoggerConstants'

class PluginSettingInternal {
  logLevelString: string = LoggerConstants.LOG_LEVEL_OFF

  setLogLevel(level: string): void {
    if (level == "") {
      return
    }
    this.logLevelString = level
  }
}

export const PluginSetting = new PluginSettingInternal()