// BeltFlo scale handling.
//
// This replaces YieldFlo's ADS1115 moisture code but keeps the filename so the
// existing Arduino / Visual Micro project structure needs as little churn as
// possible. The Load Cell 2 Click uses an NAU7802 at I2C address 0x2A.

void ResetScaleFilter()
{
    ScaleFilterSum = 0;
    ScaleFilterIndex = 0;
    ScaleFilterCount = 0;
    for (uint8_t i = 0; i < ScaleFilterSize; i++) ScaleFilter[i] = 0;
    HaveIntegrationWeight = false;
}

// Rev A external AVDD only. Do not use begin(Wire, true) or setLDO()
// on this board. PU_CTRL bit 7 must remain zero on every write.
// This development branch is NOT for the original internally powered Click.
static bool RevAWriteReg(uint8_t reg, uint8_t value)
{
    if (reg == 0x00 && (value & 0x80)) return false;
    Wire.beginTransmission(0x2A);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

static bool RevAReadReg(uint8_t reg, uint8_t &value)
{
    Wire.beginTransmission(0x2A);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((uint8_t)0x2A, (uint8_t)1) != 1) return false;
    int b = Wire.read();
    if (b < 0) return false;
    value = (uint8_t)b;
    return true;
}

static bool RevAWaitBits(uint8_t reg, uint8_t mask, uint8_t expected, uint32_t timeoutMs)
{
    uint32_t start = millis();
    do {
        uint8_t value;
        if (!RevAReadReg(reg, value)) return false;
        if ((value & mask) == expected) return true;
        delay(1);
    } while (millis() - start < timeoutMs);
    return false;
}

static bool StartExternalScale()
{
    // Attach the SparkFun object to Wire without enabling its LDO.
    if (!BeltScale.begin(Wire, false)) return false;
    // Nuvoton rev 2.7 section 8.1: reset, digital power, wait ready,
    // program registers, enter standby, resume analog and digital power.
    if (!RevAWriteReg(0x00, 0x01)) return false;
    delay(1);
    if (!RevAWriteReg(0x00, 0x02)) return false;
    if (!RevAWaitBits(0x00, 0x08, 0x08, 100)) return false;
    if (!RevAWriteReg(0x01, 0x06)) return false; // gain 64; LDO disabled
    if (!RevAWriteReg(0x02, 0x30)) return false; // channel 1, 80 SPS
    if (!RevAWriteReg(0x15, 0x30)) return false; // datasheet startup
    // No channel-2 PGA capacitor in this first prototype; leave CAP_EN off.
    if (!RevAWriteReg(0x00, 0x00)) return false;
    delay(1);
    if (!RevAWriteReg(0x00, 0x06)) return false;
    if (!RevAWaitBits(0x00, 0x08, 0x08, 100)) return false;
    delay(200);
    // Flush the initial conversions, then internal offset calibration.
    for (uint8_t i = 0; i < 4; ++i) {
        if (!RevAWaitBits(0x00, 0x20, 0x20, 150)) return false;
        (void)BeltScale.getReading();
    }
    if (!RevAWriteReg(0x02, 0x34)) return false;
    if (!RevAWaitBits(0x02, 0x04, 0x00, 1500)) return false;
    uint8_t pu, ctrl1, ctrl2;
    return RevAReadReg(0x00, pu) && (pu & 0x86) == 0x06
        && RevAReadReg(0x01, ctrl1) && (ctrl1 & 0x07) == 0x06
        && RevAReadReg(0x02, ctrl2) && (ctrl2 & 0xFC) == 0x30;
}

bool StartScaleHardware(bool announce)
{
    if (announce) Serial.print("Starting NAU7802 scale ... ");

    bool ok = StartExternalScale();
    ScaleFound = ok;
    ScaleOK = false;
    LastScaleReconnectMs = millis();

    if (ok)
    {
        ResetScaleFilter();
        LastScaleReadMs = 0;
        if (announce) Serial.println("OK (external AVDD, 80 SPS, gain 64).");
    }
    else
    {
        if (announce) Serial.println("external AVDD initialization failed at I2C 0x2A.");
    }
    return ok;
}

void ReadScale()
{
    static uint32_t lastPollMs = 0;
    uint32_t now = millis();

    // If the scale is missing, probe at a slow rate so WiFi/portal operation is
    // still smooth. begin() only does the expensive calibration after the chip
    // has acknowledged on I2C.
    if (!ScaleFound)
    {
        ScaleOK = false;
        DiscardPendingBeltTravel();
        if (now - LastScaleReconnectMs >= ScaleReconnectMs)
        {
            LastScaleReconnectMs = now;
            if (BeltScale.isConnected())
            {
                Serial.println("NAU7802 detected again; reinitializing.");
                StartScaleHardware(false);
            }
        }
        return;
    }

    // 5 ms polling is fast enough to catch the NAU7802's 80 SPS data-ready bit
    // without hammering I2C on every pass through loop().
    if (now - lastPollMs < 5) return;
    lastPollMs = now;

    if (BeltScale.available())
    {
        int32_t raw = BeltScale.getReading();
        LastScaleReadMs = now;

        if (ScaleFilterCount < ScaleFilterSize)
        {
            ScaleFilter[ScaleFilterIndex] = raw;
            ScaleFilterSum += raw;
            ScaleFilterCount++;
            ScaleFilterIndex = (ScaleFilterIndex + 1) % ScaleFilterSize;
        }
        else
        {
            ScaleFilterSum -= ScaleFilter[ScaleFilterIndex];
            ScaleFilter[ScaleFilterIndex] = raw;
            ScaleFilterSum += raw;
            ScaleFilterIndex = (ScaleFilterIndex + 1) % ScaleFilterSize;
        }

        if (ScaleFilterCount > 0)
            ScaleRaw = (int32_t)(ScaleFilterSum / ScaleFilterCount);
        else
            ScaleRaw = raw;

        ScaleOverload = (llabs((long long)ScaleRaw) >= ScaleOverloadCounts);

        if (ScaleCalibrated())
        {
            ScaleLb = ((float)ScaleRaw - (float)Conveyor.ZeroCounts) * Conveyor.SpanLbPerCount;
            if (!isfinite(ScaleLb)) ScaleLb = 0.0f;
        }
        else
        {
            ScaleLb = 0.0f;
        }

        ScaleOK = true;
        UpdateBeltIntegration(ScaleLb);
        return;
    }

    // A cable unplug can leave the object "found" but produce no conversions.
    // After a stale interval, verify the I2C device is still present. If not,
    // drop to the slow reconnect path above. If it still ACKs but conversions
    // stopped, force a full re-init after two seconds.
    if (LastScaleReadMs == 0 || now - LastScaleReadMs > ScaleStaleMs)
    {
        ScaleOK = false;
        DiscardPendingBeltTravel();
    }

    if (LastScaleReadMs != 0 && now - LastScaleReadMs > 2000
        && now - LastScaleReconnectMs >= ScaleReconnectMs)
    {
        LastScaleReconnectMs = now;
        if (!BeltScale.isConnected())
        {
            Serial.println("NAU7802 connection lost.");
            ScaleFound = false;
            ResetScaleFilter();
        }
        else
        {
            Serial.println("NAU7802 stale; reinitializing.");
            StartScaleHardware(false);
        }
    }
}
