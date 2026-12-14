/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
AT_CMD_DEF(E,1)
AT_CMD_DEF(CGMI,1)
AT_CMD_DEF(CGSN,1)
//AT+interLayerMsg,  corresponding to DEMA-TST-1/DEMA-TST-2
AT_CMD_DEF(interLayerMsg,1)
//AT+appL1cStartRequest, AT trigger APP send APP_L1C_START_REQUEST message
AT_CMD_DEF(appL1cStartRequest,1)
//AT+appNwNodeParamConfig, AT trigger APP send APP_NW_NODE_PARAM_CONFIG message
AT_CMD_DEF(appNwNodeParamConfig,1)
//AT+appTxNewDataTxRequest, AT trigger APP send APP_TX_NEW_DATA_TX_REQUEST message
AT_CMD_DEF(appTxNewDataTxRequest,1)
//AT+startSduRevStatistics, AT trigger rx to start sdu receiving statistic
AT_CMD_DEF(startSduRecvStatistics,1)
//AT+throughputMode, AT trigger node to open or close throughtput measurement mode
AT_CMD_DEF(throughputMode,1)
//AT+SCFG,AT SCFG control command
AT_CMD_DEF(SCFG,1)
//AT+startChanQualityStatistics, AT trigger rx to start channel quality statistic
AT_CMD_DEF(startChanQualityStatistics,1)
//AT+startPduRecvStatistics, AT trigger rx to start pdu receiving statistic
AT_CMD_DEF(startPduRcvStatistics,1)
//AT+fixMcsSet, AT trigger L1c to set fix mcs
AT_CMD_DEF(fixMcsSet,1)
AT_CMD_DEF(AFC,1)
AT_CMD_DEF(RST,1)
AT_CMD_DEF(DUMPE,1)
//AT_CMD_DEF(dsptracelost,1)
#ifndef ZYNQ7035
AT_CMD_DEF(traceport,1)
#endif
AT_CMD_DEF(logpendctrl,1)
AT_CMD_DEF(exportSdLog,1)
//AT+antiIntfChan, AT trigger to set anti interference channel parameters
AT_CMD_DEF(antiIntfChan,1)
//AT+intfDecPeriod,AT trigger to set parameters of interference decision  period
AT_CMD_DEF(intfDecPeriod,1)
//AT+intfDecNetwork,AT trigger to set parameters of anti-interference network
AT_CMD_DEF(intfDecNetwork,1)
//AT+getBoardBasicInfo=1234
AT_CMD_DEF(getBoardBasicInfo,1)
//AT+devConfig="hwVer","012344555"
//AT+devConfig="freqScope",1400,1700
//AT+devConfig="maxPower",26
//AT+devConfig="maxTput",100,100
//AT+devConfig="interfaceType",2
//AT+devConfig="lockFreq",0,1600
//AT+devConfig="fixTxPower",0,27
//AT+devConfig="fixMcs",1,19
//AT+devConfig="bw",3
//AT+devConfig="anteBitMap",14,12
//AT+devConfig="tddRatio",3
//AT+devConfig="freq",13000
//AT+devConfig="gapType",6
AT_CMD_DEF(devConfig,1)
AT_CMD_DEF(sbus,1)
AT_CMD_DEF(caliConfig,1)
AT_CMD_DEF(serialBusConfig,1)




