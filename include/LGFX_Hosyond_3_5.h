#pragma once

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

class LGFX_Hosyond : public lgfx::LGFX_Device {
public:
    lgfx::Panel_ST7796   _panel_instance;
    lgfx::Bus_SPI        _bus_instance;
    lgfx::Touch_FT5x06   _touch_instance;

    LGFX_Hosyond() {
        { // SPI bus
            auto cfg = _bus_instance.config();
            cfg.spi_host   = SPI2_HOST;
            cfg.spi_mode   = 0;
            cfg.freq_write = 40000000;
            cfg.freq_read  = 16000000;
            cfg.pin_sclk   = 12;
            cfg.pin_mosi   = 11;
            cfg.pin_miso   = 13;
            cfg.pin_dc     = 9;
            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }

        { // Panel
            auto cfg = _panel_instance.config();
            cfg.pin_cs   = 10;
            cfg.pin_rst  = 8;
            cfg.pin_busy = -1;
            cfg.panel_width   = 320;
            cfg.panel_height  = 480;
            cfg.offset_x      = 0;
            cfg.offset_y      = 0;
            cfg.offset_rotation  = 0;
            cfg.dummy_read_pixel = 8;
            cfg.dummy_read_bits  = 1;
            cfg.readable         = true;
            cfg.invert           = true;
            cfg.rgb_order        = false;
            cfg.dlen_16bit       = false;
            cfg.bus_shared       = true;
            _panel_instance.config(cfg);
        }

        { // Touch FT6336U
            auto cfg = _touch_instance.config();
            cfg.i2c_port = 0;
            cfg.i2c_addr = 0x38;
            cfg.pin_sda  = 18;
            cfg.pin_scl  = 17;
            cfg.pin_int  = 16;
            cfg.pin_rst  = 15;
            cfg.freq     = 400000;
            cfg.x_min    = 0;
            cfg.x_max    = 319;
            cfg.y_min    = 0;
            cfg.y_max    = 479;
            cfg.bus_shared = false;
            _touch_instance.config(cfg);
            _panel_instance.setTouch(&_touch_instance);
        }

        // Backlight is hardwired to 5V — no software control needed

        setPanel(&_panel_instance);
    }
};
