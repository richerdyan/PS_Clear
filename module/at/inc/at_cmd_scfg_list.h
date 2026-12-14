/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
AT_CMD_SCFG_DEF(networkSize,1)
//AT+SCFG="nodeID"
AT_CMD_SCFG_DEF(nodeID,1)
//AT+SCFG="networkID"
AT_CMD_SCFG_DEF(networkID,1)
//AT+SCFG="gapType"
AT_CMD_SCFG_DEF(gapType,1)
//AT+SCFG="bandWidth"
AT_CMD_SCFG_DEF(bandwidth,1)
//AT+SCFG="macAddr"
AT_CMD_SCFG_DEF(macAddr,1)
//AT+SCFG="rfPowerAtten"
AT_CMD_SCFG_DEF(rfPowerAtten,1)
//AT+SCFG="rfFreq"
AT_CMD_SCFG_DEF(rfFreq,1)
//AT+SCFG="antenna"
AT_CMD_SCFG_DEF(antenna,2)
//AT+SCFG="mcs"
AT_CMD_SCFG_DEF(mcs,1)
//AT+SCFG="tm"
AT_CMD_SCFG_DEF(tm,1)
//AT+SCFG="agcRefLevel"
AT_CMD_SCFG_DEF(agcRefLevel,1)
//AT+SCFG="psLogLevel"
AT_CMD_SCFG_DEF(psLogLevel,1)
//AT+SCFG="dspLogFile"
AT_CMD_SCFG_DEF(dspLogLevel,1)
//AT+SCFG="dspPrivateCfg"
AT_CMD_SCFG_DEF(dspPrivateCfg,1)
//AT+SCFG="rbResourceCfg"
AT_CMD_SCFG_DEF(rbResourceCfg,1)
//AT+SCFG="harqCfg"
AT_CMD_SCFG_DEF(harqCfg,1)
//AT+SCFG="cipherMode"
AT_CMD_SCFG_DEF(cipherMode,1)
//AT+SCFG="nodeBasicCfgSave"
AT_CMD_SCFG_DEF(nodeBasicCfgSave,1)
//AT+SCFG="whiteBoxFlag"
#ifndef WIN32
AT_CMD_SCFG_DEF(whiteBoxFlag,1)
#endif
//AT+SCFG="rfPlatform"
#ifndef WIN32
AT_CMD_SCFG_DEF(rfPlatform,1)
AT_CMD_SCFG_DEF(tmMode,1)
#endif
#if defined(WDT_ENABLE_SYS) || defined(WDT_ENABLE_RTL)
AT_CMD_SCFG_DEF(wdtType,1)
#endif

