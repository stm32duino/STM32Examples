/*
  Input capture
  This example shows how to configure HardwareTimer in inputcapture to measure external signal frequency.
  Each time a rising edge is detected on the input pin, hardware will save counter value into CaptureCompare register.
  External signal (signal generator for example) should be connected to `D2`.
  Measured frequency is displayed on Serial Monitor.
*/

/*
  Note: Please verify that 'pin' used for PWM has HardwareTimer capability for your board
  This is specially true for F1 serie (BluePill, ...)
*/

#if !defined(STM32_CORE_VERSION) || (STM32_CORE_VERSION  < 0x01090000)
#error "Due to API change, this sketch is compatible with STM32_CORE_VERSION  >= 0x01090000"
#endif

#define pin  D2

uint32_t channel;
volatile uint32_t FrequencyMeasured, LastCapture = 0, CurrentCapture;
uint32_t input_freq = 0;
uint64_t capturePeriod;
volatile uint32_t rolloverCompareCount = 0;
HardwareTimer *MyTim;

void InputCapture_IT_callback(void)
{
  CurrentCapture = MyTim->getCaptureCompare(channel);
  const uint64_t ticks = CurrentCapture > LastCapture ?
                         uint64_t(CurrentCapture) - LastCapture :
                         capturePeriod + CurrentCapture - LastCapture;
  FrequencyMeasured = input_freq / ticks;
  LastCapture = CurrentCapture;
  rolloverCompareCount = 0;
}

/* In case of timer rollover, frequency is to low to be measured set value to 0
   To reduce minimum frequency, it is possible to increase prescaler. But this is at a cost of precision. */
void Rollover_IT_callback(void)
{
  rolloverCompareCount++;

  if (rolloverCompareCount > 1)
  {
    FrequencyMeasured = 0;
  }

}

void setup()
{
  Serial.begin(115200);

  // Automatically retrieve TIM instance and channel associated to pin
  // This is used to be compatible with all STM32 series automatically.
  TIM_TypeDef *Instance = (TIM_TypeDef *)pinmap_peripheral(digitalPinToPinName(pin), PinMap_PWM);
  channel = STM_PIN_CHANNEL(pinmap_function(digitalPinToPinName(pin), PinMap_PWM));

  // Instantiate HardwareTimer object. Thanks to 'new' instantiation, HardwareTimer is not destructed when setup() function is finished.
  MyTim = new HardwareTimer(Instance);

  // Configure rising edge detection to measure frequency
  MyTim->setMode(channel, TIMER_INPUT_CAPTURE_RISING, pin);

  // At prescale factor 1, the minimum measurable frequency is the timer
  // clock divided by its full period. A larger prescale factor lowers that
  // frequency at the cost of precision.
  // The maximum frequency depends on processing of the interruption and thus depend on board used
  // Example on Nucleo_L476RG with systemClock at 80MHz the interruption processing is around 4,5 microseconds and thus Max frequency is around 220kHz
  uint32_t PrescalerFactor = 1;
  MyTim->setPrescaleFactor(PrescalerFactor);
  uint64_t maxPeriod = 0x10000;
#if defined(IS_TIM_32B_COUNTER_INSTANCE)
  if (sizeof(MyTim->getOverflow()) == sizeof(uint64_t) && IS_TIM_32B_COUNTER_INSTANCE(Instance)) {
    maxPeriod = uint64_t{1} << 32;
  }
#endif
  MyTim->setOverflow(maxPeriod);
  capturePeriod = MyTim->getOverflow();
  MyTim->attachInterrupt(channel, InputCapture_IT_callback);
  MyTim->attachInterrupt(Rollover_IT_callback);
  MyTim->resume();

  // Compute this scale factor only once
  input_freq = MyTim->getTimerClkFreq() / MyTim->getPrescaleFactor();
}


void loop()
{
  /* Print frequency measured on Serial monitor every seconds */
  Serial.println((String)"Frequency = " + FrequencyMeasured);
  delay(1000);
}