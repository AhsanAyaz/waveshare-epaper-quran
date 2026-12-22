#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <AudioOutput.h>

// Official Waveshare ESP32-S3-ePaper-1.54 ES8311 Audio Codec Pins
static constexpr int PIN_AUDIO_PWR  = 42; // ACTIVE LOW (0 = codec rail ON, 1 = OFF)
static constexpr int PIN_AUDIO_PA   = 46; // Speaker Power Amp enable (1 = ON, 0 = OFF)
static constexpr int PIN_I2C_SDA    = 47;
static constexpr int PIN_I2C_SCL    = 48;
static constexpr int PIN_I2S_MCLK   = 14;
static constexpr int PIN_I2S_BCLK   = 15;
static constexpr int PIN_I2S_WS     = 38;
static constexpr int PIN_I2S_DOUT   = 45;
static constexpr uint8_t ES8311_ADDR = 0x18;

// External abort, pause & live volume flags owned by main.cpp
extern volatile bool abortAudioFlag;
extern volatile bool audioPaused;
extern volatile int volumeLevel;
extern volatile bool volumeDirty;

// 4 well-spaced ES8311 DAC digital volume steps (~9 dB apart, 0xBF = 0.0 dB full-scale)
static constexpr uint8_t ES8311_VOL_REGS[4] = { 0x8C, 0x9E, 0xB0, 0xBF };

class AudioOutputES8311 : public AudioOutput {
public:
    AudioOutputES8311() {
        hertz = 44100;
        bps = 16;
        channels = 2;
        volReg = 0xA8; // Gentle default hardware volume (0x00..0xBF)
    }
    ~AudioOutputES8311() override { stop(); }

    bool SetRate(int hz) override {
        hertz = hz;
        if (i2sOn && hz > 0) {
            i2s_set_sample_rates(I2S_NUM_0, hz);
        }
        return true;
    }

    bool SetBitsPerSample(int bits) override {
        if (bits != 16 && bits != 8) return false;
        bps = bits;
        return true;
    }

    bool SetChannels(int ch) override {
        if (ch < 1 || ch > 2) return false;
        channels = ch;
        return true;
    }

    // Set one of the 4 discrete hardware DAC volume levels (0..3) live on Core 0
    void setVolumeLevel(int level) {
        if (level < 0) level = 0;
        if (level > 3) level = 3;
        volReg = ES8311_VOL_REGS[level];
        if (i2sOn && !paused) {
            bool ok = writeReg(0x32, volReg);
            digitalWrite(PIN_AUDIO_PA, volReg > 0 ? HIGH : LOW);
            Serial.printf("[ES8311] Live vol level=%d -> reg=0x%02x (i2c=%d)\n", level, volReg, ok ? 1 : 0);
        }
    }

    // f in 0.0..1.0 -> maps cleanly onto ES8311 hardware DAC volume (0x00..0xBF, 0xBF = 0 dB)
    bool SetGain(float f) override {
        if (f < 0.0f) f = 0.0f;
        if (f > 1.0f) f = 1.0f;
        volReg = (f <= 0.01f) ? 0x00 : (uint8_t)(0x78 + f * (0xBF - 0x78));
        AudioOutput::SetGain(f);
        if (i2sOn && !paused) {
            writeReg(0x32, volReg);
            digitalWrite(PIN_AUDIO_PA, volReg > 0 ? HIGH : LOW);
        }
        return true;
    }

    void setPaused(bool p) {
        if (paused == p) return;
        paused = p;
        if (!i2sOn) return;
        if (paused) {
            digitalWrite(PIN_AUDIO_PA, LOW);
            writeReg(0x31, 0x60); // Soft mute DAC
            i2s_stop(I2S_NUM_0);
            i2s_zero_dma_buffer(I2S_NUM_0);
        } else {
            i2s_start(I2S_NUM_0);
            writeReg(0x31, 0x00);
            writeReg(0x32, volReg);
            if (paEnabled && volReg > 0) digitalWrite(PIN_AUDIO_PA, HIGH);
        }
    }

    bool begin() override {
        if (i2sOn) return true;
        batchHead = batchTail = 0;
        paused = false;
        paEnabled = false;

        // Power up audio rail (active-LOW), keep speaker PA off until first sample
        pinMode(PIN_AUDIO_PA, OUTPUT);
        digitalWrite(PIN_AUDIO_PA, LOW);
        pinMode(PIN_AUDIO_PWR, OUTPUT);
        digitalWrite(PIN_AUDIO_PWR, LOW);
        delay(25);

        // Start I2S0 master with MCLK = 256 * Fs so ES8311 locks to MCLK cleanly
        i2s_config_t cfg = {};
        cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
        cfg.sample_rate = hertz ? hertz : 44100;
        cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
        cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
        cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
        cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
        cfg.dma_buf_count = 8;
        cfg.dma_buf_len = 256;
        cfg.use_apll = false;
        cfg.tx_desc_auto_clear = true;
        cfg.fixed_mclk = 0;
        cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;

        if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK) {
            digitalWrite(PIN_AUDIO_PWR, HIGH);
            return false;
        }

        i2s_pin_config_t pins = {};
        pins.mck_io_num   = PIN_I2S_MCLK;
        pins.bck_io_num   = PIN_I2S_BCLK;
        pins.ws_io_num    = PIN_I2S_WS;
        pins.data_out_num = PIN_I2S_DOUT;
        pins.data_in_num  = I2S_PIN_NO_CHANGE;
        i2s_set_pin(I2S_NUM_0, &pins);
        i2s_zero_dma_buffer(I2S_NUM_0);

        if (!initES8311()) {
            i2s_driver_uninstall(I2S_NUM_0);
            digitalWrite(PIN_AUDIO_PWR, HIGH);
            return false;
        }

        i2sOn = true;
        return true;
    }

    bool ConsumeSample(int16_t sample[2]) override {
        if (!i2sOn || abortAudioFlag) return false;

        if (volumeDirty) {
            volumeDirty = false;
            setVolumeLevel(volumeLevel);
        }

        if (audioPaused) {
            setPaused(true);
            while (audioPaused && !abortAudioFlag) {
                if (volumeDirty) {
                    volumeDirty = false;
                    setVolumeLevel(volumeLevel);
                }
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            if (abortAudioFlag) return false;
            setPaused(false);
        }

        if (!paEnabled) {
            paEnabled = true;
            if (volReg > 0) digitalWrite(PIN_AUDIO_PA, HIGH);
        }

        if (batchTail >= BATCH_LEN) {
            if (!flushBatch()) return false;
        }

        int16_t ms[2] = { sample[0], sample[1] };
        MakeSampleStereo16(ms);
        // Pack 16-bit L + R into 32-bit word for I2S standard stereo
        batch[batchTail++] = ((uint32_t)(uint16_t)ms[RIGHTCHANNEL] << 16) | (uint16_t)ms[LEFTCHANNEL];

        if (batchTail >= BATCH_LEN) {
            flushBatch();
        }
        return true;
    }

    bool stop() override {
        if (!i2sOn) {
            digitalWrite(PIN_AUDIO_PA, LOW);
            digitalWrite(PIN_AUDIO_PWR, HIGH);
            return false;
        }
        paEnabled = false;
        paused = false;
        digitalWrite(PIN_AUDIO_PA, LOW);
        writeReg(0x31, 0x60);
        writeReg(0x32, 0x00);
        writeReg(0x00, 0x00);
        i2s_zero_dma_buffer(I2S_NUM_0);
        i2s_driver_uninstall(I2S_NUM_0);
        digitalWrite(PIN_AUDIO_PWR, HIGH); // Cut codec rail for zero idle drain!
        i2sOn = false;
        batchHead = batchTail = 0;
        return true;
    }

private:
    static constexpr int BATCH_LEN = 64;
    uint32_t batch[BATCH_LEN];
    int batchHead = 0, batchTail = 0;
    bool i2sOn = false;
    bool paused = false;
    bool paEnabled = false;
    uint8_t volReg = 0xA8;

    bool writeReg(uint8_t reg, uint8_t val) {
        Wire.beginTransmission(ES8311_ADDR);
        Wire.write(reg);
        Wire.write(val);
        return (Wire.endTransmission() == 0);
    }

    bool initES8311() {
        // Probe ES8311 over shared I2C bus (SDA=47, SCL=48)
        Wire.beginTransmission(ES8311_ADDR);
        if (Wire.endTransmission() != 0) {
            Serial.println("[ES8311] Not found at 0x18");
            return false;
        }
        // Standard ES8311 DAC playback setup (slave mode, MCLK = 256 * Fs, 16-bit I2S)
        writeReg(0x45, 0x00);
        writeReg(0x01, 0x30);
        writeReg(0x02, 0x00); // pre_div=1, pre_multi=1
        writeReg(0x03, 0x10); // fs_mode=0, adc_osr=0x10
        writeReg(0x04, 0x10); // dac_osr=0x10 (256x MCLK)
        writeReg(0x05, 0x00); // adc/dac div=1
        writeReg(0x06, 0x03); // bclk div
        writeReg(0x07, 0x00);
        writeReg(0x08, 0xFF);
        writeReg(0x00, 0x80); // Power on chip (slave mode)
        delay(10);
        writeReg(0x01, 0x3F); // Enable all clocks (MCLK from MCLK pin)
        writeReg(0x09, 0x0C); // SDP IN: 16-bit I2S standard
        writeReg(0x0A, 0x0C); // SDP OUT: 16-bit I2S standard
        writeReg(0x0D, 0x01); // System power up
        writeReg(0x0E, 0x02); // Enable analog PGA/ADC ref
        writeReg(0x12, 0x00); // Power up DAC
        writeReg(0x13, 0x10); // Enable output to HP/SPK driver
        writeReg(0x1C, 0x6A);
        writeReg(0x37, 0x08); // DAC EQ bypass, normal ramp
        writeReg(0x31, 0x00); // Unmute DAC
        writeReg(0x32, volReg);
        Serial.printf("[ES8311] Initialized OK (vol=0x%02x)\n", volReg);
        return true;
    }

    bool flushBatch() {
        int remaining = batchTail - batchHead;
        if (remaining <= 0) {
            batchHead = batchTail = 0;
            return true;
        }
        size_t written = 0;
        i2s_write(I2S_NUM_0, &batch[batchHead], remaining * sizeof(uint32_t), &written, pdMS_TO_TICKS(20));
        batchHead += written / sizeof(uint32_t);
        if (batchHead >= batchTail) {
            batchHead = batchTail = 0;
            return true;
        }
        return false;
    }
};
