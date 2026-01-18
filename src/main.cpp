#include <Arduino.h>
#include "Joystick.h"
#include "Ene1HandCont_IO.h"
#include "mf4015.h" // Use MF4015 /w MCP2015

//--- 周期制御 関連 ---
const unsigned long SmpInterval = 2;  //ADC,DIの取得周期[ms]
const unsigned long MainInterval = 20;  //ホストPCへの送信周期[ms]
unsigned long LastSmpTim, LastMainTim;

//Sampling Interval ADC,DIの取得周期
bool isSmpIntevalPast(){
  unsigned long var = millis();
  if(var > LastSmpTim + SmpInterval){
    LastSmpTim = LastSmpTim + SmpInterval;
    return true;
  }
  return false;
}
//メイン周期、ホストPCへの送信
bool isMainIntevalPast(){
  unsigned long var = millis();
  if(var > LastMainTim + MainInterval){
    LastMainTim = LastMainTim + MainInterval;
    return true;
  }
  return false;
}
//--- interval control ---

//Create Joystick
Joystick_ Joystick(
  JOYSTICK_DEFAULT_REPORT_ID, //hidReportId 
  JOYSTICK_TYPE_MULTI_AXIS  ,    //joystickType 
  2, 0,                  // Button Count = 2, Hat Switch Count
  false, false, false,     // X and Y, but no Z Axis
  false, false, false,   // No Rx, Ry, or Rz
  false, false,          // No rudder or throttle
  true, true, true);  // accelerator, brake, or steering

//--- --- Steering Setting --- ---
//Convert uint to int
//MF4015 出力値がuint_16bitなので、0.5オフセットして使う
const int16_t Offset_MF = 0x7FFF;    // for 16bit Encode

//16bit版、全部
//const int32_t MIN_SteeringRange_MF4015 = -32767;
//const int32_t MAX_SteeringRange_MF4015 =  32767;
//16bit @ ±180deg分のうち、±45deg分を使う
//const int32_t MIN_SteeringRange_MF4015 = -8192;    
//const int32_t MAX_SteeringRange_MF4015 =  8192;
//16bit @ ±180deg分のうち、±30deg分を使う
const int32_t MIN_SteeringRange_MF4015 = -5461;    
const int32_t MAX_SteeringRange_MF4015 =  5461;
//Convert uint16_t MF4015 encode to Steering Angle
int16_t getStAngle_MF(uint16_t InVal){
  //todo
  int32_t tmpVal = (int32_t) InVal;
  int16_t retVal = (int16_t)(tmpVal - Offset_MF);
  return (-retVal);
}

//--- --- brake Range Setting --- ---
//47kOhm プルアップ。 力～ADCが負の相関なので、関数側で反転した値
const int32_t MIN_BreakRange_Press =  100;  //1024 * 1.0/5.0  
const int32_t MAX_BreakRange_Press =  820;  //1024 * 4.0/5.0

//--- --- brake accelerator --- ---
//ホールIC仕様のサムスコン想定。0.2Vcc～0.8Vccを有効にしている
const int32_t MIN_AccelRange_thumb =  160;  //1024 * 0.9/5.0
const int32_t MAX_AccelRange_thumb =  840;  //1024 * 4.1/5.0

//ボタンNoの定義
#define nBtnUP   0    //Number of UP Button
#define nBtnDOWN 1    //Number of DDown Button
int iUpBtnStatus,iDownBtnStatus;

bool bSerialAvail;
void setup() {
  // put your setup code here, to run once:
  bSerialAvail = false;
  Serial.begin(115200);
  while(millis() < 3000){
    if(Serial) {
      bSerialAvail = true;
      break;
    }
  }
  
  //--- Setup IOs
  SetupMCP2515_MF();
  Setup_eHanConIO();
  
  Joystick.begin();
  Joystick.setSteeringRange(MIN_SteeringRange_MF4015,MAX_SteeringRange_MF4015);
  Joystick.setBrakeRange(MIN_BreakRange_Press,MAX_BreakRange_Press);
  Joystick.setAcceleratorRange(MIN_AccelRange_thumb,MAX_AccelRange_thumb);

  LastMainTim = millis();
}

void loop() {
  //Sampling Interval 
  if(isSmpIntevalPast()){ 
    // Sampling Inputs.    
    iDownBtnStatus = chkBtnUP();
    iUpBtnStatus = chkBtnDown();
    getADCAccBreak();
  }

  //Main Loop -- ホストへ送信
  if(isMainIntevalPast()){
    int iSteerVal;
    MF_ReadEncode(); //Request Angle Encoder
    AveADCAccBreak(); //Acc,Break 取得前に移動平均の算出
    int iAccelVal = getAccVal();
    int iBreakVal = getBreakVal();
    //CAN Encodeの受信
    if(chk_MF_rxBuffer()){
      iSteerVal=getStAngle_MF(getEncVal());
      if(bSerialAvail){
        Serial.println(iSteerVal);
      }
    }
    //HOSTへの送信
    Joystick.setAccelerator(iAccelVal);
    Joystick.setBrake(iBreakVal);
    Joystick.setSteering(iSteerVal);
    Joystick.setButton(nBtnDOWN , iDownBtnStatus);
    Joystick.setButton(nBtnUP   , iUpBtnStatus);
  }

}
